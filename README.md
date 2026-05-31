# CanSat GCS — Ground Control Software

> Professional aerospace-grade single-page web application for real-time CanSat mission monitoring, GPS tracking, mission control, and data management.

---

## Project Overview

CanSat GCS is a complete browser-based Ground Control Software built with HTML5, CSS3, and Vanilla JavaScript. It requires no backend server — everything runs in a modern Chromium browser (Chrome/Edge).

### Features

| Feature | Description |
|---|---|
| **Real-Time Telemetry** | Parses and displays 18-field CSV telemetry packets from serial or WebSocket |
| **Container Telemetry** | Altitude, Pressure, Temperature, Descent Rate, Battery, GPS, Packet Count |
| **Payload Telemetry** | Roll, Pitch, Yaw, Separation Status, Parachute Status, Int Temp, Signal |
| **Error Code System** | Live 4-digit fault code (D1–D4) with pulse animation on faults |
| **5 Real-Time Graphs** | Altitude, Pressure, Temperature, Descent Rate, Battery (Chart.js) |
| **GPS Tracking Map** | Leaflet.js + OpenStreetMap with live marker, trajectory polyline, GPS-lost overlay |
| **3D Orientation** | Three.js 3D CanSat model with Euler rotation (Roll/Pitch/Yaw) |
| **Artificial Horizon** | Canvas 2D pitch/roll indicator with numeric RPY readouts |
| **Live Video** | MediaDevices API camera selection and streaming |
| **Mission Control** | Manual Separation, Emergency Parachute, Redundant Activation commands |
| **CSV Export** | One-click export of all telemetry to timestamped `.csv` |
| **Graph Export** | Export each of the 5 graphs as `.png` images |
| **Session Persistence** | localStorage saves telemetry log; prompts restore on reload |
| **Mission Clock** | Elapsed time display with PC time sync |

---

## File Structure

```
NEXUS-GCS/
├── index.html                  # D-01: Complete self-contained GCS application
├── arduino_telemetry_sim.ino   # D-02: Arduino dummy telemetry generator
├── test_serial.py              # D-03: PySerial test harness + WS relay
├── README.md                   # D-04: This documentation
└── sample_telemetry.csv        # D-05: 50-row sample telemetry log
```

---

## Setup and Installation

### Requirements

- **Browser**: Google Chrome ≥ 89 or Microsoft Edge ≥ 89 (Chromium-based)
- **Context**: Must be served from `localhost` or HTTPS (Web Serial API requirement)
- **Hardware**: WeGyanik Kit or any Arduino-compatible microcontroller (for live data)
- **Optional**: Python 3.7+ with `pyserial` and `websockets` packages

### Running the GCS

1. **Serve locally** (recommended):
   ```bash
   # Python built-in server
   cd NEXUS-GCS/
   python3 -m http.server 8000
   ```
   Then open: `http://localhost:8000`

2. **Open directly** (some features may not work due to browser security):
   - Double-click `index.html` — Web Serial API will be blocked on `file://`
   - Use the localhost server method above

> ⚠ **Important**: Web Serial API only works on `localhost` or HTTPS. Running `index.html` from `file://` will disable serial port access.

---

## Telemetry Packet Format

Each packet is a comma-separated string, `\n`-terminated, starting with `$`.

```
$TEAM_ID,MISSION_TIME,PACKET_COUNT,ALTITUDE,PRESSURE,TEMP,DESCENT_RATE,BATTERY,GPS_LAT,GPS_LON,GPS_ALT,ROLL,PITCH,YAW,SEP_STATUS,CHUTE_STATUS,INT_TEMP,SIGNAL\n
```

### Field Definitions

| Field | Type | Unit | Description |
|---|---|---|---|
| TEAM_ID | string | — | Team identifier (e.g. `CSAT01`) |
| MISSION_TIME | float | seconds | Elapsed mission time |
| PACKET_COUNT | int | — | Running packet number |
| ALTITUDE | float | m | Barometric altitude |
| PRESSURE | float | hPa | Atmospheric pressure |
| TEMP | float | °C | External temperature |
| DESCENT_RATE | float | m/s | Vertical descent speed |
| BATTERY | float | V | Battery voltage |
| GPS_LAT | float | degrees | GPS Latitude (0.0 = no fix) |
| GPS_LON | float | degrees | GPS Longitude (0.0 = no fix) |
| GPS_ALT | float | m | GPS Altitude |
| ROLL | float | degrees | Roll angle |
| PITCH | float | degrees | Pitch angle |
| YAW | float | degrees | Yaw angle |
| SEP_STATUS | int | 0/1 | Payload separation (1=separated) |
| CHUTE_STATUS | int | 0/1 | Parachute status (1=active) |
| INT_TEMP | float | °C | Internal electronics temperature |
| SIGNAL | int | dBm | RF signal strength |

**Example valid packet:**
```
$CSAT01,42.50,43,756.30,932.15,14.80,9.10,4.195,12.971623,77.594574,758.20,2.10,-1.10,45.30,1,0,29.50,-65
```

---

## Connecting the Microcontroller

### Hardware Setup

