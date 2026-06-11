// =============================================================================
// CanSat GCS — Advanced Realistic Telemetry Simulator
// File: arduino_telemetry_sim.ino
// Target: Arduino-compatible (Arduino Uno/Nano/Mega, ESP8266, etc.)
// Baud Rate: 9600
// Description:
//   Generates realistic mission-based telemetry with correlated physical values.
//   Simulates 5 mission phases with realistic physics, noise, and fault injection.
//   Maintains exact packet format compatibility with existing GCS.
//
// Packet Format (18 fields, comma-separated, newline-terminated):
//   $TEAM_ID,MISSION_TIME,PACKET_COUNT,ALTITUDE,PRESSURE,TEMP,
//   DESCENT_RATE,BATTERY,GPS_LAT,GPS_LON,GPS_ALT,ROLL,PITCH,YAW,
//   SEP_STATUS,CHUTE_STATUS,INT_TEMP,SIGNAL\n
//
// Mission Phases:
//   Phase 0: Pre-Launch   (30 sec)  → Stable ground conditions
//   Phase 1: Ascent       (60 sec)  → Rising altitude, decreasing pressure
//   Phase 2: Apogee       (10 sec)  → Altitude peak, minimal velocity
//   Phase 3: Descent      (120 sec) → Falling altitude, 8-10 m/s descent rate
//   Phase 4: Landing      (20 sec)  → Approaching ground, stabilization
//
// Features:
//   • State-based mission simulation with realistic transitions
//   • Physics-based calculations (barometric formula, lapse rate)
//   • Fault injection system (descent rate, GPS loss, separation, parachute)
//   • Sensor noise models for realistic data
//   • Smooth orientation changes (no abrupt jumps)
// =============================================================================

#if defined(__has_include)
#  if __has_include(<Arduino.h>)
#    include <Arduino.h>
#  else
#    include <cmath>
#    include <cstdio>
#    include <ctime>
#    include <cstdlib>

unsigned long millis() { return (unsigned long)(std::clock() * 1000 / CLOCKS_PER_SEC); }
void delay(unsigned long) {}
long random(long maxv) { return rand() % maxv; }
long random(long minv, long maxv) { return minv + rand() % (maxv - minv); }

struct SerialMock {
  void begin(int) {}
  void print(const char* s) { std::printf("%s", s); }
  void print(char c) { std::printf("%c", c); }
  void print(int v) { std::printf("%d", v); }
  void print(unsigned int v) { std::printf("%u", v); }
  void print(long v) { std::printf("%ld", v); }
  void print(unsigned long v) { std::printf("%lu", v); }
  void print(double v, int precision = 2) { char buf[64]; std::snprintf(buf, sizeof(buf), "%.*f", precision, v); std::printf("%s", buf); }
  void println(const char* s) { std::printf("%s\n", s); }
  void println(int v) { std::printf("%d\n", v); }
  void println(long v) { std::printf("%ld\n", v); }
  void println() { std::printf("\n"); }
} Serial;
#  endif
#else
#  include <Arduino.h>
#endif

#include <math.h>

// ─── MISSION PHASE ENUM ──────────────────────────────────────────────────────
enum MissionPhase {
  PRELAUNCH = 0,
  ASCENT    = 1,
  APOGEE    = 2,
  DESCENT   = 3,
  LANDING   = 4,
  NUM_PHASES = 5
};

// ─── CANSAT STATE STRUCTURE ──────────────────────────────────────────────────
struct CanSatState {
  float altitude;       // Altitude (meters)
  float pressure;       // Atmospheric pressure (hPa)
  float temperature;    // External temperature (°C)
  float descentRate;    // Vertical velocity / descent rate (m/s)
  float battery;        // Battery voltage (V)
  
  float gpsLat;         // GPS Latitude (decimal degrees)
  float gpsLon;         // GPS Longitude (decimal degrees)
  float gpsAlt;         // GPS Altitude (meters)
  
  float roll;           // Roll angle (degrees)
  float pitch;          // Pitch angle (degrees)
  float yaw;            // Yaw angle (degrees)
  
  int sepStatus;        // Separation status (1 = separated, 0 = not)
  int chuteStatus;      // Parachute status (1 = active, 0 = inactive)
  float intTemp;        // Internal temperature (°C)
  int signalStrength;   // Signal strength (dBm)
};

// ─── FAULT STATE STRUCTURE ──────────────────────────────────────────────────
struct FaultState {
  bool d1Active;        // D1 Fault: Descent rate outside safe range
  bool d2Active;        // D2 Fault: GPS loss
  bool d3Active;        // D3 Fault: Separation failure
  bool d4Active;        // D4 Fault: Emergency parachute active
  
  int d1Duration;       // Remaining packets for D1 fault
  int d2Duration;       // Remaining packets for D2 fault
  int d3Duration;       // Remaining packets for D3 fault
  int d4Duration;       // Remaining packets for D4 fault
};

