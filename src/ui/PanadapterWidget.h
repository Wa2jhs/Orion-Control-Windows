// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QWidget>
#include <QImage>
#include <QStringList>
#include <QVector>
#include <QRect>
#include <QElapsedTimer>
#include <algorithm>
#include <cstdint>
#include <atomic>
#include <functional>
#include <cstdlib>
#include <cmath>
#include <vector>

#include "dsp/TraceShaping.h"
#include "ui/dss/DssRenderer.h"

namespace ttc {

// User-adjustable display parameters (KE9NS/Flex-style), persisted by the
// owner and applied via setDisplaySettings. refDb is the top of the spectrum
// scale; refDb - rangeDb is the bottom (contrast). One shared scale drives
// the trace, the gradient fill and the waterfall so colors always agree.
struct DisplaySettings {
    float refDb     = -55.0f;   // top of scale, dB
    float rangeDb   =  70.0f;   // scale height, dB (contrast)
    int   palette   = 0;        // index into paletteNames()
    int   avgFrames = 4;        // spectrum EMA length; 1 = off
    int   wfSpeed   = 2;        // FFT frames per waterfall row; 1 = fastest
    bool  fillTrace = true;     // KE9NS-style gradient fill under the trace
    bool  peakHold  = false;    // slow-decay peak trace
    float split     = 0.42f;    // spectrum/waterfall divider position (0..1)
    int   background = 0;       // index into backgroundNames()
    int   mapDay     = 78;      // map day-side brightness, percent
    int   mapNight   = 18;      // map night-side brightness, percent
    bool  showGrid   = true;    // freq/dB gridlines on or off
    bool  showCall   = true;    // subtle callsign watermark in the spectrum
    bool  showSolar  = true;    // NOAA solar data: the sun on map backdrops
                                // (the SOLAR sidebar box shows the numbers)
    bool  showVoacap = true;    // VOACAP contours on the map backdrops
    bool  showBandPlan = true;  // US band-plan tints in the freq-scale strip
    bool  showPrivileges = true;// license-class (E/A/G/T) edge guides in the map
    int   traceColor = 0;       // 0 soft, 1 white, 2 green, 3 yellow, 4 cyan
    bool  bigVfo     = false;   // ~25 % larger VFO digits (applied by owner)
    bool  showClock  = true;    // UTC/local clock (radio panel bottom)
    bool  cwZap      = true;    // CW click snaps to the carrier peak (owner)
    bool  showWfTime = true;    // UTC timestamps down the waterfall edge
    bool  showCursor = true;    // hover cursor line + zap snap preview
    // Waterfall reference level, independent of refDb: the operator runs
    // the trace hot without flooding the waterfall with noise color.
    // Shares rangeDb (one contrast knob). Dragged on the WATERFALL's own
    // left edge, same gesture as the spectrum's dB axis.
    float wfRefDb   = -55.0f;
    // AetherSDR trace look; the defaults are the original look.
    int   traceStyle = 0;       // 0 classic (palette fill, flat line), 1 heat map
    float lineWidth  = 1.0f;    // spectrum trace width, px
    int   smoothPx   = 0;       // FFT Smooth half-width, px (0 = off)
    int   decombHz   = 0;       // FFT De-comb width, Hz (0 = off)
    // AetherSDR's 3D controls (their defaults): Floor = dB the baseline sits
    // below the noise floor, Gain = palette gamma 4^((50-gain)/50), Span =
    // how much of the off-screen capture widens the near rows (closes the
    // side wedges).
    int   dssFloor   = 6;       // 0..24 dB
    int   dssGain    = 70;      // 0..100
    int   dssSpan    = 100;     // 0..100 %
    bool  dssShadow  = false;   // passband shading on the surface (their slice
                                // depth shadows; off by default, as theirs)
};

// A user-pinned frequency marker (SDR-Console/Thetis style): a labeled
// line the operator drops on a spot worth remembering — a sked, a net,
// W1AW code practice. Shift+right-click toggles one; the owner persists
// the set.
struct FreqMarker {
    qint64  hz = 0;
    QString label;              // empty = the frequency itself is shown
};

// A DX-cluster spot to mark on the display (absolute frequency). atSecs
// (epoch) lets fresh spots draw brighter than ones about to expire. kind
// picks the label color ('D' DX yellow, 'P' POTA green, 'F' FT8 cyan,
// 'S' own CW skimmer violet); tag is extra text after the call (the POTA
// park reference, or the skimmer's WPM estimate).
struct SpotLabel {
    QString call;
    qint64  hz = 0;
    qint64  atSecs = 0;
    char    kind = 'D';         // D DX, P POTA, F FT8 (cluster), S skimmer,
                                // V FreeDV, J our own WSJT-X decode,
                                // R our own RTTY decode
    QString tag;
    double  lat = 999.0;        // station location (999 = unknown) — clicking
    double  lon = 999.0;        // the label swings the compass rose to it
    // Logbook status (set by the owner from cqrlog data): 'N' never worked,
    // 'B' worked but not this band, 'W' worked this band, 'C' confirmed,
    // '?' unknown — '?' keeps the plain kind color.
    char    status = '?';
    // DX-watch hit: the label draws with an orange alert ring.
    bool    alert = false;
    // For the spot table (the band map itself never draws these).
    QString spotter;
    QString comment;
    // Country/band/mode needed-status ('C' confirmed, 'W' worked, 'N'
    // needed, '?' unknown) — drawn as a dot triplet beside the call.
    char needC = '?', needB = '?', needM = '?';
    // Contest-mode classification: 'M' new mult (red), 'N' workable
    // (blue), 'W' worked/dupe (gray), 'Z' zero points (dim). 0 = no
    // contest open; the normal colors above apply.
    char contest = 0;
    // Spot table only (FreeDV stations just sitting on a frequency): the
    // band map skips it.
    bool mapHidden = false;
};

// Spectrum + waterfall panadapter display. The flagship interactions live here:
//   * click a signal        -> tuneRequested(offsetHz)
//   * drag a passband edge   -> passbandChanged(loHz, hiHz)  (=> radio filter)
//   * mouse wheel            -> zoom the displayed span (drag-to-filter needs this)
// Data model: setSpectrum receives the FULL captured span (fftshifted dB bins);
// the view renders a zoomable sub-window centered on the dial. All mouse math
// goes through hzToX/xToHz, so zoom applies to every interaction automatically.
// The waterfall keeps raw dB rows (not pixels) so zoom/resize/palette changes
// re-render history crisply — each display row maps pixel columns to bins with
// a max-pick, never smooth image scaling.
class PanGpuView;

class PanadapterWidget : public QWidget {
    Q_OBJECT
    friend class PanGpuView;
public:
    static constexpr int kWfHistRows = 1024;       // raw dB rows kept for re-render on zoom
    static constexpr int kScaleBandH = 32;         // freq-scale strip between spectrum and wf
    // The fill's colour ramp is gamma-compressed: warm colours arrive partway
    // up the scale, not only at the very top.
    static constexpr float kFillGamma = 0.6f;
    static QColor traceColor(int i);               // DisplaySettings::traceColor
    // AetherSDR's heat-map ramp for the heat trace style: blue (noise floor,
    // t = 0) -> cyan -> green -> yellow -> red (top of the scale, t = 1).
    static QColor heatColor(float t);
    static constexpr float kHeatFillAlpha = 0.70f; // fill opacity at the base
    static constexpr float kHeatTopAlpha  = 0.30f; // x fill alpha at the trace
    // GPU panadapter (PanGpuView) on/off — falls back to the CPU paint by itself.
    void setGpuEnabled(bool on);
    bool gpuEnabled() const { return gpu_ != nullptr; }
    // Whether this build has the GPU panadapter at all (Qt >= 6.7 with
    // ShaderTools + GuiPrivate; CI's Ubuntu Qt 6.4 builds the CPU paint only).
    static constexpr bool gpuAvailable() {
#ifdef HAVE_GPU_PAN
        return true;
#else
        return false;
#endif
    }
    // Requested spectrum frame rate. The time-based behaviours (trace
    // averaging, waterfall rows/s, peak-hold droop, 3D scroll) run off the
    // MEASURED interval between frames, not this number: a 60 fps request
    // that delivers 45 must not stretch every time constant by a third
    // (live-found 2026-10-16: 60 fps looked slower than 20).
    void setFrameRate(int fps) { fpsScale_ = std::max(0.25f, fps / 20.0f); }
    // 3D stacked traces (GPU only; the CPU paint stays 2D): AetherSDR's 3DSS
    // (src/ui/dss) — the last 96 raw sweeps in perspective over the spectrum
    // area, newest in front, scrolling back at 12.5 rows/s. The waterfall
    // stays below.
    // TTC_PANPROF frame accounting: FFT frames produced / dropped before the
    // GUI / taken by setSpectrum (read + reset by the GPU profiler).
    static inline std::atomic<int> profEmitted{0}, profDropped{0}, profTaken{0};
    static inline std::atomic<int> profMaxQueue{0}, profMaxIqMs{0};   // pacer depth / IQ backlog
    void set3D(bool on);
    bool is3D() const { return view3d_; }
    explicit PanadapterWidget(QWidget* parent = nullptr);

