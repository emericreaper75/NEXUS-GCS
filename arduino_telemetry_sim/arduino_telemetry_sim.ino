#if defined(__has_include)
  #if __has_include(<Arduino.h>)
    #include <Arduino.h>
  #else
    #include <cmath>
    #include <cstdint>
    #include <cstdio>
    #include <cstdlib>
    #include <random>
    #include <chrono>
    #include <iostream>
    #include <iomanip>
    #include <sstream>

    typedef std::int16_t  int16_t;
    typedef std::uint8_t  uint8_t;
    typedef std::uint32_t uint32_t;

    static std::mt19937_64 _arduino_prng((unsigned long)std::chrono::high_resolution_clock::now().time_since_epoch().count());
    static std::chrono::steady_clock::time_point _arduino_start = std::chrono::steady_clock::now();

    inline void randomSeed(unsigned long seed) { _arduino_prng.seed(seed); }
    inline long random(long max) { std::uniform_int_distribution<long> dist(0, max - 1); return dist(_arduino_prng); }
    inline long random(long min, long max) { std::uniform_int_distribution<long> dist(min, max - 1); return dist(_arduino_prng); }
    inline int analogRead(int) { return 0; }
    inline unsigned long millis() { return (unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - _arduino_start).count(); }
    template<typename T> inline T constrain(T x, T a, T b) { return x < a ? a : (x > b ? b : x); }

    struct SerialClass {
      void begin(unsigned long) {}
      void print(const char* s) { std::cout << s; }
      void print(char c) { std::cout << c; }
      void print(int16_t v) { std::cout << v; }
      void print(uint32_t v) { std::cout << v; }
      void print(uint8_t v) { std::cout << static_cast<unsigned int>(v); }
      void print(float value, int digits = 2) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(digits) << value;
        std::cout << oss.str();
      }
      template<typename T>
      void print(T value) { std::cout << value; }
      template<typename T>
      void println(T value) { std::cout << value << std::endl; }
      void println() { std::cout << std::endl; }
    } Serial;

    const int A0 = 0;
    inline float pow(float x, float y) { return std::pow(x, y); }
  #endif
#else
  #include <Arduino.h>
#endif
// Configuration
#define TEAM_ID              "NEXUS"

#define BAUD_RATE            9600

#define PACKET_INTERVAL_MS   3000UL

#define INITIAL_ALTITUDE     3200.0f

#define BASE_GPS_LAT         14.687800f

#define BASE_GPS_LON         77.606400f

#define INITIAL_BATTERY      4.20f

#define SEA_LEVEL_TEMP       24.0f

#define INITIAL_INT_TEMP     32.0f

#define INITIAL_SIGNAL       -62

// Mission state enumeration
enum MissionState {

STATE_NOMINAL_INIT = 0,

STATE_D1_FAULT,

STATE_NOMINAL_2,

STATE_D2_FAULT,

STATE_NOMINAL_3,

STATE_D3_FAULT,

STATE_NOMINAL_4,

STATE_D4_FAULT,

STATE_NOMINAL_5,

STATE_ALL_FAULTS,

STATE_LANDING,

STATE_COUNT

};

const int32_t STATE_DURATIONS[STATE_COUNT] = {

60, 30, 30, 30, 30, 30, 30, 30, 30, 45, -1

};

// Global telemetry state
MissionState currentState;

uint32_t     missionTimeSec;
uint32_t     packetCount;
uint32_t     lastPacketMillis;

float        altitude, pressure, externalTemp, descentRate;
float        batteryVoltage, internalTemp;

int16_t      signalStrength;

float        trueGpsLat, trueGpsLon, gpsLat, gpsLon, gpsAltitude;

float        roll, pitch, yaw;

uint8_t      separationStatus, chuteStatus;

// Helper functions
float randomFloat(float minVal, float maxVal) {

    return minVal + ((float)random(0, 10001) / 10000.0f) * (maxVal - minVal);

}