// ─── CONFIGURATION ───────────────────────────────────────────────────────────
const char* TEAM_ID         = "CSAT01";   // Team identifier string
const int   BAUD_RATE       = 9600;       // Serial baud rate

// Mission phase durations (seconds)
const int   PRELAUNCH_DURATION  = 30;     // Ground preparation
const int   ASCENT_DURATION     = 60;     // Rocket propulsion phase
const int   APOGEE_DURATION     = 10;     // Peak altitude / coast phase
const int   DESCENT_DURATION    = 120;    // Parachute descent
const int   LANDING_DURATION    = 20;     // Touch-down and stabilization

// Fault injection parameters
const int   FAULT_INJECTION_INTERVAL = 50; // Packets between fault checks (50 packets ≈ 50 sec)
const int   FAULT_DURATION = 15;           // Fault active duration (packets, ≈ 15 seconds)
const int   FAULT_TRIGGER_CHANCE = 15;     // 1 in N chance of fault (every 50 packets → ~12% chance)

// Physical constants
const float GRAVITY = 9.81;
const float SEA_LEVEL_PRESSURE = 1013.25;  // hPa
const float LAPSE_RATE = 0.0065;            // °C per meter
const float TEMP_SEA_LEVEL = 15.0;          // °C
const float BATTERY_FULL = 4.2;             // Volts
const float BATTERY_MIN = 3.0;              // Volts
const float DISCHARGE_RATE = 0.00015;       // V per packet (~0.15V per 1000 sec)

// ─── GLOBAL STATE ────────────────────────────────────────────────────────────
unsigned long missionStartMs   = 0;      // Mission start time
unsigned long lastPacketMs     = 0;      // Time of last packet transmission
unsigned long phaseStartMs     = 0;      // Time current phase started
unsigned long packetCount      = 0;      // Running packet counter
MissionPhase  currentPhase     = PRELAUNCH; // Current mission phase

CanSatState state;                       // Current telemetry state
FaultState  faults;                      // Current fault conditions

// Reference baseline at sea level for initial position
const float LAUNCH_LAT = 12.9716;        // Bangalore, India (example)
const float LAUNCH_LON = 77.5946;
const float LAUNCH_ALT = 890.0;          // Ground elevation (m)

// ─── SETUP ───────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(BAUD_RATE);
  delay(1000);  // Allow serial to stabilize
  
  // Initialize mission state
  missionStartMs = millis();
  phaseStartMs = missionStartMs;
  lastPacketMs = missionStartMs;
  packetCount = 0;
  currentPhase = PRELAUNCH;
  
  // Initialize CanSat state at pre-launch ground position
  state.altitude = 0.0;
  state.pressure = calculatePressure(LAUNCH_ALT);
  state.temperature = TEMP_SEA_LEVEL;
  state.descentRate = 0.0;
  state.battery = BATTERY_FULL;
  state.gpsLat = LAUNCH_LAT;
  state.gpsLon = LAUNCH_LON;
  state.gpsAlt = LAUNCH_ALT;
  state.roll = 0.0;
  state.pitch = 0.0;
  state.yaw = 0.0;
  state.sepStatus = 1;        // Separated at launch
  state.chuteStatus = 0;      // Parachute inactive
  state.intTemp = 28.0;
  state.signalStrength = -65;
  
  // Initialize fault state
  faults.d1Active = false;
  faults.d2Active = false;
  faults.d3Active = false;
  faults.d4Active = false;
  faults.d1Duration = 0;
  faults.d2Duration = 0;
  faults.d3Duration = 0;
  faults.d4Duration = 0;
  
  Serial.println("# CanSat Mission Simulator Started");
  Serial.println("# Mission: Pre-Launch → Ascent → Apogee → Descent → Landing");
}

// ─── MAIN LOOP ───────────────────────────────────────────────────────────────
void loop() {
  unsigned long now = millis();
  unsigned long elapsedMs = now - missionStartMs;
  
  // ── Phase management: advance phase based on mission timeline ──────────────
  updateMissionPhase(elapsedMs);
  
  // ── Generate one packet per second ────────────────────────────────────────
  if ((now - lastPacketMs) >= 1000) {
    lastPacketMs = now;
    packetCount++;
    
    // Update all simulated sensor values
    updateMissionState(elapsedMs);
    
    // Update fault states and apply faults
    updateFaults();
    
    // Transmit the telemetry packet
    transmitPacket(elapsedMs);
  }
}

