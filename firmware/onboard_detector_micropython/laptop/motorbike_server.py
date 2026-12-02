"""Shows the ESP32-C6 and MPU6050 tilt as a live 3D motorbike.

Install once:  python -m pip install fastapi uvicorn websockets bleak
Run:           python motorbike_server.py
"""

import asyncio
import json
import socket
import sys
import threading
import webbrowser
from contextlib import asynccontextmanager

import uvicorn
from bleak import BleakClient, BleakScanner
from fastapi import FastAPI, WebSocket, WebSocketDisconnect
from fastapi.responses import HTMLResponse

DEVICE_NAME = "XIAO-MPU6050"
DATA_UUID = "8f1a0002-5b6e-4c2a-9d3f-7e2b1c4a6d10"
ALERT_UUID = "8f1a0003-5b6e-4c2a-9d3f-7e2b1c4a6d10"  # fall detector on the board (new firmware only)
PORT = 8000

clients = set()
board_status = {"type": "status", "connected": False, "text": "Starting Bluetooth...", "name": DEVICE_NAME}
latest_reading = None
latest_alert = None


def wake_clients():
    for changed in clients:
        changed.set()


def set_status(text, connected=False):
    global board_status
    print(text)
    board_status = {"type": "status", "connected": connected, "text": text, "name": DEVICE_NAME}
    wake_clients()


def publish_reading(roll, pitch):
    global latest_reading
    latest_reading = {"type": "data", "roll": roll, "pitch": pitch}
    wake_clients()


def on_data(_sender, data):
    try:
        roll, pitch = data.decode().split(",")
        publish_reading(float(roll), float(pitch))
    except ValueError:
        print("Could not read:", data)


def on_alert(_sender, data):
    # "READY", "FALL,<score>,<tilt>" or "UPRIGHT" from the board's fall detector
    global latest_alert
    parts = data.decode(errors="replace").strip().split(",")
    latest_alert = {"type": "board", "event": parts[0], "values": parts[1:]}
    print("Board:", ",".join(parts))
    wake_clients()


async def ble_loop():
    while True:
        try:
            set_status(f"Looking for {DEVICE_NAME}...")
            device = await BleakScanner.find_device_by_name(DEVICE_NAME, timeout=10)
            if device is None:
                set_status("Board not found. Check that it has power and that Thonny is closed.")
                await asyncio.sleep(1)
                continue

            set_status(f"Found the board at {device.address}. Connecting...")
            disconnected = asyncio.Event()
            async with BleakClient(device, disconnected_callback=lambda _: disconnected.set()) as client:
                await client.start_notify(DATA_UUID, on_data)
                try:
                    await client.start_notify(ALERT_UUID, on_alert)
                    detector = " (fall detector on the board is on)"
                except Exception:
                    detector = " (old firmware: tilt alarm only)"
                set_status(f"Connected to {DEVICE_NAME}{detector}", connected=True)
                await disconnected.wait()
            set_status("Connection lost. Reconnecting...")
        except asyncio.CancelledError:
            raise
        except Exception as error:
            if "powered on" in str(error):
                set_status("Bluetooth is off on this laptop. Please turn it on.")
            else:
                set_status(f"Could not connect: {error}. Trying again...")
            await asyncio.sleep(2)


@asynccontextmanager
async def lifespan(_app):
    task = asyncio.create_task(ble_loop())
    yield
    task.cancel()


app = FastAPI(lifespan=lifespan)


@app.get("/", response_class=HTMLResponse)
async def home():
    return HTML_PAGE


@app.websocket("/ws")
async def live_data(socket: WebSocket):
    await socket.accept()
    changed = asyncio.Event()
    changed.set()
    clients.add(changed)
    sent_status = None
    sent_reading = None
    sent_alert = latest_alert  # only alerts that arrive after the page opened

    async def send_updates():
        nonlocal sent_status, sent_reading, sent_alert
        while True:
            await changed.wait()
            changed.clear()
            # Only the newest reading is sent, so a slow page never falls behind
            if board_status is not sent_status:
                sent_status = board_status
                await socket.send_text(json.dumps(sent_status))
            if latest_reading is not sent_reading:
                sent_reading = latest_reading
                await socket.send_text(json.dumps(sent_reading))
            if latest_alert is not sent_alert:
                sent_alert = latest_alert
                await socket.send_text(json.dumps(sent_alert))

    sender = asyncio.create_task(send_updates())
    try:
        while True:
            await socket.receive_text()  # only here to notice when the page closes
    except WebSocketDisconnect:
        pass
    finally:
        sender.cancel()
        clients.discard(changed)


