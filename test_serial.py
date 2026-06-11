#!/usr/bin/env python3
"""
CanSat GCS — PySerial Test & WebSocket Relay Script
File: test_serial.py

USAGE:
  # Basic serial monitor (prints packets to console):
  python test_serial.py --port COM3 --baud 9600

  # On Linux/macOS:
  python test_serial.py --port /dev/ttyUSB0 --baud 9600

  # With WebSocket relay server (relays serial to GCS WebSocket mode):
  python test_serial.py --port /dev/ttyUSB0 --baud 9600 --ws-relay

INSTALLATION:
  pip install pyserial websockets

DESCRIPTION:
  Reads telemetry packets from a serial port connected to the CanSat
  microcontroller (or Arduino telemetry simulator sketch).
  Validates packet format ($-prefix, 18 comma-separated fields).
  Optionally relays packets over WebSocket to the GCS running in
  WebSocket mode (ws://localhost:8080).
"""

import serial
import serial.tools.list_ports
import argparse
import asyncio
import threading
import sys
import time
from datetime import datetime

# ─── OPTIONAL: WebSocket support ─────────────────────────────────────────────
try:
    # pyrefly: ignore [missing-import]
    import websockets
    WEBSOCKETS_AVAILABLE = True
except ImportError:
    WEBSOCKETS_AVAILABLE = False

# ─── CONSTANTS ───────────────────────────────────────────────────────────────
EXPECTED_FIELD_COUNT = 18   # Number of fields in a valid telemetry packet
WS_HOST = "localhost"
WS_PORT = 8080

# ─── PACKET FIELD NAMES (for display) ────────────────────────────────────────
FIELD_NAMES = [
    "TEAM_ID", "MISSION_TIME", "PACKET_COUNT", "ALTITUDE",
    "PRESSURE", "TEMP", "DESCENT_RATE", "BATTERY",
    "GPS_LAT", "GPS_LON", "GPS_ALT",
    "ROLL", "PITCH", "YAW",
    "SEP_STATUS", "CHUTE_STATUS", "INT_TEMP", "SIGNAL"
]

# ─── SHARED STATE ─────────────────────────────────────────────────────────────
ws_clients = set()
latest_packet = None
packet_queue = None
ws_loop = None

# ─── UTILITY: List available serial ports ────────────────────────────────────
def list_ports():
    """Print all available serial ports to console."""
    ports = serial.tools.list_ports.comports()
    if not ports:
        print("[INFO] No serial ports found.")
        return
    print("[INFO] Available serial ports:")
    for p in ports:
        print(f"  {p.device:20s} — {p.description}")

# ─── UTILITY: Validate and parse a telemetry packet ──────────────────────────
def parse_packet(raw_line: str):
    """
    Validate and parse a telemetry packet string.

    Args:
        raw_line: Raw string from serial (e.g., "$CSAT01,12.5,10,...\n")

    Returns:
        dict with parsed fields, or None if packet is malformed.
    """
    line = raw_line.strip()
    if not line.startswith('$'):
        return None  # Must start with '$'

    fields = line[1:].split(',')  # Remove leading '$' then split
    if len(fields) != EXPECTED_FIELD_COUNT:
        return None  # Wrong number of fields

    parsed = {}
    try:
        parsed['TEAM_ID']       = fields[0]
        parsed['MISSION_TIME']  = float(fields[1])
        parsed['PACKET_COUNT']  = int(fields[2])
        parsed['ALTITUDE']      = float(fields[3])
        parsed['PRESSURE']      = float(fields[4])
        parsed['TEMP']          = float(fields[5])
        parsed['DESCENT_RATE']  = float(fields[6])
        parsed['BATTERY']       = float(fields[7])
        parsed['GPS_LAT']       = float(fields[8])
        parsed['GPS_LON']       = float(fields[9])
        parsed['GPS_ALT']       = float(fields[10])
        parsed['ROLL']          = float(fields[11])
        parsed['PITCH']         = float(fields[12])
        parsed['YAW']           = float(fields[13])
        parsed['SEP_STATUS']    = int(fields[14])
        parsed['CHUTE_STATUS']  = int(fields[15])
        parsed['INT_TEMP']      = float(fields[16])
        parsed['SIGNAL']        = int(fields[17])
    except (ValueError, IndexError) as e:
        print(f"[WARN] Parse error: {e} — raw: {line}")
        return None

    return parsed

# ─── UTILITY: Compute error code from parsed packet ──────────────────────────
def compute_error_code(parsed: dict) -> str:
    """
    Compute 4-digit error code from parsed telemetry fields.
    D1: Descent rate outside 8–10 m/s → 1
    D2: GPS unavailable (lat==0 AND lon==0) → 1
    D3: SEP_STATUS=0 (not separated) → 1
    D4: CHUTE_STATUS=1 (chute active) → 1
    """
    d1 = '0' if 8.0 <= parsed['DESCENT_RATE'] <= 10.0 else '1'
    d2 = '1' if (parsed['GPS_LAT'] == 0.0 and parsed['GPS_LON'] == 0.0) else '0'
    d3 = '0' if parsed['SEP_STATUS'] == 1 else '1'
    d4 = '1' if parsed['CHUTE_STATUS'] == 1 else '0'
    return f"{d1}{d2}{d3}{d4}"