float smoothApproach(float current, float target, float rate) {

    return current + (target - current) * rate;

}

float altitudeToPressure(float altMeters) {

    float ratio = 1.0f - (0.0065f * altMeters) / 288.15f;

    if (ratio < 0.0f) ratio = 0.0f;

    return 1013.25f * pow(ratio, 5.2559f);

}

void formatMissionTime(uint32_t totalSec, char* buf) {

    uint32_t h = totalSec / 3600UL;
    uint32_t m = (totalSec % 3600UL) / 60UL;
    uint32_t s = totalSec % 60UL;

    sprintf(buf, "%02lu:%02lu:%02lu", h, m, s);

}

MissionState determineState(uint32_t elapsedSec) {

uint32_t accumulated = 0;

for (uint8_t i = 0; i < (uint8_t)(STATE_COUNT - 1); i++) {

accumulated += (uint32_t)STATE_DURATIONS[i];

if (elapsedSec < accumulated) return (MissionState)i;

}

return STATE_LANDING;

}

// Telemetry update
void updateTelemetry() {

    currentState = determineState(missionTimeSec);
const bool isLanding = (currentState == STATE_LANDING);
const bool faultD1   = (currentState == STATE_D1_FAULT  || currentState == STATE_ALL_FAULTS);
const bool faultD2   = (currentState == STATE_D2_FAULT  || currentState == STATE_ALL_FAULTS);
const bool faultD3   = (currentState == STATE_D3_FAULT  || currentState == STATE_ALL_FAULTS);
const bool faultD4   = (currentState == STATE_D4_FAULT  || currentState == STATE_ALL_FAULTS);

if (isLanding) {
    descentRate = smoothApproach(descentRate, 0.0f, 0.12f) + randomFloat(-0.04f, 0.04f);
    if (descentRate < 0.0f) descentRate = 0.0f;
} else if (faultD1) {
    descentRate = randomFloat(15.0f, 17.0f);
} else {
    descentRate = constrain(smoothApproach(descentRate, 9.0f, 0.10f) + randomFloat(-0.30f, 0.30f), 8.0f, 10.0f);
}

if (isLanding) {
    altitude = smoothApproach(altitude, 0.0f, 0.04f);
    if (altitude < 0.3f) altitude = 0.0f;
} else {
    altitude -= descentRate * (PACKET_INTERVAL_MS / 1000.0f);
    if (altitude < 0.0f) altitude = 0.0f;
}

pressure     = altitudeToPressure(altitude) + randomFloat(-0.12f, 0.12f);
externalTemp = smoothApproach(externalTemp, SEA_LEVEL_TEMP - (altitude / 1000.0f) * 6.5f, 0.08f) + randomFloat(-0.12f, 0.12f);

batteryVoltage -= 0.0030f;
batteryVoltage += randomFloat(-0.004f, 0.004f);
if (batteryVoltage < 3.4f) batteryVoltage = 3.4f;

if (isLanding) {
    trueGpsLat += randomFloat(-0.0000012f, 0.0000012f);
    trueGpsLon += randomFloat(-0.0000012f, 0.0000012f);
} else {
    trueGpsLat += randomFloat(0.00004f, 0.00008f);
    trueGpsLon += randomFloat(0.00002f, 0.00006f);
}

if (faultD2) {
    gpsLat = 0.000000f;  gpsLon = 0.000000f;  gpsAltitude = 0.0f;
} else {
    gpsLat      = trueGpsLat;
    gpsLon      = trueGpsLon;
    gpsAltitude = altitude + randomFloat(-2.0f, 2.0f);
    if (gpsAltitude < 0.0f) gpsAltitude = 0.0f;
}

float orientScale = isLanding ? 0.08f : 1.0f;
roll  += randomFloat(-2.5f, 2.5f) * orientScale;
pitch += randomFloat(-2.0f, 2.0f) * orientScale;
yaw   += randomFloat(-4.0f, 4.0f) * orientScale;
roll   = constrain(roll,  -45.0f,  45.0f);
pitch  = constrain(pitch, -35.0f,  35.0f);
if (yaw >  180.0f) yaw -= 360.0f;
if (yaw < -180.0f) yaw += 360.0f;

separationStatus = faultD3 ? 0 : 1;
chuteStatus      = faultD4 ? 1 : 0;

float targetIntTemp = INITIAL_INT_TEMP + ((float)missionTimeSec / 60.0f) * 0.9f;
if (targetIntTemp > 50.0f) targetIntTemp = 50.0f;
internalTemp = smoothApproach(internalTemp, targetIntTemp, 0.06f) + randomFloat(-0.18f, 0.18f);

int16_t targetSignal = (int16_t)(-55.0f - (altitude / INITIAL_ALTITUDE) * 22.0f);
signalStrength = (int16_t)(smoothApproach((float)signalStrength, (float)targetSignal, 0.10f) + randomFloat(-3.0f, 3.0f));
if (signalStrength > -50) signalStrength = -50;
if (signalStrength < -95) signalStrength = -95;

}