// ─── UPDATE MISSION PHASE BASED ON ELAPSED TIME ──────────────────────────────
void updateMissionPhase(unsigned long elapsedMs) {
  float elapsedSec = elapsedMs / 1000.0;
  
  MissionPhase newPhase = PRELAUNCH;
  
  if (elapsedSec < PRELAUNCH_DURATION) {
    newPhase = PRELAUNCH;
  } else if (elapsedSec < PRELAUNCH_DURATION + ASCENT_DURATION) {
    newPhase = ASCENT;
  } else if (elapsedSec < PRELAUNCH_DURATION + ASCENT_DURATION + APOGEE_DURATION) {
    newPhase = APOGEE;
  } else if (elapsedSec < PRELAUNCH_DURATION + ASCENT_DURATION + APOGEE_DURATION + DESCENT_DURATION) {
    newPhase = DESCENT;
  } else if (elapsedSec < PRELAUNCH_DURATION + ASCENT_DURATION + APOGEE_DURATION + DESCENT_DURATION + LANDING_DURATION) {
    newPhase = LANDING;
  } else {
    // Mission complete, loop back (or hold final state)
    newPhase = LANDING;
  }
  
  if (newPhase != currentPhase) {
    currentPhase = newPhase;
    phaseStartMs = millis();
    Serial.print("# === PHASE CHANGE: ");
    printPhaseName(newPhase);
    Serial.println(" ===");
  }
}

// ─── PRINT MISSION PHASE NAME ────────────────────────────────────────────────
void printPhaseName(MissionPhase phase) {
  switch(phase) {
    case PRELAUNCH: Serial.print("PRE-LAUNCH"); break;
    case ASCENT:    Serial.print("ASCENT"); break;
    case APOGEE:    Serial.print("APOGEE"); break;
    case DESCENT:   Serial.print("DESCENT"); break;
    case LANDING:   Serial.print("LANDING"); break;
    default:        Serial.print("UNKNOWN"); break;
  }
}

// ─── UPDATE MISSION STATE (PHYSICS SIMULATION) ────────────────────────────────
void updateMissionState(unsigned long elapsedMs) {
  float elapsedSec = elapsedMs / 1000.0;
  
  // Calculate phase-specific trajectories
  updateAltitude(elapsedSec);
  updatePressure();
  updateTemperature();
  updateDescentRate();
  updateBattery();
  updateGPS(elapsedSec);
  updateOrientation();
  updateInternalTemperature();
  updateSignalStrength();
}

// ─── CALCULATE PRESSURE FROM ALTITUDE (BAROMETRIC FORMULA) ────────────────────
float calculatePressure(float altitudeM) {
  // Barometric formula: P = P0 * (1 - L*h/T0)^(g*M/(R*L))
  // Simplified for troposphere: P = P0 * exp(-h/7640)
  return SEA_LEVEL_PRESSURE * exp(-altitudeM / 7640.0);
}

// ─── UPDATE ALTITUDE ──────────────────────────────────────────────────────────
void updateAltitude(float elapsedSec) {
  float phaseTimeSec = elapsedSec;
  
  // Calculate phase start times
  float ascentStart = PRELAUNCH_DURATION;
  float apogeeStart = PRELAUNCH_DURATION + ASCENT_DURATION;
  float descentStart = apogeeStart + APOGEE_DURATION;
  float landingStart = descentStart + DESCENT_DURATION;
  
  if (elapsedSec < PRELAUNCH_DURATION) {
    // Pre-launch: minimal altitude variations (~1m AGL)
    state.altitude = 1.0 + randomNoise(0.5);
    
  } else if (elapsedSec < apogeeStart) {
    // Ascent phase: linear altitude increase to ~1000m over 60 seconds
    float phasePct = (elapsedSec - ascentStart) / ASCENT_DURATION;
    float maxAltitude = 1000.0;
    state.altitude = phasePct * maxAltitude + randomNoise(0.5);
    
  } else if (elapsedSec < descentStart) {
    // Apogee: maintain near-peak altitude with small oscillations
    float phasePct = (elapsedSec - apogeeStart) / APOGEE_DURATION;
    state.altitude = 1000.0 + 5.0 * sin(phasePct * 3.14159) + randomNoise(0.3);
    
  } else if (elapsedSec < landingStart) {
    // Descent phase: linear altitude decrease from 1000m to ground
    float phasePct = (elapsedSec - descentStart) / DESCENT_DURATION;
    state.altitude = 1000.0 * (1.0 - phasePct) + randomNoise(0.5);
    state.altitude = max(0.0, state.altitude);
    
  } else {
    // Landing: altitude at ground level
    state.altitude = 0.0 + randomNoise(0.2);
  }
  
  state.altitude = max(0.0, state.altitude);
}

// ─── UPDATE PRESSURE FROM ALTITUDE ────────────────────────────────────────────
void updatePressure() {
  state.pressure = calculatePressure(state.altitude) + randomNoise(1.0);
}

