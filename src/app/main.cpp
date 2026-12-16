// SPDX-License-Identifier: GPL-2.0-or-later
#include <QApplication>
#include <QSurfaceFormat>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QLockFile>
#include <QMessageBox>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <chrono>
#include <csignal>
#include <thread>
#ifdef Q_OS_WIN
#include <io.h>                        // _isatty / _fileno
#include <stdlib.h>                    // _set_invalid_parameter_handler
#else
#include <execinfo.h>
#include <pthread.h>
#include <unistd.h>
#endif
#include "app/MainWindow.h"
#include "app/UiScript.h"

namespace {

// Fatal-signal handler: a poor-man's stack trace onto stderr (which points
// at the session log when launched from a desktop icon — see below), so a
// tester's crash report carries evidence even before anyone reaches for
// coredumpctl. backtrace_symbols_fd is async-signal-safe; the fancy
// alternatives are not. Windows has no execinfo — the handler still stamps
// WHICH signal hit the log (the session-log redirect works the same there);
// a real trace comes from a debugger or WER, not from here.
#ifndef Q_OS_WIN
// TTC_STALLDBG=1 (or =<ms>, default 60): GUI-thread stall watchdog. A 5 ms heartbeat timer on the
// GUI thread; a watchdog thread that, when the beat goes stale past 60 ms,
// signals the GUI thread, whose handler prints its own backtrace — what the
// event loop was stuck in (resolve with addr2line -Cfe build/tentec-console
// <+offset>). Built for the panadapter's periodic jerk hunt (2026-10-16).
std::atomic<long long> gBeatMs{0};
pthread_t gGuiThread;
long long steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}
void stallSignal(int) {
    static const char head[] = "\n[stall] GUI thread busy past the threshold, in:\n";
    (void)!write(2, head, sizeof head - 1);
    void* frames[40];
    const int cnt = backtrace(frames, 40);
    backtrace_symbols_fd(frames, cnt, 2);
}
void startStallWatchdog(QApplication& app, int thresholdMs) {
    gGuiThread = pthread_self();
    signal(SIGUSR2, stallSignal);
    auto* beat = new QTimer(&app);
    QObject::connect(beat, &QTimer::timeout, [] { gBeatMs.store(steadyMs()); });
    beat->start(5);
    gBeatMs.store(steadyMs());
    std::thread([thresholdMs] {
        bool reported = false;
        long long last = 0;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            const long long b = gBeatMs.load();
            if (b != last) { last = b; reported = false; }
            if (!reported && steadyMs() - b > thresholdMs) {
                pthread_kill(gGuiThread, SIGUSR2);
                reported = true;
            }
        }
    }).detach();
}
#endif

void fatalSignal(int sig) {
    const char* name = sig == SIGSEGV   ? "SIGSEGV"
                       : sig == SIGABRT ? "SIGABRT"
                       : sig == SIGFPE  ? "SIGFPE"
                                        : "signal";
#ifdef Q_OS_WIN
    fprintf(stderr, "\n=== FATAL %s ===\n", name);   // best effort; not
    fflush(stderr);                                  // async-signal-safe, but
                                                     // we're crashing anyway
#else
    char head[64];
    const int n = snprintf(head, sizeof head, "\n=== FATAL %s ===\n", name);
    (void)!write(2, head, size_t(n));
    void* frames[48];
    const int cnt = backtrace(frames, 48);
    backtrace_symbols_fd(frames, cnt, 2);
#endif
    signal(sig, SIG_DFL);                  // fall through to the core dump
    raise(sig);
}

// Qt messages (qWarning/qCritical from Qt itself and the libraries) get a
// timestamp and land on stderr alongside our own fprintf diagnostics.
void qtMessage(QtMsgType, const QMessageLogContext&, const QString& msg) {
    fprintf(stderr, "[%s] %s\n",
            qPrintable(QDateTime::currentDateTime().toString("hh:mm:ss.zzz")),
            qPrintable(msg));
}

} // namespace