    void setSpanHz(int spanHz);                    // full captured span
    void setViewSpanHz(int spanHz);                // zoom (slider); no signal re-emit
    // CTUN: the view window's center, as an RF offset from the dial. 0 =
    // classic dial-centered view. While CTUN holds the capture (and the
    // screen) still, tuning changes this instead — the dial marker floats.
    void setViewShiftHz(int hz);

    // SWR sweep overlays (right-click TUNE): curves of measured SWR vs
    // absolute frequency, newest run drawn bright, older runs dim behind it
    // for before/after antenna comparisons. Points are absolute Hz so the
    // curves stay glued through zoom, shift and CTUN like the spots do.
    struct SwrRun {
        // One measured stop. R/X are filled only by runs taken with an
        // external vector wattmeter (LP-100A); a run read from the radio's
        // own metering has SWR alone and leaves zValid false.
        struct Pt {
            qint64 hz  = 0;                         // absolute Hz
            double swr = 1.0;
            double rOhm = 0.0, xOhm = 0.0;
            bool   zValid = false;
        };
        qint64 ts = 0;                              // secs since epoch
        QString ant;                                 // antenna label, "" = unlabeled
        QString band;                                 // band label (kBands[].label)
        QString notes;                                // conditions that could affect tuning
        QVector<Pt> pts;
    };
    void setSwrRuns(const QVector<SwrRun>& runs);
    void setShowSwr(bool on);