# ─── SERIAL READER ───────────────────────────────────────────────────────────
def read_serial(port: str, baud: int, ws_relay: bool):
    """
    Continuously read from serial port, validate packets, and optionally
    push to WebSocket queue.
    """
    global latest_packet

    print(f"\n[SERIAL] Connecting to {port} @ {baud} baud...")
    try:
        ser = serial.Serial(port, baud, timeout=1)
    except serial.SerialException as e:
        print(f"[ERROR] Cannot open serial port: {e}")
        sys.exit(1)

    print(f"[SERIAL] Connected. Listening for telemetry...\n")
    buffer = ""
    packet_num = 0

    while True:
        try:
            # Read available bytes and decode
            raw = ser.readline()
            if not raw:
                continue

            line = raw.decode('utf-8', errors='replace').strip()

            # Skip comment lines from the Arduino sketch
            if line.startswith('#'):
                print(f"[INFO] {line}")
                continue

            if not line:
                continue

            if "$" in line and not line.startswith("$"):
                idx = line.find("$")
                line = line[idx:]

            # Parse and validate
            parsed = parse_packet(line)
            if parsed is None:
                print(f"[WARN] Malformed packet discarded: {line[:60]}...")
                continue

            packet_num += 1
            error_code = compute_error_code(parsed)
            ts = datetime.now().strftime("%H:%M:%S.%f")[:-3]

            # Pretty-print to console
            print(f"[{ts}] PKT#{packet_num:05d} | ERR:{error_code} | "
                  f"ALT:{parsed['ALTITUDE']:7.1f}m | "
                  f"DR:{parsed['DESCENT_RATE']:5.2f}m/s | "
                  f"BAT:{parsed['BATTERY']:.3f}V | "
                  f"GPS:{parsed['GPS_LAT']:.5f},{parsed['GPS_LON']:.5f} | "
                  f"RPY:{parsed['ROLL']:.1f}°/{parsed['PITCH']:.1f}°/{parsed['YAW']:.1f}°")

            # Push to WebSocket queue if relay mode enabled
            if ws_relay and WEBSOCKETS_AVAILABLE and packet_queue and ws_loop:
                asyncio.run_coroutine_threadsafe(
                    packet_queue.put(line),
                    ws_loop
                )
            latest_packet = line

        except serial.SerialException as e:
            print(f"[ERROR] Serial error: {e}")
            break
        except KeyboardInterrupt:
            print("\n[INFO] Interrupted by user.")
            break

    ser.close()
    print("[SERIAL] Port closed.")

# ─── WEBSOCKET SERVER (relay mode) ───────────────────────────────────────────
async def ws_handler(websocket, path=None):
    """Handle a WebSocket client connection — relay packets from serial."""
    ws_clients.add(websocket)
    client_addr = websocket.remote_address
    print(f"[WS] Client connected: {client_addr}")
    try:
        async for _ in websocket:
            pass  # We don't expect inbound messages from GCS
    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        ws_clients.discard(websocket)
        print(f"[WS] Client disconnected: {client_addr}")

async def ws_broadcaster():
    """Continuously relay queued packets to all connected WebSocket clients."""
    while True:
        if packet_queue:
            packet = await packet_queue.get()
            disconnected = set()
            for ws in ws_clients:
                try:
                    await ws.send(packet)
                except websockets.exceptions.ConnectionClosed:
                    disconnected.add(ws)
            for ws in disconnected:
                ws_clients.discard(ws)
                
async def run_ws_server():
    global ws_loop
    global packet_queue

    ws_loop = asyncio.get_running_loop()

    if packet_queue is None:
        packet_queue = asyncio.Queue()

    print(f"[WS] Starting relay server on ws://{WS_HOST}:{WS_PORT}")

    server = await websockets.serve(
        ws_handler,
        WS_HOST,
        WS_PORT
    )

    print(
        f"[WS] Server running. Point GCS WebSocket mode to: "
        f"ws://{WS_HOST}:{WS_PORT}"
    )

    await asyncio.gather(
        ws_broadcaster(),
        server.wait_closed()
    )

# ─── MAIN ─────────────────────────────────────────────────────────────────────
def main():
    parser = argparse.ArgumentParser(
        description="CanSat GCS — PySerial Test & WebSocket Relay"
    )
    parser.add_argument('--port',     type=str, default=None,
                        help='Serial port (e.g., COM3 or /dev/ttyUSB0)')
    parser.add_argument('--baud',     type=int, default=9600,
                        help='Baud rate (default: 9600)')
    parser.add_argument('--list',     action='store_true',
                        help='List available serial ports and exit')
    parser.add_argument('--ws-relay', action='store_true',
                        help='Enable WebSocket relay server (requires websockets)')
    args = parser.parse_args()

    if args.list:
        list_ports()
        sys.exit(0)

    if args.port is None:
        print("[ERROR] No port specified. Use --port <portname> or --list to see available ports.")
        parser.print_help()
        sys.exit(1)

    if args.ws_relay and not WEBSOCKETS_AVAILABLE:
        print("[WARN] 'websockets' package not installed. Run: pip install websockets")
        print("[WARN] Continuing in serial-only mode.")
        args.ws_relay = False

    print("=" * 70)
    print("  CanSat GCS — Serial Test Harness")
    print(f"  Port: {args.port} | Baud: {args.baud} | WS Relay: {args.ws_relay}")
    print("=" * 70)

    if args.ws_relay:
        # Run WebSocket server on event loop; serial reading on a thread
        serial_thread = threading.Thread(
            target=read_serial,
            args=(args.port, args.baud, True),
            daemon=True
        )

        serial_thread.start()

        asyncio.run(run_ws_server())
    else:
        # Serial only
        read_serial(args.port, args.baud, False)

if __name__ == "__main__":
    main()