int main(int argc, char** argv) {
    // The GPU panadapter's shaders are GLSL 330 (texelFetch, integer maths):
    // ask for an OpenGL 3.3 core context before any window exists. Mesa
    // radeonsi here does 4.6; without GL the panadapter paints on the CPU.
    {
        QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
        fmt.setVersion(3, 3);
        fmt.setProfile(QSurfaceFormat::CoreProfile);
        QSurfaceFormat::setDefaultFormat(fmt);
    }
    QApplication app(argc, argv);
    // The console is drawn in DejaVu, which Linux has and most Windows PCs
    // do not; the substitute's wider digits spoiled the VFO readout. Carry it.
    Q_INIT_RESOURCE(fonts);
    for (const char* face : {"DejaVuSans", "DejaVuSans-Bold", "DejaVuSans-Oblique",
                             "DejaVuSans-BoldOblique", "DejaVuSansMono",
                             "DejaVuSansMono-Bold"})
        if (QFontDatabase::addApplicationFont(
                QStringLiteral(":/fonts/%1.ttf").arg(QLatin1String(face))) < 0)
            fprintf(stderr, "font %s did not load\n", face);
    QApplication::setOrganizationName("n8mus");     // QSettings (band memories etc.)
    QApplication::setApplicationName("tentec-console");
    // TTC_PROFILE=<name>: a separate settings + data set ("tentec-console-
    // <name>"). On Windows QSettings is the registry, so XDG_CONFIG_HOME
    // cannot give a test a clean config the way it does on Linux; this
    // can, and it keeps a trial run away from the operator's own settings
    // and logbook.
    if (const QByteArray prof = qgetenv("TTC_PROFILE").trimmed(); !prof.isEmpty())
        QApplication::setApplicationName("tentec-console-" + QString::fromLatin1(prof));
    QApplication::setWindowIcon(QIcon(":/icon.png"));

    // One instance per station: the CAT serial port (TIOCEXCL) and the
    // SDR tuner are both exclusive, so a second launch comes up as a
    // silently radio-less ghost — which is exactly how the operator's
    // restart landed next to a leftover instance (live-found 2026-07-16
    // ~23:25). Refuse loudly instead. QLockFile clears stale locks from
    // dead processes on its own. Selftests skip the guard: they run
    // against /dev/null beside the live console by design. MUST run
    // before the session-log redirect below — a refused second instance
    // was rotating the LIVE console's log on its way out (test-found).
    QLockFile lock(QDir::temp().filePath("tentec-console.lock"));
    // --wait-lock: we're the child of a self-restart (radio switch from the
    // SDR menu). The parent is still tearing down (PTT off, RIP off, rotor,
    // SDR close) — wait for its lock up to ~8 s instead of refusing.
    if (app.arguments().contains("--wait-lock"))
        for (int i = 0; i < 80 && !lock.isLocked(); ++i)
            if (lock.tryLock(100)) break;
    if (!std::getenv("TTC_SELFTEST") && !lock.isLocked() && !lock.tryLock(100)) {
        fprintf(stderr, "REFUSED: another console instance is running "
                        "(one per station — serial + SDR are exclusive)\n");
        QMessageBox::critical(nullptr, "Orion console",
            "Another console instance is already running.\n\n"
            "One instance per station — the radio's serial port and the "
            "SDR are exclusive. Find the other window (or close it) and "
            "try again.");
        return 1;
    }

    // Session log: when stderr is NOT a terminal (desktop-icon launch),
    // redirect it to a per-session file so "it crashed / it printed
    // something" reports come with the actual output. Terminal launches
    // keep printing to the terminal (the README asks testers to run there).
    // Previous session is kept as console.log.1.
    // TTC_LOG=<file>: stderr to that file regardless (the Windows release
    // job's smoke test — a GUI-subsystem exe hands the runner no stderr).
    //
    // Windows (live-found on the v0.1.8 release job, exit 0xC0000409 =
    // the CRT's invalid-parameter fail-fast): a GUI-subsystem exe started
    // from an icon has NO std handles, so _isatty(2) on the unopened fd,
    // and setvbuf with size 0 (fine in glibc, invalid in the UCRT), each
    // kill the process before the window exists. Hence stderrIsTty() and
    // the unbuffered stream there, and an invalid-parameter handler that
    // logs instead of terminating.
#ifdef Q_OS_WIN
    _set_invalid_parameter_handler([](const wchar_t*, const wchar_t*,
                                      const wchar_t*, unsigned, uintptr_t) {
        fprintf(stderr, "[crt] invalid parameter in a C runtime call (ignored)\n");
    });
    const auto stderrIsTty = [] {
        const int fd = _fileno(stderr);
        return fd >= 0 && _isatty(fd) != 0;
    };
    const auto crashSafe = [] { setvbuf(stderr, nullptr, _IONBF, 0); };
#else
    const auto stderrIsTty = [] { return isatty(2) != 0; };
    const auto crashSafe = [] { setvbuf(stderr, nullptr, _IOLBF, 0); };
#endif
    if (const char* forced = std::getenv("TTC_LOG")) {
        if (freopen(forced, "w", stderr)) {
            crashSafe();
            fprintf(stderr, "[log] TTC_LOG session start\n");
        }
    } else if (!stderrIsTty() && !std::getenv("TTC_SELFTEST")) {
        const QString dir =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        QDir().mkpath(dir);
        const QString log = dir + "/console.log";
        QFile::remove(log + ".1");
        QFile::rename(log, log + ".1");
        if (freopen(qPrintable(log), "w", stderr))
            crashSafe();                           // crash-safe: nothing buffered
    }
    qInstallMessageHandler(qtMessage);
    signal(SIGSEGV, fatalSignal);
    signal(SIGABRT, fatalSignal);
    signal(SIGFPE, fatalSignal);
#ifndef Q_OS_WIN
    if (const char* sd = std::getenv("TTC_STALLDBG"))      // =1 -> 60 ms, or =<ms>
        startStallWatchdog(app, atoi(sd) > 1 ? atoi(sd) : 60);
#endif
    fprintf(stderr, "Orion console starting  %s  (built %s %s)\n",
            qPrintable(QDateTime::currentDateTime().toString(Qt::ISODate)),
            __DATE__, __TIME__);

    // Pin the selftest font BEFORE any widget exists, so the layout-budget
    // number is the same ruler on every platform: Ubuntu's default metrics
    // measured 1841 where Arch measured 1808 for identical code (first CI
    // run). DejaVu Sans ships on both.
    if (std::getenv("TTC_SELFTEST"))
        QApplication::setFont(QFont("DejaVu Sans", 10));


    ttc::MainWindow w;
    w.resize(1360, 600);                   // room for the dual-VFO/routing strip
    if (std::getenv("TTC_MAXIMIZED")) {    // selftest: layout at full screen
        w.showMaximized();                 // (no WM headless: force the
        w.resize(w.screen()->size());      //  geometry so the grab is honest)
    } else {
        w.show();
    }

    // TTC_UISCRIPT=<file>: scripted clicks for the Classic layout guard.
    if (const char* us = std::getenv("TTC_UISCRIPT"))
        new ttc::UiScript(&w, QString::fromLocal8Bit(us));

    // Headless self-test: TTC_SELFTEST=<seconds> runs the full pipeline then quits
    // cleanly (so the SDR device is released). Used for CI / no-display verification.
    // TTC_SCREENSHOT=<path.png> additionally grabs the window just before quitting
    // (works on the offscreen platform) for layout review without a display.
    if (const char* s = std::getenv("TTC_SELFTEST")) {
        QTimer::singleShot(atoi(s) * 1000, &app, [&app, &w] {
            // Width budget: the layout minimum is what decides whether the
            // window still fits a screen (and keeps its maximize button).
            fprintf(stderr, "[layout] window %dx%d  layout-min %dx%d\n",
                    w.width(), w.height(),
                    w.minimumSizeHint().width(), w.minimumSizeHint().height());
            if (const char* shot = std::getenv("TTC_SCREENSHOT"))
                w.grab().save(QString::fromLocal8Bit(shot));
            app.quit();
        });
    }

    return app.exec();
}
