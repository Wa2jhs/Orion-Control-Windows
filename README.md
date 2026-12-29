# Orion Windows Control (`Wa2jhs` Custom Fork)

> **Custom release fork of [`n8mus/Orion-Control-Windows`](https://github.com/n8mus/Orion-Control-Windows) (`v0.2.6-2026.12.16`).**
> For the ready-to-run build from this fork, go straight to the
> **[Orion Windows Control Release](https://github.com/Wa2jhs/Orion-Control-Windows/releases/tag/Orion)**
> (or [Latest Release](https://github.com/Wa2jhs/Orion-Control-Windows/releases/latest)).

*(An independent project, not affiliated with or endorsed by Ten-Tec. Ten-Tec model numbers:
Orion = 565, Orion II = 566, Omni VII = 588.)*

A Flex/SmartSDR-style console for the **Ten-Tec Orion (565/566)** on Windows
10/11: full computer control, a live wideband **panadapter/waterfall** fed by
an SDRplay RSP, drag-the-filter-edges tuning, a draggable notch, CW decode
and a multi-channel **CW skimmer**, DX-cluster/RBN/POTA spots painted on the
spectrum, whole-band overview landings on the band buttons, an **SWR sweep**
plotted right on the pan, a **real-VOACAP propagation overlay**, a built-in
logbook with online log uploads, a contest deck, an RTTY modem, WinKeyer
keying, rotor control, and `rigctld` emulation so **WSJT-X, fldigi, N1MM and
GridTracker keep working unchanged**: one serial port, no flrig.

## What's changed in this custom build

Built from upstream `v0.2.6-2026.12.16` with UI and Ten-Tec Orion II usability modifications:

- **Expanded SSB filter presets (2×4 grid):** `1.8K`, `2.4K`, `2.8K`, `3K`, `3.2K`, `3.6K`, `4K`, and `6K` Hz (modes with more than 5 presets wrap neatly into two rows).
- **Native Orion AF volume (`0–255`) + two-row VFO control strip:** Maps `0–255` 1:1 to Orion II (`*UM`/`*US`) with `−`/`+` 1-step hold-to-repeat buttons outside the slider and a clean two-row layout so controls never overlap in the 300 px sidebar. (Omni VII stays `0–100`.)
- **Fine `−`/`+` step buttons (hold-to-repeat) across sliders:**
  - **RF Gain** (`0–100`, ±1)
  - **PBT** (`−2000..+2000 Hz`, ±10 Hz)
  - **AGC:** **THR** (`1–150 µV`, ±1), **HNG** (`off`–`10.0 s`, ±1), and **DCY** (`1–500`, ±1; lowered minimum from `5` to `1`)
  - **DSP:** **NR**, **NB**, and **AUTO NOTCH (ANF)** (`0–9`, ±1)
  - **TX bar:** **PWR** (±1), **MIC** (±1), **TX BW** (±50 Hz), and **PROC** (±1)
- **Compact bottom TX bar:** Minimum window layout reduced to `1475×405 px` so all sliders and `+` buttons fit cleanly on `1600×900` secondary monitors.
- **Larger, wider VFO digits:** When **DISPLAY → Large VFO digits** is enabled, the VFO readout scales to `1.65×` (`272×70 px`) to better fill the 300 px Panel sidebar without increasing box height.
- **100 kHz startup panadapter zoom:** Opens at `100 kHz` span by default (previously `250 kHz`) with the ZOOM slider synced.
- **Clock beside VFO B (Original / Classic layout):** Moves the UTC/local/weather clock out of the bottom of the right sidebar into the open space right beside **VFO B** (opposite the S-meter), while keeping **DISPLAY → Clock** working.
- **`CTUN` and `VIEW` beside `LOCK`:** Keeps `MUTE`, `LOCK`, and `CTUN`/`VIEW` packed cleanly together (`6 px` gap) even with Large VFO digits enabled.
- **Built-in iPhone Remote Control (PWA) + Live RX/TX Audio:** Embedded PIN-protected HTTP/JSON server (`port 8080`) plus bidirectional WebSocket audio bridge (`port 8081`, `16 kHz` mono Int16 PCM), configured under **SDR ▾ → iPhone Remote…**. Installable to the iPhone Home Screen (*Safari → Share → Add to Home Screen*). Supports live S-meter/PWR+SWR bar, **live RX audio streaming**, **live TX mic / PTT** (with auto ACC Line-In `DIG` switching, RX-mute feedback guard, and 1.5 s disconnect/silence TX watchdog), VFO A/B + swap, drag-to-tune jog strip, direct kHz keypad, bands, modes, 2×4 SSB filter grid, RX/DSP/TX sliders with `−`/`+` step buttons (including native `0–255` AF volume and `1–500` DCY), internal tuner (`TUNER`), low-power `TUNE` carrier / auto-tune (`*TTT`), and MOX/PTT (with desktop safety refusals and 3-minute failsafe). RX audio works immediately over home Wi-Fi; iPhone TX mic requires HTTPS via free Tailscale Serve (exact commands shown in the dialog).
- **`ACC AUD` digital audio dialog:** Added to the 3rd slot of row 3 in **TOOLS** (3×3 grid) to pick separate **ACC Audio In (RX)** and **ACC Audio Out (TX)** devices, adjust **ACC In Gain (`*TI`, `0–100`)** with `−`/`+` step buttons, refresh devices, and persist settings.

> **Status: ALPHA, Orion-only.** The Omni VII personality exists in the code
> but is currently untested.

## Downloads

Download the custom Windows build from this fork's
**[Releases page](https://github.com/Wa2jhs/Orion-Control-Windows/releases/tag/Orion)**
([Latest Release](https://github.com/Wa2jhs/Orion-Control-Windows/releases/latest)):

| Release | Tag | Package | Notes |
|---|---|---|---|
| **Orion Windows Control** | [`Orion`](https://github.com/Wa2jhs/Orion-Control-Windows/releases/tag/Orion) | `tentec-console-v1.2.6-2026.12.29-Orion-win64.zip` | Custom `Wa2jhs` build based on upstream `v0.2.6-2026.12.16` with all features above enabled (RADE, WDSP, GPU panadapter, Copy Assist / whisper.cpp, SDRplay RSP v3.15). |

**Windows may warn "Windows protected your PC"** when you first run the
program, because it is not code-signed. Click **More info**, then **Run
anyway**.

## Install

1. **Install the SDRplay API first.** Download the Windows API/hardware
   driver from [sdrplay.com/api](https://www.sdrplay.com/api/) and run its
   installer. It is proprietary, so it is never bundled here; the console
   finds your install by itself. Skip this step and the console runs
   radio-only with a dark panadapter.
2. Download `tentec-console-v1.2.6-2026.12.29-Orion-win64.zip` from
   **[Releases](https://github.com/Wa2jhs/Orion-Control-Windows/releases/tag/Orion)**.
3. Right-click the zip and choose **Extract All**, then run
   `tentec-console.exe` in the extracted folder. Do not run it from inside
   the zip: the files beside the exe are needed. If Windows reports a missing
   runtime DLL, run `vc_redist.x64.exe` from the same folder once.
4. The **Station setup** dialog opens on first run. Settings live per-user
   in the registry (`HKCU\Software\n8mus\tentec-console`).

## What you need

**Hardware**
- **Ten-Tec Orion 565 or Orion II 566** (developed against V3 firmware) with
  a serial CAT connection: native RS-232 or a *quality* USB-serial adapter
  (FTDI advised).
- **SDRplay RSP** (developed on an RSP2; nearby models likely work) fed from
  the Orion's spare RX antenna jack or an antenna tap. **The SDR feed MUST
  be TX-protected.** If your tap does not isolate the SDR when you transmit,
  100 W will destroy it. Know your isolation before you key up.
- A monitor **at least 1600 px wide** (minimum layout width is `1475 px`; `1920×1080` recommended).
- Optional, each unlocking a feature: **WinKeyer USB** (CW keying, memories,
  type-ahead), a **USB audio codec / SignaLink** carrying the radio's RX
  audio (CW decode through the radio's own filters, RTTY, the voice keyer,
  FreeDV), a **Hy-Gain DCU-3** rotor or any `rotctld` rotor, and a
  **TelePost LP-100A** or **Array Solutions PowerMaster** wattmeter.

**Software**
- Windows 10 or 11, 64-bit.
- The **SDRplay API v3.x** (above). Its `sdrplay_apiService` must be running;
  the installer sets that up.
- Everything else is in the zip: Qt, the VOACAP engine and, in the November
  build, FFTW (receive audio) and whisper.cpp with its English speech model
  (Copy Assist).

## Build from source

[`docs/windows-build.md`](docs/windows-build.md) is the from-scratch recipe
for a Windows build box: Visual Studio 2022 Build Tools, Qt 6.8, and the
libraries the optional features need. Release zips are cut on the station's
own Windows PC with `packaging/make-windows-release.ps1`, never by CI.

## First run

The **Station setup** dialog opens by itself: your callsign and grid, the
radio model and its COM port, WinKeyer port, radio-audio devices, DX-cluster
login, rotor, wattmeter. The **Test** buttons probe the real hardware: the
radio test shows the Orion's firmware string, the keyer test runs the
WinKeyer handshake. It lives in **SDR ▾ → Station setup…** afterwards. Radio
model/port changes take effect on the next launch. Nothing is preconfigured:
an empty field means that feature is off.

Then:
- **rigctld emulation is on TCP 4532.** Point WSJT-X / N1MM / GridTracker
  there (any rigctld-compatible client works). One master per radio: close
  any other program holding the radio's COM port first.
- **The console's own spot feed is a DX-cluster telnet server on port 7300**
  (`127.0.0.1:7300`) for a logger's band map.
- The panadapter's gain is managed by **Auto LNA** (SDR ▾ menu). A loud
  evening band stepping the attenuation up is normal operation, not a fault.
- Click to tune (CW zap snaps to the carrier), wheel to step, drag a
  passband edge to cut the filter, drag the passband body to slide PBT,
  right-click to park VFO B, `Z` zero-beats, `X` flips CW sideband.

## Ham Radio Deluxe Logbook

If HRD Logbook is installed, the console keeps its own logbook and HRD's in
step:

- **Into HRD:** every contact you log in the console (LOG window, CW deck,
  FT8/FT4 through WSJT-X, contest pushes) is sent to HRD Logbook as you log
  it. Turn this on in **Logbook → Online logs… → HRD Logbook** (address
  `127.0.0.1`, port `7826`). **HRD Logbook must be open to receive.** A
  contact logged while HRD is closed doesn't reach it; nothing is queued.
- **Catching HRD up:** the Logbook window's **→ HRD** button compares the
  two logs, shows how many contacts HRD is missing, and asks before sending.
  HRD takes these one at a time (about ten a minute). For hundreds, use
  **Export ADIF** in the console and HRD's own **File → Import → ADIF**.
- **From HRD:** contacts that land in HRD first (typed there, or from
  another program) are read into the console's logbook automatically every
  couple of minutes, whether HRD is open or not. The console reads HRD's
  log file and does not write to it, except as in the next point.
- **Edits:** correcting a contact in the console's Logbook corrects HRD's
  entry in place, rather than adding a second one. The entry is found by
  call, band and time. If HRD holds more than one match, it's left for you to
  fix in HRD.

HRD's log file is found at its default place,
`%APPDATA%\HRDLLC\HRD Logbook\HRD My Logbook.mdb`. The Microsoft Access
database driver HRD installs is what reads it.

## Reporting problems

When the console is started from its icon it writes a session log to
`%LOCALAPPDATA%\n8mus\tentec-console\console.log` (the previous session is
kept as `console.log.1`). Attach it. Say which build (the version and build
date), what band, what mode, what you clicked, and whether the radio, the
SDR, or both were connected. Screenshots welcome.

## Known alpha limitations

- **US band plan** assumptions (60 m channels, CW skimmer windows,
  band-plan shading).
- Orion-only until the Omni VII path is tested again.
- One console instance at a time (exclusive serial port, single-tuner SDR).
- The Linux build's cqrlog and Not1MM links don't apply on Windows; HRD
  Logbook takes cqrlog's place (above).
- **Winlink through Pat + ARDOP** needs `ardopcf.exe` installed separately
  and has not been flown on Windows yet.
- Copy Assist wants a CPU with AVX2 to keep up in real time.
- Keyboard PTT: the **Pause** key (MOX on/off) and **Space** in the phone
  contest deck work. Holding **Right Ctrl** to talk does not work on Windows
  yet.

## License & Attribution

This fork is based on upstream
[`n8mus/Orion-Control-Windows`](https://github.com/n8mus/Orion-Control-Windows)
(`v0.2.6-2026.12.16`).

**GPL-3.0** for the combined work: the CW decode engine is a port of
fldigi's (© W1HKJ & contributors, GPL-3), which lifts the rest of this
GPL-2.0-or-later codebase to GPL-3 in combination. You received this
software with its complete source; if you pass binaries along, the source
goes with them. Which files sit under which license is in
[`NOTICE`](NOTICE), and the licenses of everything bundled in the zip are in
its `licenses` folder. The SDRplay API is proprietary and is **not** part of
this distribution: every user installs it themselves from SDRplay.

73, and all signals depart at exactly Warp 1.