1. Connect WeGyanik Kit / Arduino to your PC via USB.
2. Install the `arduino_telemetry_sim.ino` sketch via Arduino IDE.
3. Select the correct board and COM port in Arduino IDE.
4. Upload the sketch at 9600 baud.

### GCS Connection (Web Serial)

1. Open GCS in Chrome at `http://localhost:8000`
2. Set **Mode** to `Web Serial`, **Baud** to `9600`
3. Click **▶ START** → Select your COM port in the browser dialog
4. Telemetry will begin appearing immediately

### GCS Connection (WebSocket)

1. Run `test_serial.py` with `--ws-relay` flag (see below)
2. Set GCS **Mode** to `WebSocket`, URL to `ws://localhost:8080`
3. Click **▶ START**

---

## Running Tests

### Serial Monitor Test

```bash
pip install pyserial
python test_serial.py --list              # List available ports
python test_serial.py --port /dev/ttyUSB0 --baud 9600
```

On Windows:
```bash
python test_serial.py --port COM3 --baud 9600
```

### WebSocket Relay Mode

```bash
pip install pyserial websockets
python test_serial.py --port /dev/ttyUSB0 --baud 9600 --ws-relay
```
Then connect GCS in WebSocket mode to `ws://localhost:8080`.

### Simulation Phases

The Arduino sketch cycles through 6 phases (15 seconds each) to test all error code states:

| Phase | Duration | Error Code | Condition |
|---|---|---|---|
| 0 | 15s | `0000` | Normal descent (9 m/s, GPS valid, separated, no chute) |
| 1 | 15s | `1000` | Descent rate fault (15 m/s) |
| 2 | 15s | `0100` | GPS loss (lat=0, lon=0) |
| 3 | 15s | `0010` | Separation failure (SEP_STATUS=0) |
| 4 | 15s | `0001` | Parachute active (CHUTE_STATUS=1) |
| 5 | 15s | `1111` | All faults simultaneously |

---

## Error Code Reference

| Code | D1 | D2 | D3 | D4 | Meaning |
|---|---|---|---|---|---|
| `0000` | 0 | 0 | 0 | 0 | All systems nominal |
| `1000` | 1 | 0 | 0 | 0 | Descent rate outside 8–10 m/s |
| `0100` | 0 | 1 | 0 | 0 | GPS unavailable (no fix) |
| `0010` | 0 | 0 | 1 | 0 | Payload not separated |
| `0001` | 0 | 0 | 0 | 1 | Emergency parachute active |
| `1111` | 1 | 1 | 1 | 1 | All faults active |

### Digit Definitions

- **D1 (Descent Rate)**: `0` = 8–10 m/s safe range | `1` = outside range
- **D2 (GPS)**: `0` = valid GPS fix | `1` = GPS_LAT=0 AND GPS_LON=0
- **D3 (Separation)**: `0` = SEP_STATUS=1 (separated) | `1` = SEP_STATUS=0
- **D4 (Parachute)**: `0` = CHUTE_STATUS=0 (inactive) | `1` = CHUTE_STATUS=1 or CMD_EMERGENCY_CHUTE sent

---

## Mission Control Commands

| Button | Command String | Description |
|---|---|---|
| MANUAL SEPARATION | `CMD_MANUAL_SEP\n` | Triggers payload physical separation |
| EMERGENCY PARACHUTE | `CMD_EMERGENCY_CHUTE\n` | Deploys parachute (irreversible) |
| REDUNDANT ACTIVATION | `CMD_REDUNDANT\n` | Activates backup subsystem (configurable) |

All commands require a confirmation dialog. Command status shows: `PENDING → SENT → ACK/TIMEOUT`.

---

## Data Export

| Export | Button | Output |
|---|---|---|
| CSV | `⬇ CSV` | `cansat_telemetry_YYYYMMDD_HHMMSS.csv` |
| Graphs | `⬇ GRAPHS` | `graph_altitude.png`, `graph_pressure.png`, `graph_temperature.png`, `graph_descent_rate.png`, `graph_battery.png` |

---

## Known Limitations

1. **Web Serial API**: Chrome/Edge only. Firefox does not support it.
2. **HTTPS Requirement**: Web Serial API requires `localhost` or HTTPS.
3. **Three.js OrbitControls**: Not loaded from CDN in current build (manual inspection via keyboard not available; model rotates via telemetry only).
4. **GPS Zero Check**: GPS loss is detected by `lat==0 AND lon==0`. A GPS fix at exactly 0°N 0°E would be a false positive (unlikely in practice).
5. **localStorage Limit**: ~5MB. Long missions with >10,000 packets may exceed this; only last 500 packets are persisted.

## Future Improvements

- [ ] Add WebRTC for lower-latency video streaming
- [ ] Implement real-time packet rate / data quality indicator
- [ ] Add altitude AGL calculation (GPS vs barometric fusion)
- [ ] Add flight phase auto-detection (pre-launch, ascent, descent, landing)
- [ ] Implement command ACK parsing from microcontroller responses
- [ ] Add configurable alert thresholds for all telemetry fields
- [ ] Add mission timeline event log panel
- [ ] Support multiple simultaneous payloads

---

*CanSat GCS — Built for the WeGyanik Kit CanSat Mission*
# NEXUS-GCS