HTML_PAGE = r"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Motorbike Tilt Monitor</title>
<style>
  :root {
    --bg: #101315;
    --panel: #171b1e;
    --line: #2b3236;
    --text: #edf0f1;
    --muted: #9aa5aa;
    --stable: #4ade80;
    --lean: #fbbf24;
    --danger: #f87171;
    --state: var(--muted);
  }
  * { box-sizing: border-box; }
  html, body { height: 100%; margin: 0; }
  body {
    display: grid;
    grid-template-columns: 340px 1fr;
    background: var(--bg);
    color: var(--text);
    font: 15px/1.45 system-ui, -apple-system, "Segoe UI", sans-serif;
  }
  aside {
    display: flex;
    flex-direction: column;
    gap: 22px;
    padding: 24px;
    background: var(--panel);
    border-right: 1px solid var(--line);
    overflow-y: auto;
  }
  h1 { margin: 0; font-size: 15px; font-weight: 600; color: var(--muted); }
  h2 { margin: 0 0 10px; font-size: 13px; font-weight: 600; color: var(--muted); }
  #status { font-size: 44px; font-weight: 700; line-height: 1.05; color: var(--state); margin-top: 6px; }
  #detail { color: var(--muted); margin-top: 6px; min-height: 22px; }
  .meter-head { display: flex; justify-content: space-between; align-items: baseline; }
  .value { font-size: 24px; font-weight: 600; font-variant-numeric: tabular-nums; }
  .meter { position: relative; height: 8px; margin: 8px 0 16px; background: #252b2f; border-radius: 4px; }
  .meter::after { content: ""; position: absolute; left: 50%; top: -3px; width: 1px; height: 14px; background: var(--muted); }
  .meter i { position: absolute; top: 0; height: 100%; background: var(--state); border-radius: 4px; }
  button {
    width: 100%;
    padding: 11px 14px;
    color: var(--text);
    background: #252b2f;
    border: 1px solid var(--line);
    border-radius: 7px;
    font: inherit;
    font-weight: 600;
    cursor: pointer;
  }
  button:hover:not(:disabled) { background: #30373c; }
  button:disabled { opacity: .5; cursor: default; }
  button:focus-visible, input:focus-visible, summary:focus-visible { outline: 2px solid var(--text); outline-offset: 2px; }
  button.primary { background: var(--text); color: var(--bg); border-color: var(--text); }
  button.primary:hover:not(:disabled) { background: #fff; }
  .stack { display: grid; gap: 10px; }
  .note { margin: 0; color: var(--muted); font-size: 13px; }
  #connection { font-weight: 600; }
  label { display: flex; align-items: center; gap: 8px; }
  input[type=range] { width: 100%; accent-color: var(--text); }
  .slider { display: grid; gap: 2px; margin-top: 10px; }
  .slider div { display: flex; justify-content: space-between; color: var(--muted); font-size: 13px; }
  summary { cursor: pointer; font-weight: 600; }
  main { position: relative; min-width: 0; }
  canvas { display: block; width: 100%; height: 100%; touch-action: none; cursor: grab; }
  #hint { position: absolute; right: 16px; bottom: 12px; color: var(--muted); font-size: 13px; pointer-events: none; }
  #loadError { position: absolute; inset: 0; display: none; place-items: center; padding: 24px; text-align: center; color: var(--muted); }
  .setting { justify-content: space-between; }
  .setting input { width: 76px; padding: 6px 8px; color: var(--text); background: #252b2f; border: 1px solid var(--line); border-radius: 6px; font: inherit; }
  #alert { position: fixed; inset: 0; z-index: 10; display: grid; place-items: center; padding: 16px; background: rgba(120, 16, 16, .82); }
  #alert[hidden] { display: none; }
  #alert > div { width: min(460px, 100%); padding: 28px; background: var(--panel); border: 2px solid var(--danger); border-radius: 12px; }
  #alert h2 { margin: 0 0 10px; color: var(--danger); font-size: 34px; line-height: 1.1; font-weight: 700; }
  #alert p { margin: 0 0 20px; font-size: 16px; }
  @media (max-width: 760px) {
    body { grid-template-columns: 1fr; grid-template-rows: 48vh auto; height: auto; }
    main { grid-row: 1; height: 48vh; }
    aside { grid-row: 2; border-right: 0; border-top: 1px solid var(--line); padding: 20px 16px; }
    #status { font-size: 36px; }
  }
</style>
</head>
<body>
<aside>
  <section aria-live="polite">
    <h1>Motorbike tilt monitor</h1>
    <div id="status">Not connected</div>
    <div id="detail">The server connects to the board by itself.</div>
  </section>

  <section>
    <div class="meter-head"><h2>Lean</h2><span class="value" id="leanValue">0°</span></div>
    <div class="meter"><i id="leanBar"></i></div>
    <div class="meter-head"><h2>Nose</h2><span class="value" id="noseValue">0°</span></div>
    <div class="meter"><i id="noseBar"></i></div>
  </section>

  <section class="stack">
    <div id="connection">Connecting to the server...</div>
    <button id="zeroBtn" disabled>Set this position as upright</button>
    <p class="note" id="message">Hold the sensor the way it sits on the bike, then press “Set this position as upright”.</p>
  </section>

  <section>
    <h2>If the bike moves the wrong way</h2>
    <div class="stack">
      <label><input type="checkbox" id="flipLean"> Reverse left and right</label>
      <label><input type="checkbox" id="flipNose"> Reverse nose up and down</label>
      <label><input type="checkbox" id="swapAxes"> Swap lean and nose</label>
    </div>
  </section>

  <section>
    <h2>Accident alert</h2>
    <div class="stack">
      <label class="setting">Fall angle (degrees) <input type="number" id="fallAngle" min="50" max="90" step="1" value="60"></label>
      <label class="setting">Alert after (seconds) <input type="number" id="alertSeconds" min="1" max="60" step="1" value="5"></label>
      <p class="note">Click anywhere on this page once so the alarm sound can play.</p>
    </div>
  </section>

  <details id="demoPanel">
    <summary>Try without the board</summary>
    <div class="slider">
      <div><span>Lean</span><span id="demoLeanText">0°</span></div>
      <input type="range" id="demoLean" min="-120" max="120" value="0" aria-label="Test lean angle">
    </div>
    <div class="slider">
      <div><span>Nose</span><span id="demoNoseText">0°</span></div>
      <input type="range" id="demoNose" min="-90" max="90" value="0" aria-label="Test nose angle">
    </div>
  </details>
</aside>

<main>
  <canvas id="scene" aria-label="3D motorbike that follows the sensor's tilt"></canvas>
  <div id="hint">Drag to look around</div>
  <div id="loadError">The 3D part could not load. Check your internet connection and refresh this page.</div>
</main>

<div id="alert" role="alertdialog" aria-modal="true" aria-labelledby="alertTitle" aria-describedby="alertText" hidden>
  <div>
    <h2 id="alertTitle">Possible accident</h2>
    <p id="alertText"></p>
    <button class="primary" id="alertOk">Rider is OK</button>
  </div>
</div>

<script src="https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/three.min.js"></script>
<script>
// Angle limits, in degrees. Change these to suit your bike.
const STABLE_LIMIT = 15;
const WARNING_LIMIT = 45;
const FALL_HOLD_MS = 600;
const RECOVER_MARGIN = 20;
const RECOVER_HOLD_MS = 1000;
const NO_DATA_MS = 2000;

const $ = id => document.getElementById(id);
let lastLabel = "";
const wrap = a => ((a + 540) % 360 + 360) % 360 - 180;

const state = {
  raw: { roll: 0, pitch: 0 },
  offset: { roll: 0, pitch: 0 },
  target: { lean: 0, nose: 0 },
  shown: { lean: 0, nose: 0 },
  device: null,
  lastData: 0,
  dataCount: 0,
  connected: false,
  fallen: false,
  overSince: null,
  underSince: null,
  fallenSince: null,
  calibrated: false,
  alertOn: false,
  alertDismissed: false,
};

/* ---------- Turning sensor numbers into bike angles ---------- */
function updateTarget() {
  let lean = wrap(state.raw.roll - state.offset.roll);
  let nose = wrap(state.raw.pitch - state.offset.pitch);
  // Sensor X points forward: a positive pitch means the nose goes down
  nose = -nose;
  if ($("swapAxes").checked) [lean, nose] = [nose, lean];
  if ($("flipLean").checked) lean = -lean;
  if ($("flipNose").checked) nose = -nose;
  state.target.lean = lean;
  state.target.nose = nose;
}

function onData(text) {
  const parts = text.split(",").map(Number);
  if (parts.length !== 2 || parts.some(Number.isNaN)) return;
  state.raw.roll = parts[0];
  state.raw.pitch = parts[1];
  state.lastData = performance.now();
  state.dataCount++;
  updateTarget();
}

// Show how many readings arrive each second
setInterval(() => {
  if (state.connected && state.device) {
    $("connection").textContent = "Bluetooth: " + state.device.name + ", " + state.dataCount + " readings a second";
  }
  state.dataCount = 0;
}, 1000);

/* ---------- Live data from the Python server ---------- */
function setBoardStatus(connected, text, name) {
  if (connected && !state.connected) {
    state.connected = true;
    state.device = { name };
    state.lastData = performance.now();
    $("zeroBtn").disabled = false;
    $("demoPanel").open = false;
    $("demoPanel").hidden = true;
  } else if (!connected && state.connected) {
    state.connected = false;
    state.device = null;
    $("zeroBtn").disabled = true;
    $("demoPanel").hidden = false;
    state.target.lean = 0;
    state.target.nose = 0;
    resetFall();
    lastLabel = "";
    $("status").textContent = "Not connected";
    $("detail").textContent = "The server connects to the board by itself.";
    document.documentElement.style.setProperty("--state", "var(--muted)");
  }
  if (!connected) $("connection").textContent = text;
}

function connectToServer() {
  const socket = new WebSocket("ws://" + location.host + "/ws");
  socket.onmessage = event => {
    const message = JSON.parse(event.data);
    if (message.type === "status") setBoardStatus(message.connected, message.text, message.name);
    else if (message.type === "board") onBoardEvent(message.event, message.values);
    else onData(message.roll + "," + message.pitch);
  };
  socket.onclose = () => {
    setBoardStatus(false, "The Python server has stopped. Trying again...");
    setTimeout(connectToServer, 1000);
  };
}

$("zeroBtn").addEventListener("click", () => {
  state.offset.roll = state.raw.roll;
  state.offset.pitch = state.raw.pitch;
  updateTarget();
  resetFall();
  state.calibrated = true;
  $("message").textContent = "Upright position saved. Accident alerts are on.";
});

["flipLean", "flipNose", "swapAxes"].forEach(id => {
  $(id).addEventListener("change", () => {
    if (state.connected) updateTarget();
  });
});

function onDemoInput() {
  const lean = Number($("demoLean").value);
  const nose = Number($("demoNose").value);
  $("demoLeanText").textContent = lean + "°";
  $("demoNoseText").textContent = nose + "°";
  state.target.lean = lean;
  state.target.nose = nose;
}
$("demoLean").addEventListener("input", onDemoInput);
$("demoNose").addEventListener("input", onDemoInput);

/* ---------- Stable, leaning or fallen ---------- */
function setting(id, fallback) {
  const input = $(id);
  const value = Number(input.value);
  if (input.value === "" || Number.isNaN(value)) return fallback;
  return Math.min(Number(input.max), Math.max(Number(input.min), value));
}
const fallLimit = () => setting("fallAngle", 60);
const alertSeconds = () => setting("alertSeconds", 5);
// Before "upright" is set, the sensor's angle means nothing, so no alarm yet
const alertsArmed = () => !state.connected || state.calibrated;

function resetFall() {
  state.fallen = false;
  state.overSince = null;
  state.underSince = null;
  state.fallenSince = null;
  state.alertDismissed = false;
}

let audio = null;
let alarmTimer = null;
function beep() {
  if (!audio) return;
  [0, 0.25].forEach(delay => {
    const tone = audio.createOscillator();
    const volume = audio.createGain();
    tone.frequency.value = 880;
    volume.gain.value = 0.25;
    tone.connect(volume).connect(audio.destination);
    tone.start(audio.currentTime + delay);
    tone.stop(audio.currentTime + delay + 0.18);
  });
}
// Browsers only allow sound after someone has clicked on the page
document.addEventListener("pointerdown", () => {
  try {
    audio = audio || new AudioContext();
    audio.resume();
  } catch (error) {
    audio = null;
  }
});

// The board's own fall detector (trained model + lying-down check) confirmed a crash
function onBoardEvent(event, values) {
  // one alarm per fall: the board repeats FALL while the bike is down, and says UPRIGHT once it is picked up
  if (event === "FALL" && !state.alertOn && !state.boardFall) {
    state.boardFall = true;
    showAlert("The fall detector on the bike confirmed a crash (score " + values[0] + ", bike tilted " + values[1] +
      " deg) at " + new Date().toLocaleTimeString() + ". Check on the rider now.");
  } else if (event === "UPRIGHT") {
    state.boardFall = false;
    $("message").textContent = "The bike has been picked up again.";
  }
}

function showAlert(text) {
  const seconds = alertSeconds();
  state.alertOn = true;
  $("alertText").textContent = text || ("The bike has been down for " + seconds + " seconds. Detected at " +
    new Date().toLocaleTimeString() + ". Check on the rider now.");
  $("alert").hidden = false;
  $("alertOk").focus();
  document.title = "ACCIDENT ALERT";
  beep();
  alarmTimer = setInterval(beep, 1000);
}

$("alertOk").addEventListener("click", () => {
  state.alertOn = false;
  state.alertDismissed = true;
  $("alert").hidden = true;
  document.title = "Motorbike Tilt Monitor";
  clearInterval(alarmTimer);
});

function updateFall(now) {
  const worst = Math.max(Math.abs(state.target.lean), Math.abs(state.target.nose));
  if (!state.fallen) {
    if (worst >= fallLimit()) {
      state.overSince = state.overSince ?? now;
      if (now - state.overSince >= FALL_HOLD_MS) {
        state.fallen = true;
        state.underSince = null;
      }
    } else {
      state.overSince = null;
    }
  } else if (worst < fallLimit() - RECOVER_MARGIN) {
    state.underSince = state.underSince ?? now;
    if (now - state.underSince >= RECOVER_HOLD_MS) {
      state.fallen = false;
      state.overSince = null;
      state.fallenSince = null;
      state.alertDismissed = false;
    }
  } else {
    state.underSince = null;
  }

  if (state.fallen) {
    state.fallenSince = state.fallenSince ?? now;
    const waited = now - state.fallenSince;
    if (alertsArmed() && !state.alertOn && !state.alertDismissed && waited >= alertSeconds() * 1000) showAlert();
  }
}
// Runs on a timer, because the 3D animation pauses when this tab is in the background
setInterval(() => updateFall(performance.now()), 100);

function describe(now) {
  const { lean, nose } = state.target;
  const side = lean > 0 ? "right" : "left";
  const absLean = Math.abs(lean);
  if (state.connected && now - state.lastData > NO_DATA_MS) {
    return { label: "No data", detail: "The board has stopped sending numbers.", color: "--muted", ring: 0x9aa5aa };
  }
  if (state.fallen) {
    let detail = state.alertOn ? "Alarm is on. Check on the rider." : "Marked as OK. Waiting for the bike to be picked up.";
    if (!alertsArmed()) detail = "Set the upright position to turn on accident alerts.";
    else if (!state.alertOn && !state.alertDismissed) {
      const left = Math.ceil(alertSeconds() - (now - (state.fallenSince ?? now)) / 1000);
      detail = "Accident alert in " + Math.max(left, 0) + " seconds.";
    }
    return { label: "Fallen", detail, color: "--danger", ring: 0xf87171 };
  }
  if (absLean >= WARNING_LIMIT || Math.abs(nose) >= WARNING_LIMIT) {
    return { label: "Danger", detail: "Very steep angle. Close to falling.", color: "--danger", ring: 0xf87171 };
  }
  if (nose >= STABLE_LIMIT && nose >= absLean) {
    return { label: "Nose up", detail: "The front is lifted, like a wheelie.", color: "--lean", ring: 0xfbbf24 };
  }
  if (nose <= -STABLE_LIMIT && -nose >= absLean) {
    return { label: "Nose down", detail: "The back is lifted, or the bike is going downhill.", color: "--lean", ring: 0xfbbf24 };
  }
  if (absLean >= STABLE_LIMIT) {
    return { label: "Leaning " + side, detail: "Normal for turning a corner.", color: "--lean", ring: 0xfbbf24 };
  }
  return { label: "Stable", detail: "The bike is upright.", color: "--stable", ring: 0x4ade80 };
}

function setMeter(bar, angle) {
  const size = Math.min(Math.abs(angle), 90) / 90 * 50;
  bar.style.width = size + "%";
  bar.style.left = (angle >= 0 ? 50 : 50 - size) + "%";
}

function angleText(angle, positive, negative) {
  const rounded = Math.round(Math.abs(angle));
  if (rounded === 0) return "0°";
  return (angle > 0 ? positive : negative) + " " + rounded + "°";
}

function updatePanel(info) {
  if (state.connected || state.target.lean || state.target.nose || $("demoPanel").open) {
    if (info.label !== lastLabel) {
      $("status").textContent = info.label;
      document.documentElement.style.setProperty("--state", "var(" + info.color + ")");
      lastLabel = info.label;
    }
    if ($("detail").textContent !== info.detail) $("detail").textContent = info.detail;
  }
  $("leanValue").textContent = angleText(state.shown.lean, "Right", "Left");
  $("noseValue").textContent = angleText(state.shown.nose, "Up", "Down");
  setMeter($("leanBar"), state.shown.lean);
  setMeter($("noseBar"), state.shown.nose);
}

/* ---------- 3D scene ---------- */
if (typeof THREE === "undefined") {
  $("loadError").style.display = "grid";
  $("hint").style.display = "none";
} else {
  startScene();
}

function startScene() {
  const canvas = $("scene");
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;

  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x101315);
  const camera = new THREE.PerspectiveCamera(38, 1, 0.1, 100);
  const lookAt = new THREE.Vector3(0, 0.55, 0);

  scene.add(new THREE.HemisphereLight(0xdfe8ee, 0x20262a, 0.75));
  const sun = new THREE.DirectionalLight(0xffffff, 0.9);
  sun.position.set(3, 6, 4);
  sun.castShadow = true;
  sun.shadow.mapSize.set(2048, 2048);
  Object.assign(sun.shadow.camera, { left: -3, right: 3, top: 3, bottom: -3 });
  scene.add(sun);

  const ground = new THREE.Mesh(new THREE.CircleGeometry(12, 64), new THREE.MeshStandardMaterial({ color: 0x171b1e }));
  ground.rotation.x = -Math.PI / 2;
  ground.receiveShadow = true;
  scene.add(ground);

  const grid = new THREE.GridHelper(24, 48, 0x2b3236, 0x20262a);
  grid.position.y = 0.002;
  scene.add(grid);

  const ringMaterial = new THREE.MeshBasicMaterial({ color: 0x9aa5aa });
  const ring = new THREE.Mesh(new THREE.RingGeometry(1.5, 1.55, 96), ringMaterial);
  ring.rotation.x = -Math.PI / 2;
  ring.position.y = 0.006;
  scene.add(ring);

  const bike = buildBike();
  bike.rotation.order = "ZXY";
  scene.add(bike);

  /* Drag to look around */
  const view = { angle: 0.75, height: 0.3, distance: 4.6 };
  function placeCamera() {
    const flat = Math.cos(view.height) * view.distance;
    camera.position.set(Math.sin(view.angle) * flat, lookAt.y + Math.sin(view.height) * view.distance, Math.cos(view.angle) * flat);
    camera.lookAt(lookAt);
  }
  let dragging = null;
  canvas.addEventListener("pointerdown", e => {
    dragging = { x: e.clientX, y: e.clientY };
    canvas.setPointerCapture(e.pointerId);
    canvas.style.cursor = "grabbing";
  });
  canvas.addEventListener("pointermove", e => {
    if (!dragging) return;
    view.angle -= (e.clientX - dragging.x) * 0.008;
    view.height = Math.min(1.3, Math.max(0.05, view.height + (e.clientY - dragging.y) * 0.006));
    dragging = { x: e.clientX, y: e.clientY };
    placeCamera();
  });
  const stopDrag = () => { dragging = null; canvas.style.cursor = "grab"; };
  canvas.addEventListener("pointerup", stopDrag);
  canvas.addEventListener("pointercancel", stopDrag);
  canvas.addEventListener("wheel", e => {
    e.preventDefault();
    view.distance = Math.min(9, Math.max(2.5, view.distance + e.deltaY * 0.003));
    placeCamera();
  }, { passive: false });

  function resize() {
    const box = canvas.parentElement.getBoundingClientRect();
    renderer.setSize(box.width, box.height, false);
    camera.aspect = box.width / box.height;
    camera.updateProjectionMatrix();
  }
  new ResizeObserver(resize).observe(canvas.parentElement);
  resize();
  placeCamera();

  /* Animation */
  const bounds = new THREE.Box3();
  let lastFrame = performance.now();
  function frame(now) {
    const dt = Math.min((now - lastFrame) / 1000, 0.1);
    lastFrame = now;

    // Only a light glide, so the bike stays close to the latest reading
    const glide = 1 - Math.exp(-dt * 35);
    state.shown.lean += wrap(state.target.lean - state.shown.lean) * glide;
    state.shown.nose += wrap(state.target.nose - state.shown.nose) * glide;
    state.shown.lean = wrap(state.shown.lean);
    state.shown.nose = wrap(state.shown.nose);

    bike.rotation.x = THREE.MathUtils.degToRad(state.shown.lean);
    bike.rotation.z = THREE.MathUtils.degToRad(state.shown.nose);
    // Rest the lowest part of the bike on the ground
    bike.position.y = 0;
    bike.updateMatrixWorld(true);
    bounds.setFromObject(bike);
    bike.position.y = -bounds.min.y;

    const info = describe(now);
    updatePanel(info);
    ringMaterial.color.setHex(info.ring);

    renderer.render(scene, camera);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
}

function buildBike() {
  const bike = new THREE.Group();
  const paint = new THREE.MeshStandardMaterial({ color: 0xd9432f, roughness: 0.35, metalness: 0.25 });
  const dark = new THREE.MeshStandardMaterial({ color: 0x24292d, roughness: 0.65, metalness: 0.4 });
  const metal = new THREE.MeshStandardMaterial({ color: 0xaab3b8, roughness: 0.3, metalness: 0.85 });
  const rubber = new THREE.MeshStandardMaterial({ color: 0x0c0e0f, roughness: 0.9 });
  const seatMat = new THREE.MeshStandardMaterial({ color: 0x15181a, roughness: 0.8 });
  const headMat = new THREE.MeshStandardMaterial({ color: 0xfff4d6, emissive: 0xffe9a8, emissiveIntensity: 0.8 });
  const tailMat = new THREE.MeshStandardMaterial({ color: 0xff4040, emissive: 0xff2020, emissiveIntensity: 0.9 });

  function add(mesh) {
    mesh.castShadow = true;
    mesh.receiveShadow = true;
    bike.add(mesh);
    return mesh;
  }
  function tube(a, b, radius, material) {
    const from = new THREE.Vector3(...a);
    const to = new THREE.Vector3(...b);
    const line = to.clone().sub(from);
    const mesh = new THREE.Mesh(new THREE.CylinderGeometry(radius, radius, line.length(), 16), material);
    mesh.position.copy(from).addScaledVector(line, 0.5);
    mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), line.normalize());
    return add(mesh);
  }
  function blob(pos, scale, material) {
    const mesh = new THREE.Mesh(new THREE.SphereGeometry(1, 32, 20), material);
    mesh.position.set(...pos);
    mesh.scale.set(...scale);
    return add(mesh);
  }
  function wheel(x) {
    const y = 0.34;
    const tyre = new THREE.Mesh(new THREE.TorusGeometry(0.28, 0.06, 16, 48), rubber);
    tyre.position.set(x, y, 0);
    add(tyre);
    const rim = new THREE.Mesh(new THREE.TorusGeometry(0.225, 0.012, 8, 48), metal);
    rim.position.set(x, y, 0);
    add(rim);
    for (let i = 0; i < 12; i++) {
      const a = i / 12 * Math.PI * 2;
      tube([x, y, 0], [x + Math.cos(a) * 0.225, y + Math.sin(a) * 0.225, 0], 0.004, metal);
    }
    tube([x, y, -0.045], [x, y, 0.045], 0.035, dark);
  }

  wheel(0.78);
  wheel(-0.78);

  // Front fork and handlebars
  for (const z of [-0.07, 0.07]) tube([0.78, 0.34, z], [0.47, 1.03, z], 0.018, metal);
  tube([0.47, 1.03, -0.07], [0.47, 1.03, 0.07], 0.024, dark);
  tube([0.45, 1.1, -0.34], [0.45, 1.1, 0.34], 0.015, dark);
  tube([0.47, 1.03, 0], [0.45, 1.1, 0], 0.018, dark);
  for (const z of [-0.34, 0.34]) tube([0.45, 1.1, z * 0.76], [0.45, 1.1, z], 0.024, rubber);

  // Headlight and front mudguard
  blob([0.59, 0.96, 0], [0.075, 0.075, 0.075], headMat);
  const fender = add(new THREE.Mesh(new THREE.TorusGeometry(0.37, 0.018, 8, 32, Math.PI * 0.7), paint));
  fender.position.set(0.78, 0.34, 0);
  fender.rotation.z = Math.PI * 0.2;
  fender.scale.z = 3;

  // Frame
  tube([0.47, 0.98, 0], [-0.3, 0.88, 0], 0.024, dark);
  tube([0.45, 0.92, 0], [0.04, 0.42, 0], 0.022, dark);
  tube([-0.3, 0.88, 0], [-0.1, 0.46, 0], 0.022, dark);
  tube([0.04, 0.42, 0], [-0.1, 0.46, 0], 0.024, dark);

  // Rear arm and shock absorber
  for (const z of [-0.075, 0.075]) tube([-0.1, 0.46, z], [-0.78, 0.34, z], 0.018, dark);
  tube([-0.12, 0.84, 0.04], [-0.42, 0.42, 0.075], 0.014, metal);

  // Engine
  const engine = add(new THREE.Mesh(new THREE.BoxGeometry(0.42, 0.28, 0.24), dark));
  engine.position.set(0.1, 0.58, 0);
  const cylinder = tube([0.14, 0.7, 0], [0.22, 0.86, 0], 0.09, metal);
  cylinder.scale.z = 1.05;
  const cover = add(new THREE.Mesh(new THREE.CylinderGeometry(0.11, 0.11, 0.03, 32), metal));
  cover.position.set(0.04, 0.54, 0.13);
  cover.rotation.x = Math.PI / 2;

  // Exhaust
  tube([0.2, 0.52, 0.13], [0.0, 0.34, 0.17], 0.024, metal);
  tube([0.0, 0.34, 0.17], [-0.3, 0.37, 0.18], 0.024, metal);
  tube([-0.3, 0.37, 0.18], [-0.72, 0.5, 0.18], 0.052, metal);

  // Tank, seat and tail
  blob([0.14, 1.0, 0], [0.31, 0.135, 0.15], paint);
  blob([-0.36, 0.93, 0], [0.37, 0.062, 0.135], seatMat);
  blob([-0.69, 0.96, 0], [0.16, 0.055, 0.1], paint);
  blob([-0.85, 0.95, 0], [0.025, 0.025, 0.06], tailMat);
  const rearFender = add(new THREE.Mesh(new THREE.TorusGeometry(0.37, 0.016, 8, 32, Math.PI * 0.42), paint));
  rearFender.position.set(-0.78, 0.34, 0);
  rearFender.rotation.z = Math.PI * 0.42;
  rearFender.scale.z = 3;
  return bike;
}

onDemoInput();
connectToServer();
</script>
</body>
</html>
"""


def find_free_port():
    for port in range(PORT, PORT + 10):
        with socket.socket() as test_socket:
            try:
                test_socket.bind(("127.0.0.1", port))
                return port
            except OSError:
                continue
    raise SystemExit(f"Ports {PORT} to {PORT + 9} are all in use. Close the other server windows and try again.")


if __name__ == "__main__":
    port = find_free_port()
    address = f"http://localhost:{port}"
    print(f"Open {address} in your browser. Press Ctrl+C to stop.")
    if "--no-browser" not in sys.argv:
        threading.Timer(1.5, webbrowser.open, [address]).start()
    uvicorn.run(app, host="127.0.0.1", port=port, log_level="warning")
