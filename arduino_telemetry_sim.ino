// =============================================================================
// CanSat GCS — Arduino Telemetry Simulator
// File: arduino_telemetry_sim.ino
// Target: WeGyanik Kit (Arduino-compatible, e.g. Arduino Uno/Nano/Mega)
// Baud Rate: 9600
// Description:
//   Generates realistic dummy telemetry packets in CSV format every 1 second.
//   Cycles through 6 mission condition phases to exercise all GCS error codes.
//
// Packet Format (18 fields, comma-separated, newline-terminated):
//   $TEAM_ID,MISSION_TIME,PACKET_COUNT,ALTITUDE,PRESSURE,TEMP,
//   DESCENT_RATE,BATTERY,GPS_LAT,GPS_LON,GPS_ALT,ROLL,PITCH,YAW,
//   SEP_STATUS,CHUTE_STATUS,INT_TEMP,SIGNAL\n
//
// Error Code Phases Simulated:
//   Phase 0: Normal descent           → 0000
//   Phase 1: Descent rate fault       → 1000
//   Phase 2: GPS loss                 → 0100
//   Phase 3: Separation failure       → 0010
//   Phase 4: Parachute activation     → 0001
//   Phase 5: All faults               → 1111
// =============================================================================

// ─── CONFIGURATION ───────────────────────────────────────────────────────────
const char* TEAM_ID       = "CSAT01";   // Team identifier string
const int   BAUD_RATE     = 9600;       // Serial baud rate
const int   PHASE_DURATION = 15;        // Seconds per simulation phase
const int   NUM_PHASES    = 6;          // Total number of simulation phases

// ─── STATE VARIABLES ─────────────────────────────────────────────────────────
unsigned long missionTimeMs   = 0;      // Mission elapsed time (ms)
unsigned long lastPacketMs    = 0;      // Time of last packet transmission
unsigned long phaseStartMs    = 0;      // Time current phase started
int           packetCount     = 0;      // Running packet counter
int           currentPhase    = 0;      // Current simulation phase (0–5)

// Simulated sensor values
float altitude    = 800.0;  // Starting altitude (m)
float pressure    = 920.0;  // Starting pressure (hPa)
float temperature = 18.0;   // Starting temperature (°C)
float descentRate = 9.0;    // Descent rate (m/s) — nominal = 8-10
float battery     = 4.2;    // Battery voltage (V)
float gpsLat      = 12.9716;  // GPS Latitude (Bangalore, India — example)
float gpsLon      = 77.5946;  // GPS Longitude
float gpsAlt      = 850.0;    // GPS Altitude (m)
float roll        = 0.0;      // Roll angle (degrees)
float pitch       = 0.0;      // Pitch angle (degrees)
float yaw         = 0.0;      // Yaw angle (degrees)
int   sepStatus   = 1;        // Separation status: 1=separated, 0=not
int   chuteStatus = 0;        // Chute status: 1=active, 0=inactive
float intTemp     = 32.0;     // Internal temperature (°C)
int   signal      = -65;      // Signal strength (dBm)

// ─── SETUP ───────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(BAUD_RATE);
  delay(1000);  // Allow serial to stabilize
  phaseStartMs = millis();
  lastPacketMs = millis();
  Serial.println("# CanSat Telemetry Simulator Started");
  Serial.println("# Packet format: $TEAM_ID,MISSION_TIME,PACKET_COUNT,...");
}

// ─── MAIN LOOP ───────────────────────────────────────────────────────────────
void loop() {
  unsigned long now = millis();

  // ── Phase management: advance phase every PHASE_DURATION seconds ──────────
  if ((now - phaseStartMs) >= (unsigned long)(PHASE_DURATION * 1000)) {
    currentPhase = (currentPhase + 1) % NUM_PHASES;
    phaseStartMs = now;
    Serial.print("# Phase changed to: ");
    Serial.println(currentPhase);
  }

  // ── Transmit one packet per second ────────────────────────────────────────
  if ((now - lastPacketMs) >= 1000) {
    lastPacketMs = now;
    missionTimeMs = now;
    packetCount++;

    // Update simulated sensor values based on current phase
    updateSensorValues(currentPhase);

    // Transmit the telemetry packet
    transmitPacket();
  }
}

