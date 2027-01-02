// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>

namespace ttc {

// Split into small chunks to stay well under MSVC's 16 KB single-literal cap.
inline QByteArray buildRemoteWebPage() {
    static const char* const kParts[] = {
R"html(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="Orion II">
<meta name="theme-color" content="#0c1016">
<link rel="manifest" href="/manifest.json">
<link rel="icon" type="image/png" sizes="192x192" href="/icon-192.png">
<link rel="icon" type="image/png" sizes="512x512" href="/icon-512.png">
<link rel="apple-touch-icon" sizes="192x192" href="/icon-192.png">
<title>Orion II Remote</title>
<style>
:root{
  --bg:#0c1016; --card:#141c26; --card2:#1a2432; --line:#2a3644;
  --txt:#e6edf5; --muted:#8fa3b8; --amber:#ffd23c; --blue:#6aa5d8;
  --blue-bg:#213d57; --green:#4cd964; --red:#e05d5d; --red-bg:#6e1d1d;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;user-select:none;-webkit-user-select:none;}
html,body{margin:0;padding:0;background:var(--bg);color:var(--txt);
  font-family:-apple-system,BlinkMacSystemFont,"SF Pro Text","Segoe UI",sans-serif;
  touch-action:manipulation;overscroll-behavior:none;}
body{padding:max(10px,env(safe-area-inset-top)) 12px max(18px,env(safe-area-inset-bottom)) 12px;
  max-width:520px;margin:0 auto;}
.topbar{display:flex;align-items:center;justify-content:space-between;margin-bottom:8px;}
.brand{display:flex;align-items:center;gap:8px;font-weight:700;font-size:15px;letter-spacing:.3px;}
.dot{width:9px;height:9px;border-radius:50%;background:#666;box-shadow:0 0 6px rgba(0,0,0,.5);}
.dot.ok{background:var(--green);box-shadow:0 0 8px rgba(76,217,100,.6);}
.dot.tx{background:var(--red);box-shadow:0 0 10px rgba(224,93,93,.9);}
.dot.warn{background:var(--amber);}
.pill{background:var(--card);border:1px solid var(--line);color:var(--muted);border-radius:8px;
  padding:5px 10px;font-size:12px;font-weight:600;}
.tx-banner{display:none;background:var(--red-bg);border:1px solid var(--red);color:#fff;
  text-align:center;font-weight:800;letter-spacing:1.2px;padding:7px;border-radius:10px;
  margin-bottom:8px;animation:pulse 1s infinite alternate;}
.tx-banner.on{display:block;}
@keyframes pulse{from{opacity:.78}to{opacity:1}}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:11px;margin-bottom:10px;}
.meter-row{display:flex;align-items:center;justify-content:space-between;margin-bottom:6px;font-size:12px;color:var(--muted);font-weight:700;}
.meter-val{color:var(--amber);font-variant-numeric:tabular-nums;font-size:14px;}
.meter-val.tx{color:#ff7b7b;}
.bars{display:grid;grid-template-columns:repeat(18,1fr);gap:3px;height:14px;}
.bar{background:#1f2a37;border-radius:2px;}
.bar.g{background:#34c759;} .bar.y{background:#ffd23c;} .bar.r{background:#ff453a;}
.vfo-head{display:flex;justify-content:space-between;align-items:center;font-size:12px;color:var(--muted);font-weight:700;}
.band-tag{color:var(--amber);background:#26210d;border:1px solid #594b18;padding:1px 7px;border-radius:6px;}
.freq{font-family:ui-monospace,"SF Mono",Menlo,monospace;font-size:38px;font-weight:800;
  color:var(--txt);text-align:center;letter-spacing:1px;padding:6px 0 4px;line-height:1.05;
  font-variant-numeric:tabular-nums;}
.freq .hz{color:var(--red);font-size:28px;}
.freq.sub{font-size:17px;color:#5fd36b;padding:0;text-align:left;}
.vfo-b-row{display:flex;align-items:center;justify-content:space-between;border-top:1px solid #202b38;padding-top:8px;margin-top:4px;}
.btn-sm{background:var(--card2);border:1px solid var(--line);color:var(--txt);border-radius:8px;
  padding:6px 10px;font-size:12px;font-weight:700;}
.btn-sm:active{background:var(--blue-bg);border-color:var(--blue);}
.btn-sm.active{background:var(--blue-bg);border-color:var(--blue);color:#fff;}
.jog{height:44px;border-radius:10px;border:1px solid var(--line);margin:8px 0;
  background:repeating-linear-gradient(90deg,#121923 0 11px,#223042 11px 13px);
  display:flex;align-items:center;justify-content:center;color:var(--muted);font-size:11px;
  font-weight:700;letter-spacing:1.4px;touch-action:none;}
.step-grid{display:grid;grid-template-columns:repeat(4,1fr);gap:6px;}
.step-btn{background:var(--card2);border:1px solid var(--line);color:var(--txt);border-radius:9px;
  padding:9px 2px;font-size:13px;font-weight:700;}
.step-btn:active{background:var(--blue-bg);border-color:var(--blue);}
.sec-lbl{font-size:11px;color:var(--muted);font-weight:700;letter-spacing:.8px;margin:2px 0 6px;}
.grid-band{display:grid;grid-template-columns:repeat(6,1fr);gap:6px;}
.grid-mode{display:grid;grid-template-columns:repeat(6,1fr);gap:6px;}
.grid-flt{display:grid;grid-template-columns:repeat(4,1fr);gap:6px;}
.chip{background:var(--card2);border:1px solid var(--line);color:var(--txt);border-radius:8px;
  padding:9px 2px;font-size:13px;font-weight:700;text-align:center;}
.chip.on{background:var(--blue-bg);border-color:var(--blue);color:#fff;}
.chip.warn.on{background:var(--red-bg);border-color:var(--red);}
.tabs{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:10px;}
.tab{background:var(--card);border:1px solid var(--line);color:var(--muted);border-radius:10px;
  padding:10px;font-size:13px;font-weight:800;}
.tab.on{background:var(--blue-bg);border-color:var(--blue);color:#fff;}
.pane{display:none;} .pane.on{display:block;}
.sl-row{display:flex;align-items:center;gap:8px;margin-bottom:10px;}
.sl-row:last-child{margin-bottom:0;}
.sl-name{width:54px;font-size:11px;color:var(--muted);font-weight:700;}
.sl-step{width:34px;height:34px;border-radius:8px;background:var(--card2);border:1px solid var(--line);
  color:var(--txt);font-size:18px;font-weight:700;display:flex;align-items:center;justify-content:center;padding:0;}
.sl-step:active{background:var(--blue-bg);border-color:var(--blue);}
.sl-val{width:46px;text-align:right;font-size:13px;font-weight:700;font-variant-numeric:tabular-nums;}
input[type=range]{flex:1;-webkit-appearance:none;height:6px;background:#263344;border-radius:3px;outline:none;}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:24px;height:24px;border-radius:50%;
  background:var(--blue);border:2px solid #0c1016;}
.att-row{display:grid;grid-template-columns:repeat(5,1fr);gap:6px;margin-top:8px;}
.mox-btn{width:100%;padding:15px;border-radius:12px;border:2px solid #963333;background:#3a1717;
  color:#ffdede;font-size:17px;font-weight:800;letter-spacing:1.2px;margin-top:10px;}
.mox-btn.on{background:#b82525;border-color:#ff7878;color:#fff;}
.overlay{position:fixed;inset:0;background:rgba(8,11,16,.96);display:none;align-items:center;
  justify-content:center;padding:24px;z-index:20;}
.overlay.on{display:flex;}
.modal{width:100%;max-width:340px;background:var(--card);border:1px solid var(--line);
  border-radius:16px;padding:18px;text-align:center;}
.modal h2{margin:0 0 8px;font-size:18px;}
.modal p{margin:0 0 14px;color:var(--muted);font-size:13px;}
.pin-in{width:100%;padding:12px;font-size:22px;text-align:center;letter-spacing:4px;
  border-radius:10px;border:1px solid var(--line);background:#0c1016;color:var(--txt);margin-bottom:10px;
  user-select:text;-webkit-user-select:text;}
.btn-pri{width:100%;padding:12px;border-radius:10px;border:1px solid var(--blue);
  background:var(--blue-bg);color:#fff;font-size:15px;font-weight:700;}
.err{color:#ff7b7b;font-size:12px;min-height:18px;margin-top:6px;}
.kp-disp{font-family:ui-monospace,Menlo,monospace;font-size:26px;font-weight:800;color:var(--amber);
  background:#0a0e14;border:1px solid var(--line);border-radius:10px;padding:10px;margin-bottom:10px;}
.kp-grid{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;}
.kp-key{padding:14px;font-size:20px;font-weight:700;background:var(--card2);border:1px solid var(--line);
  color:var(--txt);border-radius:10px;}
.pane-hdr{display:none;}
/* Tablet / iPad responsive 2-column dashboard — iPhone (<768 px) is untouched */
@media (min-width:768px){
  body{max-width:1160px;padding:max(14px,env(safe-area-inset-top)) max(18px,env(safe-area-inset-right)) max(22px,env(safe-area-inset-bottom)) max(18px,env(safe-area-inset-left));}
  .topbar{margin-bottom:12px;}
  .brand{font-size:18px;}
  .layout-grid{display:grid;grid-template-columns:1.05fr 1fr;gap:14px;align-items:start;}
  .card{padding:14px;margin-bottom:12px;border-radius:16px;}
  .freq{font-size:48px;padding:10px 0 8px;}
  .freq .hz{font-size:34px;}
  .freq.sub{font-size:20px;}
  .jog{height:56px;font-size:12px;margin:10px 0;}
  .step-btn,.chip{padding:11px 4px;font-size:14px;}
  .bars{height:18px;gap:4px;}
  .meter-val{font-size:17px;}
  .tabs{display:none;}
  .pane{display:block !important;}
  .pane-hdr{display:block;font-size:11px;color:var(--blue);font-weight:800;letter-spacing:1px;margin:0 0 8px;}
  .mox-btn{padding:18px;font-size:18px;}
}
</style>
</head>
<body>
<div class="topbar">
  <div class="brand"><span id="dot" class="dot"></span><span>ORION II</span></div>
  <div style="display:flex;gap:6px;">
    <button class="pill" id="btnLock" title="Lock/change PIN">PIN</button>
    <button class="pill" id="btnFreqModal">FREQ</button>
  </div>
</div>
<div id="txBanner" class="tx-banner">TRANSMITTING (MOX ON)</div>

<div class="layout-grid">
<div class="col-left">
<div class="card">
  <div class="meter-row">
    <span id="meterLabel">S-METER</span>
    <span id="meterVal" class="meter-val">--</span>
  </div>
  <div id="bars" class="bars"></div>
</div>

<div class="card">
  <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:8px;">
    <span class="sec-lbl" style="margin:0;">LIVE AUDIO</span>
    <span id="audStatus" style="font-size:11px;color:var(--muted);font-weight:600;">Off</span>
  </div>
  <div style="display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:8px;">
    <button id="btnRxAud" class="chip" style="padding:10px 6px;">🔊 RX AUDIO</button>
    <button id="btnTxAud" class="chip warn" style="padding:10px 6px;">🎙 TX MIC / PTT</button>
  </div>
  <div class="sl-row">
    <div class="sl-name">RX VOL</div>
    <input id="sl-rxGain" type="range" min="0" max="150" step="1" value="100">
    <div id="val-rxGain" class="sl-val">100%</div>
    <button id="btnAudTest" class="btn-sm" title="Test iPhone speaker" style="padding:4px 8px;">♪</button>
  </div>
  <div class="sl-row">
    <div class="sl-name">TX MIC</div>
    <input id="sl-txGain" type="range" min="0" max="200" step="1" value="100">
    <div id="val-txGain" class="sl-val">100%</div>
  </div>
  <div style="height:6px;background:#0a0e14;border:1px solid var(--line);border-radius:4px;overflow:hidden;margin-top:8px;">
    <div id="rxLvlBar" style="height:100%;width:0%;background:linear-gradient(90deg,#34c759,#ffd23c,#ff453a);transition:width 60ms linear;"></div>
  </div>
</div>

<div class="card">
  <div class="vfo-head">
    <span>VFO A &nbsp;<span id="modeBadge" style="color:var(--blue)">USB</span> &nbsp;<span id="bwBadge">2.4K</span></span>
    <span id="bandTag" class="band-tag">--</span>
  </div>
  <div id="freqA" class="freq">7.150.<span class="hz">000</span></div>
  <div style="display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin:6px 0 4px;" id="stepSel">
    <button class="chip" data-jstep="10" style="padding:6px 2px;font-size:12px;">10 Hz</button>
    <button class="chip" data-jstep="100" style="padding:6px 2px;font-size:12px;">100 Hz</button>
    <button class="chip" data-jstep="1000" style="padding:6px 2px;font-size:12px;">1 kHz</button>
  </div>
  <div id="jog" class="jog">DRAG TO TUNE (100 Hz)</div>
  <div class="step-grid" style="margin-bottom:6px;">
    <button class="step-btn" data-step="-10000">−10k</button>
    <button class="step-btn" data-step="-1000">−1k</button>
    <button class="step-btn" data-step="-100">−100</button>
    <button class="step-btn" data-step="-10">−10</button>
  </div>
  <div class="step-grid">
    <button class="step-btn" data-step="10">+10</button>
    <button class="step-btn" data-step="100">+100</button>
    <button class="step-btn" data-step="1000">+1k</button>
    <button class="step-btn" data-step="10000">+10k</button>
  </div>
  <div class="vfo-b-row">
    <div>
      <div style="font-size:10px;color:var(--muted);font-weight:700;">VFO B</div>
      <div id="freqB" class="freq sub">7.000.000</div>
    </div>
    <div style="display:flex;gap:6px;">
      <button class="btn-sm" id="btnMuteA">MUTE</button>
      <button class="btn-sm" id="btnLockA">LOCK</button>
      <button class="btn-sm" id="btnSwap">A⇄B</button>
    </div>
  </div>
</div>
</div><!-- /col-left -->

<div class="col-right">
<div class="card">
  <div class="sec-lbl">BAND</div>
  <div id="bandGrid" class="grid-band" style="margin-bottom:10px;"></div>
  <div class="sec-lbl">MODE</div>
  <div id="modeGrid" class="grid-mode" style="margin-bottom:10px;"></div>
  <div class="sec-lbl">FILTER</div>
  <div id="fltGrid" class="grid-flt"></div>
</div>

<div class="tabs">
  <button class="tab on" data-tab="rx">RX</button>
  <button class="tab" data-tab="dsp">DSP</button>
  <button class="tab" data-tab="tx">TX</button>
</div>
)html",
R"html(
<div id="pane-rx" class="card pane on">
  <div class="pane-hdr">RECEIVER (RX)</div>
  <div class="sl-row">
    <div class="sl-name">AF VOL</div>
    <button class="sl-step" data-sl="afVol" data-d="-1">−</button>
    <input id="sl-afVol" type="range" min="0" max="255" step="1">
    <button class="sl-step" data-sl="afVol" data-d="1">+</button>
    <div id="val-afVol" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">RF GAIN</div>
    <button class="sl-step" data-sl="rfGain" data-d="-1">−</button>
    <input id="sl-rfGain" type="range" min="0" max="100" step="1">
    <button class="sl-step" data-sl="rfGain" data-d="1">+</button>
    <div id="val-rfGain" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">PBT</div>
    <button class="sl-step" data-sl="pbt" data-d="-10">−</button>
    <input id="sl-pbt" type="range" min="-2000" max="2000" step="10">
    <button class="sl-step" data-sl="pbt" data-d="10">+</button>
    <div id="val-pbt" class="sl-val">0</div>
  </div>
  <div class="sec-lbl" style="margin-top:8px;">ATTENUATOR / PREAMP</div>
  <div class="att-row">
    <button class="chip" data-att="0">0</button>
    <button class="chip" data-att="1">6</button>
    <button class="chip" data-att="2">12</button>
    <button class="chip" data-att="3">18</button>
    <button class="chip" id="btnPre">PRE</button>
  </div>
</div>

<div id="pane-dsp" class="card pane">
  <div class="pane-hdr">DSP / AGC</div>
  <div class="sec-lbl">AGC</div>
  <div class="att-row" style="margin-top:0;margin-bottom:10px;">
    <button class="chip" data-agc="F">F</button>
    <button class="chip" data-agc="M">M</button>
    <button class="chip" data-agc="S">S</button>
    <button class="chip" data-agc="P">P</button>
    <button class="chip" data-agc="O">OFF</button>
  </div>
  <div class="sl-row">
    <div class="sl-name">THR µV</div>
    <button class="sl-step" data-sl="agcThr" data-d="-1">−</button>
    <input id="sl-agcThr" type="range" min="1" max="150" step="1">
    <button class="sl-step" data-sl="agcThr" data-d="1">+</button>
    <div id="val-agcThr" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">HNG s</div>
    <button class="sl-step" data-sl="agcHang" data-d="-0.1">−</button>
    <input id="sl-agcHang" type="range" min="0" max="10" step="0.1">
    <button class="sl-step" data-sl="agcHang" data-d="0.1">+</button>
    <div id="val-agcHang" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">DCY</div>
    <button class="sl-step" data-sl="agcDecay" data-d="-1">−</button>
    <input id="sl-agcDecay" type="range" min="1" max="500" step="1">
    <button class="sl-step" data-sl="agcDecay" data-d="1">+</button>
    <div id="val-agcDecay" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">NR</div>
    <button class="sl-step" data-sl="nr" data-d="-1">−</button>
    <input id="sl-nr" type="range" min="0" max="9" step="1">
    <button class="sl-step" data-sl="nr" data-d="1">+</button>
    <div id="val-nr" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">NB</div>
    <button class="sl-step" data-sl="nb" data-d="-1">−</button>
    <input id="sl-nb" type="range" min="0" max="9" step="1">
    <button class="sl-step" data-sl="nb" data-d="1">+</button>
    <div id="val-nb" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">ANF</div>
    <button class="sl-step" data-sl="anf" data-d="-1">−</button>
    <input id="sl-anf" type="range" min="0" max="9" step="1">
    <button class="sl-step" data-sl="anf" data-d="1">+</button>
    <div id="val-anf" class="sl-val">--</div>
  </div>
</div>

<div id="pane-tx" class="card pane">
  <div class="pane-hdr">TRANSMIT (TX)</div>
  <div class="sl-row">
    <div class="sl-name">PWR</div>
    <button class="sl-step" data-sl="txPower" data-d="-1">−</button>
    <input id="sl-txPower" type="range" min="0" max="100" step="1">
    <button class="sl-step" data-sl="txPower" data-d="1">+</button>
    <div id="val-txPower" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">MIC</div>
    <button class="sl-step" data-sl="micGain" data-d="-1">−</button>
    <input id="sl-micGain" type="range" min="0" max="100" step="1">
    <button class="sl-step" data-sl="micGain" data-d="1">+</button>
    <div id="val-micGain" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">TX BW</div>
    <button class="sl-step" data-sl="txFilter" data-d="-50">−</button>
    <input id="sl-txFilter" type="range" min="1500" max="3900" step="50">
    <button class="sl-step" data-sl="txFilter" data-d="50">+</button>
    <div id="val-txFilter" class="sl-val">--</div>
  </div>
  <div class="sl-row">
    <div class="sl-name">PROC</div>
    <button class="sl-step" data-sl="speechProc" data-d="-1">−</button>
    <input id="sl-speechProc" type="range" min="0" max="9" step="1">
    <button class="sl-step" data-sl="speechProc" data-d="1">+</button>
    <div id="val-speechProc" class="sl-val">--</div>
  </div>
  <div style="display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:8px;">
    <button id="btnTuner" class="chip" style="padding:11px 6px;">TUNER (OFF)</button>
    <button id="btnTune" class="chip warn" style="padding:11px 6px;">TUNE</button>
  </div>
  <button id="btnMox" class="mox-btn">MOX / PTT (OFF)</button>
</div>
</div><!-- /col-right -->
</div><!-- /layout-grid -->

<div id="pinModal" class="overlay">
  <div class="modal">
    <h2>Orion II Remote</h2>
    <p>Enter the PIN shown in <b>SDR ▾ → Mobile Remote…</b> on your PC.</p>
    <input id="pinInput" class="pin-in" inputmode="numeric" autocomplete="off" autocorrect="off" autocapitalize="off" maxlength="12" placeholder="PIN">
    <button id="pinSave" class="btn-pri">Unlock</button>
    <div id="pinErr" class="err"></div>
  </div>
</div>

<div id="kpModal" class="overlay">
  <div class="modal">
    <h2>Direct Frequency (kHz)</h2>
    <div id="kpDisp" class="kp-disp">7150.0</div>
    <div class="kp-grid">
      <button class="kp-key">1</button><button class="kp-key">2</button><button class="kp-key">3</button>
      <button class="kp-key">4</button><button class="kp-key">5</button><button class="kp-key">6</button>
      <button class="kp-key">7</button><button class="kp-key">8</button><button class="kp-key">9</button>
      <button class="kp-key">.</button><button class="kp-key">0</button><button class="kp-key">⌫</button>
    </div>
    <div style="display:flex;gap:8px;margin-top:10px;">
      <button id="kpCancel" class="btn-sm" style="flex:1;padding:11px;">Cancel</button>
      <button id="kpGo" class="btn-pri" style="flex:1;">Tune</button>
    </div>
  </div>
</div>
)html",
R"html(<script>
(() => {
  const qs = new URLSearchParams(location.search);
  let pin = qs.get('pin') || localStorage.getItem('orion_pin') || '';
  if (qs.get('pin')) { localStorage.setItem('orion_pin', pin); history.replaceState(null, '', '/'); }
  const bands = ['160','80','60','40','30','20','17','15','12','10','6'];
  const modes = ['USB','LSB','CWU','CWL','AM','FM'];
  const filters = {
    SSB: [1800,2400,2800,3000,3200,3600,4000,6000],
    CW:  [200,400,500,800],
    AM:  [4000,6000,8000,9000],
    FM:  [6000]
  };
  let state = null;
  let draggingSl = {};
  let pollTimer = null;
  let kpStr = '';

  const $ = id => document.getElementById(id);
  const barsEl = $('bars');
  for (let i=0;i<18;i++){ const d=document.createElement('div'); d.className='bar'; barsEl.appendChild(d); }

  const bandGrid = $('bandGrid');
  bands.forEach(b => {
    const el = document.createElement('button');
    el.className='chip'; el.textContent=b; el.dataset.band=b;
    el.onclick = () => sendCmd({cmd:'band', band:b});
    bandGrid.appendChild(el);
  });
  const modeGrid = $('modeGrid');
  modes.forEach(m => {
    const el = document.createElement('button');
    el.className='chip'; el.textContent=m; el.dataset.mode=m;
    el.onclick = () => sendCmd({cmd:'mode', mode:m});
    modeGrid.appendChild(el);
  });

  function modeGroup(m){ return (m==='CWU'||m==='CWL')?'CW':(m==='AM'||m==='FM'?m:'SSB'); }
  function fmtBw(hz){ return hz>=1000 ? (hz%1000===0 ? (hz/1000)+'K' : (hz/1000).toFixed(1)+'K') : hz+''; }
  function fmtFreqA(hz){
    const s = String(Math.round(hz||0)).padStart(7,'0');
    const khz = s.slice(0, s.length-3);
    const mhz = khz.slice(0, khz.length-3) || '0';
    const k3  = khz.slice(-3);
    const h3  = s.slice(-3);
    return `${mhz}.${k3}.<span class="hz">${h3}</span>`;
  }
  function fmtFreqPlain(hz){
    const s = String(Math.round(hz||0)).padStart(7,'0');
    const khz = s.slice(0, s.length-3);
    return `${khz.slice(0, khz.length-3)||'0'}.${khz.slice(-3)}.${s.slice(-3)}`;
  }

  function renderFilters(mode, bw){
    const list = filters[modeGroup(mode)] || filters.SSB;
    const fg = $('fltGrid');
    const key = list.join(',');
    if (fg.dataset.key !== key){
      fg.dataset.key = key; fg.innerHTML = '';
      list.forEach(hz => {
        const el = document.createElement('button');
        el.className='chip'; el.textContent=fmtBw(hz); el.dataset.bw=String(hz);
        el.onclick = () => sendCmd({cmd:'bw', hz});
        fg.appendChild(el);
      });
    }
    [...fg.children].forEach(el => el.classList.toggle('on', Number(el.dataset.bw) === Math.round(bw)));
  }

  function showPinModal(msg, resetInput=false){
    authBlocked = true;
    clearTimeout(pollTimer);
    $('pinErr').textContent = msg || '';
    const m = $('pinModal');
    const wasOpen = m.classList.contains('on');
    if (resetInput || !wasOpen) $('pinInput').value = pin;
    m.classList.add('on');
  }
  $('btnLock').onclick = () => showPinModal('', true);
  $('pinInput').addEventListener('keydown', e => { if (e.key === 'Enter') $('pinSave').click(); });
  $('pinSave').onclick = async () => {
    const candidate = $('pinInput').value.trim();
    if (!candidate){ $('pinErr').textContent = 'Enter your 4-digit PIN.'; return; }
    $('pinErr').textContent = 'Checking…';
    $('pinSave').disabled = true;
    try {
      const ctrl = new AbortController();
      const tmo = setTimeout(() => ctrl.abort(), 3000);
      const r = await fetch('/api/state', {headers:{'X-Pin': candidate}, signal: ctrl.signal, cache: 'no-store'});
      clearTimeout(tmo);
      if (r.status === 401){
        $('pinErr').textContent = 'Incorrect PIN — check SDR ▾ → iPhone Remote… on your PC.';
        return;
      }
      const j = await r.json();
      if (!j || !j.ok){ $('pinErr').textContent = 'Unexpected server response.'; return; }
      pin = candidate;
      localStorage.setItem('orion_pin', pin);
      authBlocked = false;
      $('pinErr').textContent = '';
      $('pinModal').classList.remove('on');
      render(j);
      scheduleNextPoll(600);
    } catch(e){
      $('pinErr').textContent = 'Could not reach PC — check Wi-Fi / Tailscale.';
    } finally {
      $('pinSave').disabled = false;
    }
  };

  let authBlocked = false;
  async function api(path, opts={}){
    const headers = Object.assign({'X-Pin': pin}, opts.headers||{});
    const ctrl = new AbortController();
    const tmo = setTimeout(() => ctrl.abort(), 2500);
    try {
      const r = await fetch(path, Object.assign({}, opts, {headers, signal: ctrl.signal, cache: 'no-store'}));
      if (r.status === 401){ showPinModal('Incorrect PIN — check SDR ▾ → iPhone Remote… on your PC.', false); throw new Error('401'); }
      authBlocked = false;
      return await r.json();
    } finally {
      clearTimeout(tmo);
    }
  }
  async function sendCmd(body){
    try{
      const j = await api('/api/cmd', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(body)});
      if (j && j.state) render(j.state);
      else poll();
    }catch(e){}
  }

  function setSlider(name, val, txt){
    if (draggingSl[name] || val === undefined || val === null || val < -9999) return;
    const el = $('sl-'+name);
    if (el && Number(el.value) !== Number(val)) el.value = val;
    const v = $('val-'+name);
    if (v) v.textContent = txt !== undefined ? txt : String(val);
  }

  function render(s){
    state = s;
    const dot = $('dot');
    dot.className = 'dot ' + ((s.tx || s.tuning) ? 'tx' : (s.connected ? 'ok' : 'warn'));
    $('txBanner').textContent = s.tuning ? 'TUNING CARRIER ACTIVE' : 'TRANSMITTING (MOX ON)';
    $('txBanner').classList.toggle('on', !!(s.tx || s.tuning));
    $('freqA').innerHTML = fmtFreqA(s.freqA);
    $('freqB').textContent = fmtFreqPlain(s.freqB);
    $('bandTag').textContent = s.bandA ? s.bandA+'m' : 'GEN';
    $('modeBadge').textContent = s.mode;
    $('bwBadge').textContent = fmtBw(s.bw);
    $('btnMuteA').classList.toggle('active', !!s.muteA);
    $('btnLockA').classList.toggle('active', !!s.lockA);

    const bars = barsEl.children;
    if (s.tx){
      $('meterLabel').textContent = `TX FWD / SWR ${Number(s.swr||1).toFixed(1)}`;
      $('meterVal').textContent = `${Math.round(s.fwdWatts||0)} W`;
      $('meterVal').className = 'meter-val tx';
      const lit = Math.round(Math.min(18, (s.fwdWatts||0)/100*18));
      for (let i=0;i<18;i++) bars[i].className = 'bar ' + (i<lit ? (i>=14?'r':i>=9?'y':'g') : '');
    } else {
      $('meterLabel').textContent = 'S-METER';
      $('meterVal').textContent = s.smeterLabel || '--';
      $('meterVal').className = 'meter-val';
      const frac = (s.smeterDb === null || s.smeterDb === undefined || isNaN(s.smeterDb)) ? 0 : Math.max(0, Math.min(1, (s.smeterDb + 54) / 114));
      const lit = Math.round(frac * 18);
      for (let i=0;i<18;i++) bars[i].className = 'bar ' + (i<lit ? (i>=14?'r':i>=9?'y':'g') : '');
    }

    [...bandGrid.children].forEach(el => el.classList.toggle('on', el.dataset.band === s.bandA));
    [...modeGrid.children].forEach(el => el.classList.toggle('on', el.dataset.mode === s.mode));
    renderFilters(s.mode, s.bw);

    const afEl = $('sl-afVol');
    if (s.afVolMax && Number(afEl.max) !== s.afVolMax) afEl.max = s.afVolMax;
    setSlider('afVol', s.afVol, s.afVol);
    setSlider('rfGain', s.rfGain, s.rfGain);
    setSlider('pbt', s.pbt, (s.pbt>0?'+':'')+s.pbt);
    document.querySelectorAll('[data-att]').forEach(el => el.classList.toggle('on', Number(el.dataset.att) === s.atten));
    $('btnPre').classList.toggle('on', !!s.preamp);

    document.querySelectorAll('[data-agc]').forEach(el => el.classList.toggle('on', el.dataset.agc === s.agc));
    if (s.agcThr >= 0) setSlider('agcThr', Math.round(s.agcThr), Math.round(s.agcThr));
    if (s.agcHang >= 0) setSlider('agcHang', s.agcHang, s.agcHang<=0 ? 'off' : Number(s.agcHang).toFixed(1));
    if (s.agcDecay >= 0) setSlider('agcDecay', s.agcDecay, s.agcDecay);
    if (s.nr >= 0) setSlider('nr', s.nr, s.nr===0?'off':s.nr);
    if (s.nb >= 0) setSlider('nb', s.nb, s.nb===0?'off':s.nb);
    if (s.anf >= 0) setSlider('anf', s.anf, s.anf===0?'off':s.anf);

    setSlider('txPower', s.txPower, s.txPower);
    setSlider('micGain', s.micGain, s.micGain);
    setSlider('txFilter', s.txFilter, s.txFilter);
    setSlider('speechProc', s.speechProc, s.speechProc===0?'off':s.speechProc);
    $('btnTuner').classList.toggle('on', !!s.tuner);
    $('btnTuner').textContent = s.tuner ? 'TUNER (ON)' : 'TUNER (OFF)';
    const tb = $('btnTune');
    tb.classList.toggle('on', !!s.tuning);
    tb.textContent = s.tuning ? 'TUNE (STOP)' : (s.tuner ? 'TUNE (AUTO)' : `TUNE (${s.tuneLevel||20}W)`);
    const mb = $('btnMox');
    mb.classList.toggle('on', !!s.tx);
    mb.textContent = s.tx ? 'MOX / PTT (ON — TAP TO UNKEY)' : 'MOX / PTT (OFF)';
  }

  let pollBusy = false, pollFail = 0;
  function scheduleNextPoll(ms){
    clearTimeout(pollTimer);
    if (document.hidden || authBlocked) return;
    pollTimer = setTimeout(poll, ms);
  }
  async function poll(){
    if (pollBusy || document.hidden || authBlocked) return;
    pollBusy = true;
    try{
      const j = await api('/api/state');
      if (j && j.ok) { pollFail = 0; render(j); }
    }catch(e){
      if (e.message !== '401') {
        pollFail = Math.min(pollFail + 1, 5);
        $('dot').className = 'dot warn';
      }
    } finally {
      pollBusy = false;
      if (!authBlocked) scheduleNextPoll(pollFail > 0 ? Math.min(3000, 600 * pollFail) : 600);
    }
  }

  document.querySelectorAll('[data-step]').forEach(b => {
    b.onclick = () => sendCmd({cmd:'stepA', delta:Number(b.dataset.step)});
  });
  $('btnSwap').onclick = () => sendCmd({cmd:'swap'});
  $('btnMuteA').onclick = () => sendCmd({cmd:'muteA', on:!(state && state.muteA)});
  $('btnLockA').onclick = () => sendCmd({cmd:'lockA', on:!(state && state.lockA)});
  document.querySelectorAll('[data-att]').forEach(b => {
    b.onclick = () => sendCmd({cmd:'atten', step:Number(b.dataset.att)});
  });
  $('btnPre').onclick = () => sendCmd({cmd:'preamp', on:!(state && state.preamp)});
  document.querySelectorAll('[data-agc]').forEach(b => {
    b.onclick = () => sendCmd({cmd:'agc', agc:b.dataset.agc});
  });
  $('btnTuner').onclick = () => sendCmd({cmd:'tuner', on:!(state && state.tuner)});
  $('btnTune').onclick = () => sendCmd({cmd:'tune', on:!(state && state.tuning)});
  $('btnMox').onclick = () => sendCmd({cmd:'mox', on:!(state && state.tx)});

  document.querySelectorAll('.tab').forEach(t => {
    t.onclick = () => {
      document.querySelectorAll('.tab').forEach(x => x.classList.toggle('on', x===t));
      document.querySelectorAll('.pane').forEach(p => p.classList.toggle('on', p.id==='pane-'+t.dataset.tab));
    };
  });

  ['afVol','rfGain','pbt','agcThr','agcHang','agcDecay','nr','nb','anf','txPower','micGain','txFilter','speechProc'].forEach(name => {
    const el = $('sl-'+name);
    let sendT = null;
    const fmt = v => (name==='pbt' ? (v>0?'+':'')+v : name==='agcHang' ? (Number(v)<=0?'off':Number(v).toFixed(1)) : (['nr','nb','anf','speechProc'].includes(name)&&Number(v)===0?'off':v));
    el.addEventListener('pointerdown', () => draggingSl[name] = true);
    el.addEventListener('pointerup', () => { draggingSl[name] = false; sendCmd({cmd:name, value:Number(el.value)}); });
    el.addEventListener('pointercancel', () => draggingSl[name] = false);
    el.addEventListener('input', () => {
      $('val-'+name).textContent = fmt(el.value);
      clearTimeout(sendT);
      sendT = setTimeout(() => sendCmd({cmd:name, value:Number(el.value)}), 80);
    });
  });
  document.querySelectorAll('.sl-step').forEach(b => {
    b.onclick = () => {
      const name = b.dataset.sl, d = Number(b.dataset.d), el = $('sl-'+name);
      const next = Math.max(Number(el.min), Math.min(Number(el.max), Number((Number(el.value)+d).toFixed(2))));
      el.value = next;
      el.dispatchEvent(new Event('input'));
    };
  });

  // Step size selector (10 Hz / 100 Hz / 1 kHz) persisted in localStorage
  let jogStepHz = Number(localStorage.getItem('orion_step') || 100);
  if (![10,100,1000].includes(jogStepHz)) jogStepHz = 100;
  function updateStepUi(){
    document.querySelectorAll('[data-jstep]').forEach(b => b.classList.toggle('on', Number(b.dataset.jstep) === jogStepHz));
    $('jog').textContent = 'DRAG TO TUNE (' + (jogStepHz >= 1000 ? '1 kHz' : jogStepHz + ' Hz') + ')';
  }
  document.querySelectorAll('[data-jstep]').forEach(b => {
    b.onclick = () => {
      jogStepHz = Number(b.dataset.jstep);
      localStorage.setItem('orion_step', String(jogStepHz));
      updateStepUi();
    };
  });
  updateStepUi();

  // Thumb drag-to-tune jog strip
  const jog = $('jog');
  let jogX = null, jogAcc = 0, jogT = null;
  jog.addEventListener('pointerdown', e => { jogX = e.clientX; jogAcc = 0; jog.setPointerCapture(e.pointerId); });
  jog.addEventListener('pointermove', e => {
    if (jogX === null) return;
    const dx = e.clientX - jogX; jogX = e.clientX;
    const step = jogStepHz;
    jogAcc += Math.round(dx * 0.45) * step;
    if (Math.abs(jogAcc) >= step && !jogT){
      const d = jogAcc; jogAcc = 0;
      jogT = setTimeout(() => jogT = null, 90);
      sendCmd({cmd:'stepA', delta:d});
    }
  });
  jog.addEventListener('pointerup', () => { jogX = null; });
  jog.addEventListener('pointercancel', () => { jogX = null; });

  // Direct frequency keypad (tap VFO A or FREQ)
  const openKp = () => {
    kpStr = state ? (state.freqA / 1000).toFixed(1) : '7150.0';
    $('kpDisp').textContent = kpStr;
    $('kpModal').classList.add('on');
  };
  $('freqA').onclick = openKp;
  $('btnFreqModal').onclick = openKp;
  $('kpCancel').onclick = () => $('kpModal').classList.remove('on');
  document.querySelectorAll('.kp-key').forEach(k => {
    k.onclick = () => {
      const t = k.textContent;
      if (t === '⌫') kpStr = kpStr.slice(0,-1);
      else if (t === '.' && kpStr.includes('.')) return;
      else if (kpStr.length < 9) kpStr += t;
      $('kpDisp').textContent = kpStr || '0';
    };
  });
  $('kpGo').onclick = () => {
    const khz = parseFloat(kpStr);
    if (!isNaN(khz) && khz >= 100 && khz <= 60000) sendCmd({cmd:'freqA', hz:Math.round(khz*1000)});
    $('kpModal').classList.remove('on');
  };

)html",
R"html(  // ---- Live bidirectional WebSocket audio (16 kHz Int16 LE mono) ----
  let audWs = null, audCtx = null, audRate = 16000, rxOn = false, txOn = false;
  let rxGainNode = null, rxNextTime = 0;
  let micStream = null, micSrc = null, micProc = null;
  let rxGainPct = 100, txGainPct = 100;
  let rxQueue = [], rxQueueLen = 0, rxBytesSec = 0, rxPeak = 0, rxStatT = 0;

  function setAudioSession(mode){
    try { if (navigator.audioSession) navigator.audioSession.type = mode; } catch(e){}
  }
  function setAudStatus(txt, color){
    const el = $('audStatus');
    el.textContent = txt;
    el.style.color = color || 'var(--muted)';
  }
  function updateAudBtns(){
    $('btnRxAud').classList.toggle('on', rxOn);
    $('btnRxAud').textContent = rxOn ? '🔊 RX LIVE' : '🔊 RX AUDIO';
    $('btnTxAud').classList.toggle('on', txOn);
    $('btnTxAud').textContent = txOn ? '🎙 TX LIVE (STOP)' : '🎙 TX MIC / PTT';
  }
  function ensureAudCtx(forMic=false){
    setAudioSession((forMic || txOn) ? 'play-and-record' : 'playback');
    if (!audCtx){
      const AC = window.AudioContext || window.webkitAudioContext;
      audCtx = new AC();
      rxGainNode = audCtx.createGain();
      rxGainNode.gain.value = rxGainPct / 100;
      rxGainNode.connect(audCtx.destination);
    }
    if (audCtx.state !== 'running') audCtx.resume().catch(()=>{});
    // Synchronous silent unlock pulse required by iOS Safari inside user tap.
    try {
      const sil = audCtx.createBuffer(1, 1, audCtx.sampleRate);
      const s = audCtx.createBufferSource();
      s.buffer = sil; s.connect(audCtx.destination); s.start(0);
    } catch(e){}
  }
  function playTestBeep(){
    ensureAudCtx();
    try {
      const osc = audCtx.createOscillator();
      const g = audCtx.createGain();
      osc.frequency.value = 600;
      g.gain.value = 0.15;
      osc.connect(g); g.connect(audCtx.destination);
      osc.start(); osc.stop(audCtx.currentTime + 0.25);
      setAudStatus('Test beep (' + audCtx.state + ')', 'var(--amber)');
    } catch(e){ setAudStatus('Beep err: ' + e.message, '#ff7b7b'); }
  }
  $('btnAudTest').onclick = playTestBeep;

  function flushRxAudio(){
    const minSamples = 960; // ~60 ms smooth chunks at 16 kHz
    if (!rxOn || txOn || !audCtx || rxQueueLen < minSamples) return;
    const merged = new Float32Array(rxQueueLen);
    let off = 0;
    for (const part of rxQueue){ merged.set(part, off); off += part.length; }
    rxQueue = []; rxQueueLen = 0;
    try {
      const buf = audCtx.createBuffer(1, merged.length, audRate);
      buf.copyToChannel(merged, 0);
      const src = audCtx.createBufferSource();
      src.buffer = buf;
      src.connect(rxGainNode);
      const now = audCtx.currentTime;
      if (rxNextTime < now + 0.01 || rxNextTime > now + 0.5) rxNextTime = now + 0.09;
      src.start(rxNextTime);
      rxNextTime += buf.duration;
    } catch(e){
      setAudStatus('Play err: ' + e.message, '#ff7b7b');
    }
  }
  function audioWsUrl(){
    if (location.protocol === 'https:')
      return `wss://${location.host}/audio?pin=${encodeURIComponent(pin)}`;
    const ap = (state && state.audioPort) ? state.audioPort : (Number(location.port || 8080) + 1);
    return `ws://${location.hostname}:${ap}/?pin=${encodeURIComponent(pin)}`;
  }
  function connectAudioWs(){
    return new Promise((resolve, reject) => {
      if (audWs && audWs.readyState === 1) return resolve(audWs);
      if (audWs) { try { audWs.close(); } catch(e){} audWs = null; }
      const ws = new WebSocket(audioWsUrl());
      ws.binaryType = 'arraybuffer';
      ws.onopen = () => { audWs = ws; resolve(ws); };
      ws.onerror = () => { setAudStatus('Audio WS error', '#ff7b7b'); reject(new Error('ws')); };
      ws.onclose = ev => {
        if (audWs === ws) audWs = null;
        if (txOn) stopTxMic(false);
        if (rxOn) { rxOn = false; updateAudBtns(); }
        $('rxLvlBar').style.width = '0%';
        setAudStatus(ev.code === 4001 ? 'Bad PIN' : 'Disconnected', 'var(--muted)');
      };
      ws.onmessage = ev => {
        if (typeof ev.data === 'string'){
          try {
            const m = JSON.parse(ev.data);
            if (m.type === 'hello' && m.rate) audRate = m.rate;
            else if (m.type === 'error') setAudStatus(m.msg || 'Audio error', '#ff7b7b');
            else if (m.type === 'txStopped'){
              stopTxMic(false);
              setAudStatus(m.reason || 'TX stopped', 'var(--amber)');
            } else if (m.type === 'txAck' && txOn){
              const pkPct = Math.min(100, Math.round(((m.peak || 0) / 32768) * 140));
              $('rxLvlBar').style.width = pkPct + '%';
              const kb = Math.round((m.bytes || 0) / 1024);
              setAudStatus(`TX PC recv ${kb} KB · ${pkPct}%`, '#ff7b7b');
            }
          } catch(e){}
          return;
        }
        if (!rxOn || txOn || !audCtx) return;
        const evenLen = ev.data.byteLength & ~1;
        if (evenLen < 2) return;
        const i16 = new Int16Array(ev.data, 0, evenLen / 2);
        const f32 = new Float32Array(i16.length);
        let pk = 0;
        for (let i=0;i<i16.length;i++){
          const v = i16[i] / 32768;
          f32[i] = v;
          const a = v < 0 ? -v : v;
          if (a > pk) pk = a;
        }
        if (pk > rxPeak) rxPeak = pk;
        rxBytesSec += evenLen;
        rxQueue.push(f32);
        rxQueueLen += f32.length;
        flushRxAudio();

        const nowMs = performance.now();
        if (nowMs - rxStatT >= 350){
          const pct = Math.min(100, Math.round(rxPeak * 125));
          $('rxLvlBar').style.width = pct + '%';
          const kbps = Math.round((rxBytesSec / Math.max(0.1, (nowMs - rxStatT)/1000)) / 1024);
          setAudStatus(`RX ${audCtx.state} · ${kbps} KB/s`, audCtx.state === 'running' ? 'var(--green)' : 'var(--amber)');
          rxBytesSec = 0; rxPeak = 0; rxStatT = nowMs;
        }
      };
    });
  }
)html",
R"html(  function downsampleToI16(f32, srcRate, dstRate){
    const gain = txGainPct / 100;
    if (srcRate === dstRate){
      const out = new Int16Array(f32.length);
      for (let i=0;i<f32.length;i++) out[i] = Math.max(-32768, Math.min(32767, Math.round(f32[i]*gain*32767)));
      return out;
    }
    const ratio = srcRate / dstRate;
    const len = Math.floor(f32.length / ratio);
    const out = new Int16Array(len);
    for (let i=0;i<len;i++){
      const p = i * ratio;
      const idx = Math.floor(p);
      const frac = p - idx;
      const s0 = f32[idx] || 0, s1 = f32[idx+1] !== undefined ? f32[idx+1] : s0;
      const v = (s0 + (s1 - s0) * frac) * gain;
      out[i] = Math.max(-32768, Math.min(32767, Math.round(v * 32767)));
    }
    return out;
  }
  function stopTxMic(notify=true){
    txOn = false;
    setAudioSession('playback');
    if (micProc){ try { micProc.disconnect(); } catch(e){} micProc = null; }
    if (window._ttcMicWorklet){ try { window._ttcMicWorklet.port.onmessage = null; window._ttcMicWorklet.disconnect(); } catch(e){} window._ttcMicWorklet = null; }
    if (micSrc){ try { micSrc.disconnect(); } catch(e){} micSrc = null; }
    if (micStream){ micStream.getTracks().forEach(t => t.stop()); micStream = null; }
    if (notify && audWs && audWs.readyState === 1) audWs.send(JSON.stringify({tx:false}));
    updateAudBtns();
    setAudStatus(rxOn ? 'RX live' : 'Off', rxOn ? 'var(--green)' : 'var(--muted)');
  }
  $('sl-rxGain').oninput = e => {
    rxGainPct = Number(e.target.value);
    $('val-rxGain').textContent = rxGainPct + '%';
    if (rxGainNode) rxGainNode.gain.value = rxGainPct / 100;
  };
  $('sl-txGain').oninput = e => {
    txGainPct = Number(e.target.value);
    $('val-txGain').textContent = txGainPct + '%';
  };
  $('btnRxAud').onclick = async () => {
    ensureAudCtx();
    if (rxOn){
      rxOn = false;
      rxQueue = []; rxQueueLen = 0;
      $('rxLvlBar').style.width = '0%';
      if (audWs && audWs.readyState === 1) audWs.send(JSON.stringify({rx:false}));
      if (!txOn && audWs) audWs.close();
      updateAudBtns();
      setAudStatus('Off', 'var(--muted)');
      return;
    }
    try {
      setAudStatus('Connecting…', 'var(--amber)');
      const ws = await connectAudioWs();
      rxOn = true;
      rxQueue = []; rxQueueLen = 0; rxBytesSec = 0; rxPeak = 0; rxStatT = performance.now();
      rxNextTime = audCtx.currentTime + 0.09;
      ws.send(JSON.stringify({rx:true}));
      updateAudBtns();
      setAudStatus('Waiting for PCM (' + audCtx.state + ')…', 'var(--amber)');
    } catch(e){}
  };
  $('btnTxAud').onclick = async () => {
    if (txOn) { stopTxMic(true); return; }
    if (!window.isSecureContext || !navigator.mediaDevices || !navigator.mediaDevices.getUserMedia){
      setAudStatus('Use HTTPS (Tailscale Serve) for mic', 'var(--amber)');
      return;
    }
    setAudioSession('play-and-record');
    ensureAudCtx(true);
    try {
      setAudStatus('Opening mic…', 'var(--amber)');
      try {
        // RX speaker is muted during TX, so disable echoCancellation/noiseSuppression
        // (iOS Safari often gates voice to zero when they are enabled).
        micStream = await navigator.mediaDevices.getUserMedia({
          audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: true }
        });
      } catch(e1){
        if (e1 && e1.name === 'OverconstrainedError')
          micStream = await navigator.mediaDevices.getUserMedia({ audio: true });
        else
          throw e1;
      }
      const ws = await connectAudioWs();
      if (audCtx.state !== 'running') { try { await audCtx.resume(); } catch(e){} }
      txOn = true;
      let txSentBytes = 0, txStatT = performance.now(), txLocalPeak = 0;
      const sendMicChunk = inp => {
        if (!txOn || !audWs || audWs.readyState !== 1) return;
        const pcm = downsampleToI16(inp, audCtx.sampleRate, audRate);
        if (!pcm.length) return;
        const copy = new Int16Array(pcm);
        audWs.send(copy.buffer);
        txSentBytes += copy.byteLength;
        for (let i=0;i<copy.length;i+=4){ const a = Math.abs(copy[i]); if (a > txLocalPeak) txLocalPeak = a; }
        const nowMs = performance.now();
        if (nowMs - txStatT >= 350){
          const pct = Math.min(100, Math.round((txLocalPeak / 32768) * 140));
          $('rxLvlBar').style.width = pct + '%';
          const kbps = Math.round((txSentBytes / Math.max(0.1, (nowMs - txStatT)/1000)) / 1024);
          setAudStatus(`TX ↑ ${kbps} KB/s (${audCtx.state})`, '#ff7b7b');
          txSentBytes = 0; txLocalPeak = 0; txStatT = nowMs;
        }
      };
      ws.send(JSON.stringify({tx:true}));
      micSrc = audCtx.createMediaStreamSource(micStream);
)html",
R"html(      let usedWorklet = false;
      if (audCtx.audioWorklet && window.AudioWorkletNode && window.Blob && window.URL){
        try {
          if (!window._ttcWorkletLoaded){
            const code = `class PcmCap extends AudioWorkletProcessor {
              constructor(){ super(); this._buf = []; }
              process(inputs){
                const ch = inputs[0] && inputs[0][0];
                if (ch){
                  for (let i=0;i<ch.length;i++) this._buf.push(ch[i]);
                  if (this._buf.length >= 1024){
                    this.port.postMessage(new Float32Array(this._buf));
                    this._buf = [];
                  }
                }
                return true;
              }
            } registerProcessor('ttc-pcm-cap', PcmCap);`;
            const url = URL.createObjectURL(new Blob([code], {type:'application/javascript'}));
            await audCtx.audioWorklet.addModule(url);
            URL.revokeObjectURL(url);
            window._ttcWorkletLoaded = true;
          }
          const node = new AudioWorkletNode(audCtx, 'ttc-pcm-cap');
          node.port.onmessage = ev => sendMicChunk(ev.data);
          micSrc.connect(node);
          node.connect(audCtx.destination);
          window._ttcMicWorklet = node;
          usedWorklet = true;
        } catch(we){ usedWorklet = false; }
      }
      if (!usedWorklet){
        micProc = audCtx.createScriptProcessor(2048, 1, 1);
        window._ttcMicProc = micProc;
        micProc.onaudioprocess = ev => {
          sendMicChunk(ev.inputBuffer.getChannelData(0));
          ev.outputBuffer.getChannelData(0).fill(0);
        };
        micSrc.connect(micProc);
        micProc.connect(audCtx.destination);
      }
      updateAudBtns();
      setAudStatus(`TX live (${usedWorklet?'WL':'SP'} · ${audCtx.state})`, '#ff7b7b');
    } catch(e){
      stopTxMic(false);
      const detail = (e && (e.name || e.message)) ? `${e.name || 'Err'}: ${e.message || ''}` : 'Mic error';
      setAudStatus(detail.slice(0, 42), '#ff7b7b');
    }
  };

  // Handle iPhone sleep/wake cleanly: pause polling when hidden, resume & heal on return.
  document.addEventListener('visibilitychange', () => {
    if (document.hidden){
      clearTimeout(pollTimer);
    } else {
      pollFail = 0;
      if (!authBlocked) poll();
      if (audCtx && audCtx.state !== 'running') audCtx.resume().catch(()=>{});
      if (rxOn && (!audWs || audWs.readyState !== 1)){
        connectAudioWs().then(ws => {
          rxNextTime = audCtx ? audCtx.currentTime + 0.09 : 0;
          ws.send(JSON.stringify({rx:true}));
          setAudStatus('Reconnected', 'var(--green)');
        }).catch(()=>{});
      }
    }
  });

  if (!pin){ showPinModal('Enter your 4-digit PIN to connect.', true); }
  else { poll(); }
})();
</script>
</body>
</html>
)html"
    };
    QByteArray out;
    for (const char* p : kParts) out.append(p);
    return out;
}

} // namespace ttc