    // VOACAP propagation overlay (KE9NS-style): S-level coverage contours
    // in lat/lon (x = lon, y = lat, degrees), drawn onto the world-map
    // backdrops only. Computed by the owner via the real voacapl engine
    // (app/Voacap); the widget just projects them onto its map.
    struct PropContour {
        float sLevel = 0.0f;
        QVector<QPointF> ll;
    };
    void setPropForecast(const QVector<PropContour>& contours,
                         const QString& legend);
    int  viewShiftHz() const { return viewShiftHz_; }
    // PowerSDR-style offset LO (if_freq): the SDR captures offset ABOVE the
    // dial so the zero-IF DC artifact never sits on the tuned frequency. The
    // view stays dial-centered; this tells it where the dial lives within
    // the capture. Also shrinks the maximum symmetric view span.
    void setDialOffsetHz(int hz);
    int  viewSpanHz() const { return viewSpanHz_; }
    int  fullSpanHz() const { return fullSpanHz_; }
    // Widest view that still fits the capture, centered where the view
    // actually is (dial + viewShift). Classic (shift 0) this is the old
    // fullSpan - 2*|dialOffset|; in CTUN it tracks the held view instead
    // of shrinking as the dial tunes away from the LO.
    int  maxViewSpanHz() const {
        // Floored at the min span: mid-retune the OLD shift can sit against
        // the NEW dial offset, and that transient geometry can push this
        // negative — handing std::clamp a hi below its lo (UB; live it
        // collapsed the band-overview to a sliver on a cross-band click).
        return std::max(minViewSpanHz(),
                        fullSpanHz_ - 2 * std::abs(dialOffsetHz_ - viewShiftHz_));
    }
    int  minViewSpanHz() const;
    void setPassband(int loHz, int hiHz);          // offsets from center, in Hz
    // Which passband edge a pure-bandwidth change pins in place. On the Orion
    // in SSB, bandwidth grows away from the carrier: USB anchors the low
    // (zero-beat) edge, LSB the high edge; CW/AM/FM widen symmetrically.
    // Drives the plain-edge drag preview so it matches what the radio does.
    void setBwAnchor(int a);                       // -1 lock lo, +1 lock hi, 0 sym
    // Manual-notch marker, in display (RF-offset) space; caller maps the
    // radio's audio-Hz notch through the mode sideband. Ignored mid-drag.
    // peak = SAF flavor (green, passes the band instead of rejecting it).
    void setNotch(bool on, int rfOffsetHz, int widthHz, bool peak = false);
    // The RTTY deck's tone pair (RF offsets from the centre): two thin
    // lines showing where the demodulator listens — and transmits.
    void setDigiTones(bool on, int rfLoHz, int rfHiHz);
    void setSpectrum(const std::vector<float>& magsDb);
    void setCenterHz(uint64_t hz);                 // dial freq, for grid labels
    void setSpots(const QVector<SpotLabel>& s);    // empty = feature off
    void setMarkers(const QVector<FreqMarker>& m); // pinned frequency lines
    // Zap snap preview for the hover cursor: given a dial offset, return
    // where a CW-zap click would land (or INT_MIN when zap wouldn't apply
    // — wrong mode, feature off). Installed by the owner; called during
    // paint, so keep it cheap.
    void setSnapPreview(std::function<int(int offsetHz)> fn) {
        snapFn_ = std::move(fn);
    }
    void setCallsign(const QString& call);         // watermark text (ds_.showCall)
    // Space weather for the sun marker on map backdrops (ds_.showSolar).
    // Values < 0 / empty = unknown, not drawn.
    void setSolarInfo(int sfi, int aIdx, double kIdx, int ssn,
                      const QString& xray);
    // Station location (from the grid square): centers the globe backdrop
    // and gives spot clicks their bearing.
    void setQth(double latDeg, double lonDeg);
    // VFO B: drawn like the main VFO (passband tint + center line + flag)
    // when its dial falls inside the view. role = 'T' (B transmits — red),
    // 'R' (B is the main RX — green) or 'N' (parked sub dial — blue); A's
    // flag takes the complementary color, all matching the routing buttons.
    // loHz/hiHz are B's filter edges as RF offsets from B's dial. B is
    // grabbable (vfoBDragged, streamed) and RIGHT-CLICK anywhere drops B on
    // that frequency (pileup TX placement). The A dial line is grabbable too
    // (vfoADragged with an absolute target).
    void setVfoB(uint64_t hz, char role, int loHz, int hiHz);
    void setVfoBVisible(bool on);                  // hide B entirely when unused
    // Console-side tune locks (mirror the Orion's *AL/*BL, which only freeze
    // the front panel): locked VFOs stop being drag/click-tune targets here.
    // Filter-edge gestures stay live — the lock is about frequency.
    void setVfoLocks(bool a, bool b);
    // Regulatory zones (channelized allocations, e.g. US 60 m): green boxes
    // with labels drawn whenever they fall inside the view.
    struct BandZone { qint64 loHz, hiHz; QString label; };
    void setBandZones(const QVector<BandZone>& zones);