// ─── UPDATE TEMPERATURE (LAPSE RATE MODEL) ───────────────────────────────────
void updateTemperature() {
  // Standard lapse rate: ~6.5°C per 1000m
  float altitudeKm = state.altitude / 1000.0;
  state.temperature = TEMP_SEA_LEVEL - (LAPSE_RATE * state.altitude) + randomNoise(0.2);
}

// ─── UPDATE DESCENT RATE ──────────────────────────────────────────────────────
void updateDescentRate() {
  float elapsedSec = (millis() - missionStartMs) / 1000.0;
  float ascentStart = PRELAUNCH_DURATION;
  float apogeeStart = PRELAUNCH_DURATION + ASCENT_DURATION;
  float descentStart = apogeeStart + APOGEE_DURATION;
  float landingStart = descentStart + DESCENT_DURATION;
  
  if (elapsedSec < PRELAUNCH_DURATION) {
    // Pre-launch: zero descent rate
    state.descentRate = 0.0;
    
  } else if (elapsedSec < apogeeStart) {
    // Ascent: positive (upward) velocity, ~16.7 m/s (1000m/60s)
    state.descentRate = -16.7 + randomNoise(0.5);
    
  } else if (elapsedSec < descentStart) {
    // Apogee: velocity near zero
    state.descentRate = 0.1 + randomNoise(0.2);
    
  } else if (elapsedSec < landingStart) {
    // Descent: positive descent rate, nominal 8-10 m/s
    state.descentRate = 9.0 + randomNoise(0.3);
    
  } else {
    // Landing: descent rate approaching zero
    state.descentRate = 0.5 + randomNoise(0.1);
  }
}

// ─── UPDATE BATTERY VOLTAGE ──────────────────────────────────────────────────
void updateBattery() {
  state.battery -= DISCHARGE_RATE;
  state.battery = max(BATTERY_MIN, state.battery);
}

// ─── UPDATE GPS COORDINATES (REALISTIC DRIFT) ─────────────────────────────────
void updateGPS(float elapsedSec) {
  // GPS drifts slowly due to wind, especially during descent
  float phaseTimeSec = (millis() - missionStartMs) / 1000.0;
  float ascentStart = PRELAUNCH_DURATION;
  float apogeeStart = PRELAUNCH_DURATION + ASCENT_DURATION;
  float descentStart = apogeeStart + APOGEE_DURATION;
  
  // Add cumulative drift (wind effect)
  float driftX = sin(elapsedSec * 0.02) * 0.002;  // Slow sinusoidal drift
  float driftY = cos(elapsedSec * 0.015) * 0.002;
  
  // During descent, add stronger wind drift
  if (phaseTimeSec >= descentStart && phaseTimeSec < descentStart + DESCENT_DURATION) {
    driftX *= 2.5;
    driftY *= 2.5;
  }
  
  state.gpsLat = LAUNCH_LAT + driftX + randomNoise(0.00005);
  state.gpsLon = LAUNCH_LON + driftY + randomNoise(0.00005);
  
  // GPS altitude tracks simulated altitude with small error
  state.gpsAlt = state.altitude + randomNoise(2.0);
}

// ─── UPDATE ORIENTATION (ROLL, PITCH, YAW) ───────────────────────────────────
void updateOrientation() {
  float elapsedSec = (millis() - missionStartMs) / 1000.0;
  
  // Smooth oscillations using sine/cosine for realistic tumbling
  state.roll = 15.0 * sin(elapsedSec * 0.5) + 5.0 * cos(elapsedSec * 0.3) + randomNoise(1.0);
  state.pitch = 10.0 * cos(elapsedSec * 0.4) + 3.0 * sin(elapsedSec * 0.7) + randomNoise(0.8);
  state.yaw = fmod(elapsedSec * 5.0 + 20.0 * sin(elapsedSec * 0.1), 360.0) + randomNoise(1.0);
  
  // Normalize angles to -180..180 or 0..360
  if (state.yaw < 0) state.yaw += 360;
}

// ─── UPDATE INTERNAL TEMPERATURE ──────────────────────────────────────────────
void updateInternalTemperature() {
  // Internal temp rises slightly with battery discharge and falls with altitude
  float batteryHeating = (BATTERY_FULL - state.battery) * 3.0;  // 3°C per volt discharged
  float altitudeEffect = max(0.0, -state.temperature);           // Cold slows temp rise
  
  state.intTemp = 25.0 + batteryHeating + altitudeEffect + randomNoise(0.3);
}

// ─── UPDATE SIGNAL STRENGTH ───────────────────────────────────────────────────
void updateSignalStrength() {
  // Signal degrades with altitude and distance from ground station
  float altitudeFactor = -0.01 * state.altitude;   // ~-10 dBm per 1000m
  float baseFading = -60.0 + altitudeFactor + randomNoise(3.0);
  state.signalStrength = (int)baseFading;
  state.signalStrength = max(-100, min(-30, state.signalStrength));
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