// ─── UPDATE SENSOR VALUES BASED ON MISSION PHASE ─────────────────────────────
void updateSensorValues(int phase) {
  // Gradually decrease altitude (simulating descent)
  if (altitude > 0.0) {
    altitude -= descentRate * 1.0;  // altitude drop per second
    if (altitude < 0.0) altitude = 0.0;
  }

  // Pressure increases as altitude decreases (approximate)
  pressure = 1013.25 * pow(1.0 - (altitude / 44330.0), 5.255);

  // Temperature decreases with altitude (lapse rate ~6.5°C/km)
  temperature = 15.0 - (altitude / 1000.0) * 6.5 + randomFloat(-0.5, 0.5);

  // Battery slowly drains
  battery -= 0.001;
  if (battery < 3.0) battery = 3.0;

  // GPS drift (realistic small positional change)
  gpsLat += randomFloat(-0.0001, 0.0001);
  gpsLon += randomFloat(-0.0001, 0.0001);
  gpsAlt = altitude + randomFloat(-2.0, 2.0);

  // Orientation variations
  roll  = 5.0 * sin(millis() / 3000.0) + randomFloat(-1.0, 1.0);
  pitch = 3.0 * cos(millis() / 4000.0) + randomFloat(-0.5, 0.5);
  yaw   = fmod(yaw + 0.5 + randomFloat(-0.1, 0.1), 360.0);

  // Internal temperature (heat from electronics)
  intTemp = 28.0 + (4.2 - battery) * 5.0 + randomFloat(-0.3, 0.3);

  // Signal strength variation
  signal = -65 + (int)randomFloat(-10.0, 5.0);

  // ── Phase-specific overrides to trigger GCS error codes ──────────────────
  switch (phase) {
    case 0:  // PHASE 0 — Normal descent: ERROR CODE 0000
      descentRate = 9.0 + randomFloat(-0.3, 0.3);  // 8–10 m/s range
      sepStatus   = 1;   // separated
      chuteStatus = 0;   // chute inactive
      // GPS valid (no override)
      break;

    case 1:  // PHASE 1 — Descent rate fault: ERROR CODE 1000
      descentRate = 15.0 + randomFloat(-1.0, 1.0);  // OUTSIDE 8–10 range
      sepStatus   = 1;
      chuteStatus = 0;
      break;

    case 2:  // PHASE 2 — GPS loss: ERROR CODE 0100
      descentRate = 9.0 + randomFloat(-0.3, 0.3);
      gpsLat      = 0.0;  // Invalid GPS coordinates (0,0 = no fix)
      gpsLon      = 0.0;
      gpsAlt      = 0.0;
      sepStatus   = 1;
      chuteStatus = 0;
      break;

    case 3:  // PHASE 3 — Separation failure: ERROR CODE 0010
      descentRate = 9.0 + randomFloat(-0.3, 0.3);
      sepStatus   = 0;   // NOT separated
      chuteStatus = 0;
      break;

    case 4:  // PHASE 4 — Parachute activation: ERROR CODE 0001
      descentRate = 9.0 + randomFloat(-0.3, 0.3);
      sepStatus   = 1;
      chuteStatus = 1;   // CHUTE ACTIVE
      break;

    case 5:  // PHASE 5 — All faults: ERROR CODE 1111
      descentRate = 20.0 + randomFloat(-1.0, 1.0);  // Fault
      gpsLat      = 0.0;  // GPS unavailable
      gpsLon      = 0.0;
      gpsAlt      = 0.0;
      sepStatus   = 0;   // Separation failure
      chuteStatus = 1;   // Chute active
      break;
  }
}

// ─── TRANSMIT A SINGLE TELEMETRY PACKET ──────────────────────────────────────
void transmitPacket() {
  // Format: $TEAM_ID,MISSION_TIME,PACKET_COUNT,ALTITUDE,PRESSURE,TEMP,
  //         DESCENT_RATE,BATTERY,GPS_LAT,GPS_LON,GPS_ALT,ROLL,PITCH,YAW,
  //         SEP_STATUS,CHUTE_STATUS,INT_TEMP,SIGNAL
  Serial.print("$");
  Serial.print(TEAM_ID);
  Serial.print(",");
  Serial.print(missionTimeMs / 1000.0, 2);  // Mission time in seconds
  Serial.print(",");
  Serial.print(packetCount);
  Serial.print(",");
  Serial.print(altitude, 2);
  Serial.print(",");
  Serial.print(pressure, 2);
  Serial.print(",");
  Serial.print(temperature, 2);
  Serial.print(",");
  Serial.print(descentRate, 2);
  Serial.print(",");
  Serial.print(battery, 3);
  Serial.print(",");
  Serial.print(gpsLat, 6);
  Serial.print(",");
  Serial.print(gpsLon, 6);
  Serial.print(",");
  Serial.print(gpsAlt, 2);
  Serial.print(",");
  Serial.print(roll, 2);
  Serial.print(",");
  Serial.print(pitch, 2);
  Serial.print(",");
  Serial.print(yaw, 2);
  Serial.print(",");
  Serial.print(sepStatus);
  Serial.print(",");
  Serial.print(chuteStatus);
  Serial.print(",");
  Serial.print(intTemp, 2);
  Serial.print(",");
  Serial.println(signal);  // println adds \n terminator
}

// ─── UTILITY: Random float in range [minVal, maxVal] ─────────────────────────
float randomFloat(float minVal, float maxVal) {
  return minVal + (float)random(0, 10000) / 10000.0 * (maxVal - minVal);
}