    void setDisplaySettings(const DisplaySettings& s);
    const DisplaySettings& displaySettings() const { return ds_; }
    static QStringList paletteNames();
    static QStringList backgroundNames();

signals:
    void gpuFellBack();                            // the GPU view failed; CPU paint now
    // Click-to-tune (offset from center). exact = Shift held: tune the raw
    // clicked frequency, bypassing owner-side snapping (CW zap).
    void tuneRequested(int offsetHz, bool exact = false);
    // A spot label was clicked: call + source kind ('D'/'P'/'F') + tag (park
    // ref for POTA). Prefills the LOG panel.
    void spotClicked(const QString& call, QChar kind, const QString& tag);
    // Ctrl+click on a spot callsign: turn the antenna to it too (bearing
    // from the spot's cty/POTA placement; -1 = location unknown).
    void spotTurnRequested(double bearingDeg, const QString& call);
    // Shift+right-click: add a marker here / remove the one already here.
    // The owner keeps the list (label prompt, persistence) and pushes it
    // back via setMarkers.
    void markerToggleRequested(qint64 absHz);
    // A located spot was clicked: swing the compass rose to it.
    void roseTargetRequested(double lat, double lon, const QString& call);
    void tuneStepRequested(int steps, bool fine);  // wheel tune A; fine = Shift held
    void vfoBStepRequested(int steps, bool fine);  // wheel tune B (B touched last)
    void passbandEditBegan(int loHz, int hiHz);    // edge grabbed: anchor radio state
    void passbandChanged(int loHz, int hiHz);      // drag-to-filter
    void notchDragged(int rfOffsetHz);             // notch marker slid (streamed)
    void notchWidthAdjustRequested(int steps);     // wheel over the notch marker
    void pbtZeroRequested();                       // double-click an A passband edge
    void vfoBPbtZeroRequested();                   // double-click a B passband edge
    void viewSpanChanged(int spanHz);              // Ctrl+wheel zoom
    void vfoADragged(uint64_t hz);                 // A dial line slid (absolute target)
    void vfoBDragged(int rfOffsetHz);              // B slid (streamed, offset from center)
    void vfoBTuneRequested(int rfOffsetHz);        // right-click: put B here
    void vfoBEditBegan(int loHz, int hiHz);        // B edge grabbed (anchor sub state)
    void vfoBPassbandChanged(int loHz, int hiHz);  // B filter drag (offsets from B dial)
    // In-widget edits (dB-axis drag, range wheel, divider drag) changed ds_;
    // owner persists and syncs the DISPLAY panel.
    void displaySettingsEdited(const DisplaySettings& s);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void resizeEvent(QResizeEvent* e) override;
    void wheelEvent(QWheelEvent*) override;

private:
    int    hzToX(int hz) const;
    int    xToHz(int x) const;
    int    spectrumHeight() const;                 // top area; waterfall below
    QRgb   mapColor(float t) const;                // t in [0,1], current palette
    void   pushWaterfallRow(const std::vector<float>& db);
    void   renderWfLine(const float* src, QRgb* dst, int w, int binLo, int binHi) const;
    void   ensureWaterfallImage(int w, int h, int binLo, int binHi);
    void   drawBandZones(QPainter& p, int hSpec);  // regulatory zone boxes
    void   drawFreqGrid(QPainter& p, int hSpec);   // gridlines, spectrum area only
    void   drawScaleBand(QPainter& p, int hSpec);  // freq scale strip on the divider
    void   drawPrivileges(QPainter& p, int hSpec); // license-class edge guides
    void   drawSwr(QPainter& p, int hSpec);        // SWR sweep curves
    QVector<SwrRun> swrRuns_;
    bool   showSwr_ = true;
    void   drawVoacap(QPainter& p, int hSpec);     // propagation contours
    QVector<PropContour> propContours_;
    QString propLegend_;
    void   drawDbScale(QPainter& p, int hSpec);    // horizontal dB lines + labels
    void   drawSpots(QPainter& p, int hSpec);      // cluster spot lines + callsigns
    void   drawMarkers(QPainter& p, int hSpec);    // pinned frequency lines
    void   drawCursor(QPainter& p, int hSpec);     // hover line + zap preview
    void   drawWfTimes(QPainter& p, int wfTop);    // UTC labels down the waterfall