// Packet transmission
void transmitPacket() {

    Serial.print('$');
    Serial.print(TEAM_ID);           Serial.print(',');
    Serial.print(missionTimeSec);    Serial.print(',');
    Serial.print(packetCount);       Serial.print(',');
    Serial.print(altitude, 2);       Serial.print(',');
    Serial.print(pressure, 2);       Serial.print(',');
    Serial.print(externalTemp, 2);   Serial.print(',');
    Serial.print(descentRate, 2);    Serial.print(',');
    Serial.print(batteryVoltage, 2); Serial.print(',');
    Serial.print(gpsLat, 6);         Serial.print(',');
    Serial.print(gpsLon, 6);         Serial.print(',');
    Serial.print(gpsAltitude, 2);    Serial.print(',');
    Serial.print(roll, 2);           Serial.print(',');
    Serial.print(pitch, 2);          Serial.print(',');
    Serial.print(yaw, 2);            Serial.print(',');
    Serial.print(separationStatus);  Serial.print(',');
    Serial.print(chuteStatus);       Serial.print(',');
    Serial.print(internalTemp, 2);   Serial.print(',');
    Serial.println(signalStrength);
}

// Arduino setup
void setup() {

    Serial.begin(BAUD_RATE);

    randomSeed(analogRead(A0));
    missionTimeSec   = 0;
    packetCount      = 0;
    lastPacketMillis = millis();

    altitude         = INITIAL_ALTITUDE;
    pressure         = altitudeToPressure(INITIAL_ALTITUDE);
    externalTemp     = SEA_LEVEL_TEMP - (INITIAL_ALTITUDE / 1000.0f) * 6.5f;
    descentRate      = 2.5f;
    batteryVoltage   = INITIAL_BATTERY;
    trueGpsLat       = BASE_GPS_LAT;
    trueGpsLon       = BASE_GPS_LON;
    gpsLat           = BASE_GPS_LAT;
    gpsLon           = BASE_GPS_LON;
    gpsAltitude      = INITIAL_ALTITUDE;
    roll             = 0.0f;
    pitch            = 0.0f;
    yaw              = 0.0f;
    separationStatus = 1;
    chuteStatus      = 0;
    internalTemp     = INITIAL_INT_TEMP;
    signalStrength   = INITIAL_SIGNAL;
    currentState     = STATE_NOMINAL_INIT;
}

// Arduino main loop
void loop() {

    uint32_t nowMillis = millis();

    if ((nowMillis - lastPacketMillis) >= PACKET_INTERVAL_MS) {

        lastPacketMillis  = nowMillis;
        missionTimeSec   += 3;
        packetCount++;

        updateTelemetry();
        transmitPacket();
    }
}
