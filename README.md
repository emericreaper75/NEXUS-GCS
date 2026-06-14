# NEXUS GCS — CanSat Ground Control Software

Professional single-page Ground Control Software (GCS) developed for CanSat mission monitoring, telemetry visualization, mission control, tracking, and payload orientation analysis.

Developed as part of the CanSat and CubeSat Project at JNTUA College of Engineering, Anantapur.

---

## Project Overview

NEXUS GCS is a browser-based Ground Control Software built using:

* HTML5
* CSS3
* Vanilla JavaScript
* Chart.js
* Leaflet.js
* Three.js
* Web Serial API
* WebSocket Communication

The application provides real-time telemetry acquisition, mission monitoring, GPS tracking, orientation visualization, command execution, data logging, and mission analysis through a single-page interface.

No backend server is required for normal operation. The application runs directly inside a modern Chromium-based browser.

---

## Key Features

### Mission Operations

* Real-time telemetry reception
* Mission phase monitoring
* Mission elapsed time clock
* Connection management
* Serial and WebSocket communication modes

### Telemetry Monitoring

Container Telemetry:

* Altitude
* Pressure
* Temperature
* Descent Rate
* Battery Voltage
* GPS Latitude
* GPS Longitude
* GPS Altitude
* Packet Count
* Mission Time

Payload Telemetry:

* Roll
* Pitch
* Yaw
* Separation Status
* Parachute Status
* Internal Temperature
* Signal Strength

### Error Detection System

Four-digit fault monitoring system:

| Digit | Function                   |
| ----- | -------------------------- |
| D1    | Descent Rate Fault         |
| D2    | GPS Loss Detection         |
| D3    | Separation Failure         |
| D4    | Emergency Parachute Status |

Real-time fault indication includes:

* Visual fault alerts
* Animated fault indicators
* GPS loss warning overlay
* Fault status descriptions

### Mission Control

Critical command interface:

* Manual Separation
* Emergency Parachute Deployment
* Redundant System Activation

Features include:

* Command confirmation dialogs
* Command status tracking
* Timeout monitoring
* Command transmission logging

### Real-Time Graphing

Five live telemetry graphs:

* Altitude
* Pressure
* Temperature
* Descent Rate
* Battery Voltage

Implemented using Chart.js with rolling telemetry windows.

### GPS Tracking

Features:

* Live position tracking
* Mission trajectory visualization
* OpenStreetMap integration
* Leaflet.js mapping
* GPS signal loss detection

### Orientation Visualization

Implemented using Three.js and Canvas.

Components:

* 3D CanSat model
* Roll visualization
* Pitch visualization
* Yaw visualization
* Artificial Horizon
* Numerical RPY readouts

### Live Video System

Camera monitoring subsystem:

* Camera selection
* Live video feed
* MediaDevices API integration
* Video status monitoring

### Data Management

* CSV telemetry export
* Graph image export
* Session persistence
* Local storage recovery
* Telemetry log restoration

---

## Repository Structure

NEXUS-GCS/

├── index.html
├── test_serial.py
├── arduino_telemetry_sim.ino
├── sample_telemetry.csv
└── README.md

### File Descriptions

#### index.html

Primary Ground Control Software application.

Contains:

* User Interface
* Telemetry Processing
* Graphing System
* GPS Tracking
* Mission Control
* Orientation Visualization
* Video Streaming

#### test_serial.py

PySerial-based telemetry monitor and WebSocket relay utility.

Functions:

* Serial port monitoring
* Packet validation
* Error code computation
* WebSocket telemetry relay

#### arduino_telemetry_sim.ino

NodeMCU ESP8266 telemetry simulator.

Provides:

* Simulated telemetry packets
* Mission phase emulation
* Fault condition generation
* GCS testing support

#### sample_telemetry.csv

Reference telemetry dataset used for testing and validation.

---

## Software Requirements

### Browser

* Google Chrome
* Microsoft Edge

### Python

Python 3.8+

Required packages:

pip install pyserial websockets

---

## Running the Ground Control Software

Start a local web server:

python -m http.server 8000

Open:

http://localhost:8000

Web Serial API requires localhost or HTTPS.

---

---

## Serial Testing

List available ports:

python test_serial.py --list

Connect to a serial device:

python test_serial.py --port COM3 --baud 9600

Linux:

python test_serial.py --port /dev/ttyUSB0 --baud 9600

---

## WebSocket Relay Mode

Run:

python test_serial.py --port COM3 --baud 9600 --ws-relay

Connect the GCS to:

ws://localhost:8080

---

## Mission Phase Workflow

1. Pre-Launch
2. Ascent
3. Descent
4. Separation
5. Recovery

Mission phases can advance automatically through telemetry conditions or manually through the interface.

---

## Data Export

### Telemetry Export

CSV export of complete mission telemetry logs.

### Graph Export

PNG export of:

* Altitude
* Pressure
* Temperature
* Descent Rate
* Battery Voltage

---

## Persistence Features

Telemetry sessions are stored locally.

Capabilities:

* Automatic telemetry backup
* Session restoration after reload
* Recovery prompt on startup

---

## Technologies Used

* HTML5
* CSS3
* JavaScript ES6
* Chart.js
* Leaflet.js
* OpenStreetMap
* Three.js
* Web Serial API
* WebSocket
* PySerial

---

## Team

NEXUS Team

JNTUA College of Engineering, Anantapur

CanSat Ground Control Software Project