    bool   overNotch(int x) const;                 // cursor within the grab zone
    bool   overVfoB(int x) const;                  // over B's line or passband
    bool   inScaleBand(int y) const;               // over the draggable divider strip
    bool   inDbAxis(int x, int y) const;           // over the draggable dB scale
    bool   inWfDbAxis(int x, int y) const;         // waterfall's left grab strip

    // Drag-gesture bookkeeping (symmetric-BW and body-drag PBT).
    int dragStartX_  = 0;
    int dragStartY_  = 0;
    int dragStartLo_ = 0, dragStartHi_ = 0;
    int dragStartBLo_ = 0, dragStartBHi_ = 0;      // B filter edges at grab
    float dragStartRef_   = 0.0f;                  // refDb at dB-axis grab
    float dragStartSplit_ = 0.42f;                 // split at divider grab
    // Right-click on the divider flips its drag axis: false = classic
    // vertical (move the spectrum/waterfall split), true = horizontal
    // (slide the view in frequency, hand-drag style). Session-local.
    bool  dividerPan_ = false;
    int   dragStartShift_ = 0;                     // view shift at divider grab

    int fullSpanHz_ = 250000;                      // what the SDR captures
    int viewSpanHz_ = 100000;                      // what we display (zoom)
    int dialOffsetHz_ = 0;                         // LO minus dial (offset tuning)
    int viewShiftHz_ = 0;                          // view center rel dial (CTUN)
    void clampViewShift();                         // keep the view inside the capture
    uint64_t centerHz_ = 0;                        // 0 = unknown, labels skipped
    int pbLoHz_ = -1200;
    int pbHiHz_ = 1200;
    int bwAnchor_ = 0;                             // see setBwAnchor
    QVector<BandZone> zones_;                      // regulatory overlays
    bool notchOn_     = false;
    bool digiTonesOn_ = false;
    int  digiToneLoHz_ = 0, digiToneHiHz_ = 0;
    bool notchPeak_   = false;                     // SAF flavor (green marker)
    int  notchRfHz_   = 0;                         // marker center, RF offset
    int  notchWidthHz_ = 0;

    DisplaySettings ds_;
    float dbMin_ = -125.0f, dbMax_ = -55.0f;       // derived from ds_ (ref/range)
    float wfDbMin_ = -125.0f, wfDbMax_ = -55.0f;   // waterfall's own scale

    std::vector<float> spectrum_;                  // latest raw frame, full span
    std::vector<float> avg_;                       // EMA of spectrum_ (the trace)
    std::vector<float> peaks_;                     // slow-decay peak-hold trace

    // Waterfall: ring buffer of raw dB rows + a pixel-resolution rendered image.
    // New rows render incrementally; zoom/resize/settings force a full rebuild.
    std::vector<float> wfHist_;                    // kWfHistRows x wfBins_, ring
    std::vector<qint64> wfTimes_;                  // epoch ms per row, same ring
    int  wfBins_ = 0, wfHead_ = 0, wfCount_ = 0;
    int  wfPending_ = 0;                           // rows added since last render
    std::vector<float> wfAccum_;                   // max-merge across wfSpeed frames
    int  wfAccumN_ = 0;
    QImage wfImg_;                                 // rendered, 1 row = 1 pixel line
    int  lastBinLo_ = -1, lastBinHi_ = -1;         // geometry key for wfImg_
    bool wfDirty_ = true;                          // settings changed: full re-render
    QImage fillImg_;                               // level-colored fill (reused buffer)
    // FFT Smooth / De-comb state for columnLevels() (display only).
    mutable Decomb decomb_;
    mutable std::vector<double> smoothScratch_;

    // DX-cluster spots: markers + callsigns in the spectrum area; hit rects
    struct SpotHit { QRect rect; qint64 hz; QString call; double lat, lon;
                     QChar kind; QString tag; };
    // (rebuilt each paint) make the labels click-to-tune targets.
    QVector<SpotLabel> spots_;
    QVector<SpotHit>   spotHits_;                  // label rect -> freq + call
    QVector<FreqMarker> markers_;                  // pinned frequency lines
    std::function<int(int)> snapFn_;               // zap snap preview
    int hoverX_ = -1;                              // cursor line (-1 = hidden)

    QString callsign_;                             // watermark (empty = off)

    uint64_t vfoBHz_ = 0;                          // 0 = marker off
    bool     vfoBVisible_ = true;                  // user toggle (VIEW button)
    bool     lockA_ = false, lockB_ = false;       // tune locks (see setVfoLocks)
    char     vfoBRole_ = 'N';                      // 'T' tx / 'R' main rx / 'N' parked
    int      vfoBLo_ = -1250, vfoBHi_ = 1250;      // B filter edges (offsets from B)
    qint64   dragStartBOff_ = 0;                   // B offset at grab time
    uint64_t dragStartCenter_ = 0;                 // A dial at grab time
    bool     bodyPbt_ = false;                     // Ctrl held at body grab -> PBT slide
    char     wheelVfo_ = 'A';                      // wheel follows the last-tuned VFO

    // The paint, as layers (see paintEvent) — shared by the CPU paint and
    // the GPU view's cached overlays.
    struct PanView { int n = 0, binLo = 0, binHi = 0; };   // visible bin window
    PanView panView() const;
    std::vector<float> columnLevels(const PanView& v) const;   // 0..1 per pixel column
    void paintUnder(QPainter& p, int hSpec);
    void paintWaterfallCpu(QPainter& p, int hSpec, const PanView& v);
    void paintFillCpu(QPainter& p, int hSpec, const std::vector<float>& colT);
    void paintMid(QPainter& p, int hSpec);
    void paintTraceCpu(QPainter& p, int hSpec, const PanView& v, const std::vector<float>& colT);
    void paintTop(QPainter& p, int hSpec, int n, bool withCursor = true);
    void paintWfLabels(QPainter& p, int hSpec, const PanView& v);
    // Repaint requests: changed() = state moved, every cached GPU layer is
    // stale; changedTop() = only the top layer (cursor); frame() = new
    // spectrum data, no layer redraw.
    void changed(const char* who = nullptr);
    void changedTop();
    void changedCursor();                          // the hover cursor only
    void frame();
    PanGpuView* gpu_ = nullptr;
    float fpsScale_ = 1.0f;
    bool gpuDirtyUnder_ = true, gpuDirtyMid_ = true, gpuDirtyTop_ = true, gpuDirtyLabels_ = true,
         gpuDirtyCursor_ = true;
    QRect cursorRect_;                             // what drawCursor drew last
    int cursorFrame_ = 0;
    uint64_t wfSerial_ = 0, wfReset_ = 0;          // rows pushed / history resets
    // 3D: AetherSDR's row store, fed while 3D is on with a RAW sweep
    // (max-merged between pushes) of the view plus the capture around it
    // (their "supplemental" overhang, which widens the near rows); it does
    // their own median-of-3 / 1-2-1 / 60-40 smoothing and keeps each row's
    // frequency frame, so tuning moves the history with the band.
    bool view3d_ = false;
    DssRenderer dss_;
    float acc3dMs_ = 0.0f;                         // time since the last 3D row
    std::vector<float> raw3dAcc_;
    QElapsedTimer row3dClock_;                     // since the last push: scroll
    // 12.5 rows/s (96 rows ~ 7.7 s). 20/s strobed: at ~22 drawn fps every
    // frame moved the stack a whole row, so it read as redrawing "way too
    // fast" (live, 2026-10-16); now under a row per frame even at 20 fps.
    static constexpr float k3dRowMs = 80.0f;
    // Spectrum frame clock (see setFrameRate): measured frame intervals.
    QElapsedTimer frameClock_;
    qint64 lastFrameNs_ = 0;
    float floor3dMedian_ = -500.0f;                // view median at the last push
    float dssFloorAnchor_ = 0.0f;                  // their floor anchor
    bool dssFloorAnchorValid_ = false;
    float dssRowSpanFactor_ = 1.0f;                // eased toward the Span target
    void push3dRow();
    // The view's frequency frame (MHz) the 3D rows are mapped into.
    void view3dFrame(double& centerMhz, double& bandwidthMhz) const;
    // Their dssFloorDbm(): the anchor follows the noise floor (4 % per
    // frame, snapping on an 18 dB jump), minus the Floor control.
    float dss3dFloorDbm();
    // Rows the scroll has advanced since the last push (0..1, their
    // waterfallScrollProgressRows with one row per push).
    float dss3dScrollRows() const {
        return row3dClock_.isValid()
            ? std::clamp(row3dClock_.nsecsElapsed() / 1e6f / k3dRowMs, 0.0f, 1.0f) : 1.0f;
    }
    float wfAccumMs_ = 0.0f;

    // Spectrum-area background (KE9NS-style): cached render, rebuilt when the
    // mode/size changes — or each minute for the world map's moving grayline.
    const QImage& backgroundImage(int w, int h);
    QImage bgCache_;
    int    bgMode_ = -1, bgW_ = 0, bgH_ = 0;
    qint64 bgMinute_ = -1;
    int    bgDay_ = -1, bgNight_ = -1;             // brightness cache keys
    bool   bgSun_ = false;                         // sun marker cache key
    QImage  mapSrc_;                               // decoded basemap
    QString mapSrcKey_;                            // resource path / custom file
    // Space weather (fed by MainWindow's SolarClient; -1/empty = unknown).
    int     solSfi_ = -1, solA_ = -1, solSsn_ = -1;
    double  solK_ = -1.0;
    QString solXray_;
    double  qthLat_ = 42.5, qthLon_ = -83.0;       // EN82 until the grid is set

    enum class Drag {
        None,
        LoEdge, HiEdge,     // one-edge drag: hi/lo-cut semantics (bw + pbt)
        SymEdge,            // Shift+edge: symmetric width, pure bw, pbt kept
        BodyPending, Body,  // press inside passband; becomes a pure-pbt slide
        Notch,
        VfoA,               // slide the A dial line (drag-to-tune)
        VfoB,               // slide VFO B (split TX placement)
        BLoEdge, BHiEdge,   // VFO B filter edges: same gestures as A's
        BSymEdge,           //   (drives the sub RX filter)
        Divider,            // drag the freq-scale band: move the wf split
        DbAxis,             // drag the left dB scale: shift ref level
        WfDbAxis,           // drag the waterfall's left edge: its own ref
    } drag_ = Drag::None;
};

} // namespace ttc
