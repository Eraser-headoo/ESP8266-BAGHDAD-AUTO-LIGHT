/*
 ============================================================
  AUTO LIGHT CONTROLLER — Baghdad, Iraq
  with MANUAL OVERRIDE (latching push button)

  Board  : ESP8266 (NodeMCU / Wemos D1 Mini / etc.)
  Relay  : D1 (GPIO5)
  Switch : D2 (GPIO4)  ← latching 6-pin push button

  MODES:
    Switch LATCHED (ON)  → light stays ON always (manual override)
    Switch OPEN   (OFF)  → automatic day/night mode via solar calc

  Logic  : Light ON at sunset, Light OFF at sunrise (auto mode)
 ============================================================

  REQUIRED LIBRARIES  (install via Arduino Library Manager)
  ──────────────────────────────────────────────────────────
  • Sunset  — by "buelowp"  (search "Sunset" in Library Manager)

  WIRING
  ──────
  Relay:
    ESP8266 D1 (GPIO5)  →  Relay IN
    ESP8266 GND         →  Relay GND
    ESP8266 3.3V / 5V   →  Relay VCC

  Latching Switch (use any one pair of the 3 pin-pairs):
    ESP8266 D2 (GPIO4)  →  Switch pin 2 (or 1 or 3)
    ESP8266 GND         →  Switch pin 5 (or 4 or 6)
    No resistor needed — uses internal pull-up.

  ⚠ RELAY NOTE:
  Most cheap relay modules are ACTIVE-LOW:
    LOW  = relay ON  = light ON
    HIGH = relay OFF = light OFF
  If your relay behaves opposite, swap RELAY_ON / RELAY_OFF below.
 ============================================================
*/

#include <ESP8266WiFi.h>
#include <time.h>
#include <sunset.h>

// ──────────────────────────────────────────────────────────
//  USER SETTINGS
// ──────────────────────────────────────────────────────────
const char* WIFI_SSID     = "YourWiFiName";       // ← change
const char* WIFI_PASSWORD = "YourWiFiPassword";   // ← change

// Baghdad coordinates
const double LATITUDE   =  33.3152;
const double LONGITUDE  =  44.3661;
const int    TIMEZONE   =  3;         // UTC+3

// Pin definitions
#define RELAY_PIN   D1   // GPIO5 — relay control
#define SWITCH_PIN  D2   // GPIO4 — manual override switch

// Relay logic (active-LOW relay module)
#define RELAY_ON    LOW
#define RELAY_OFF   HIGH

// Check interval
#define CHECK_INTERVAL_MS  60000UL   // every 60 seconds
// ──────────────────────────────────────────────────────────

SunSet sun;
unsigned long lastCheck = 0;

// ── helpers ─────────────────────────────────────────────

void connectWiFi() {
  Serial.print("Connecting to Wi-Fi: ");
  Serial.println(WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi connected. IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n⚠ Wi-Fi failed. Will retry later.");
  }
}

void syncTime() {
  configTime(TIMEZONE * 3600, 0,
             "pool.ntp.org",
             "time.nist.gov",
             "time.google.com");

  Serial.print("Syncing NTP time");
  time_t now = 0;
  int attempts = 0;
  while (now < 1000000000UL && attempts < 30) {
    delay(1000);
    Serial.print(".");
    time(&now);
    attempts++;
  }
  if (now >= 1000000000UL) {
    struct tm* t = localtime(&now);
    Serial.printf("\nTime: %04d-%02d-%02d %02d:%02d:%02d (Baghdad)\n",
                  t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                  t->tm_hour, t->tm_min, t->tm_sec);
  } else {
    Serial.println("\n⚠ NTP sync failed!");
  }
}

bool isDaytime() {
  time_t now;
  time(&now);
  struct tm* t = localtime(&now);

  sun.setPosition(LATITUDE, LONGITUDE, TIMEZONE);
  sun.setCurrentDate(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);

  double sunriseMins = sun.calcSunrise();
  double sunsetMins  = sun.calcSunset();
  double nowMins     = t->tm_hour * 60.0 + t->tm_min + t->tm_sec / 60.0;

  int srH = (int)sunriseMins / 60,  srM = (int)sunriseMins % 60;
  int ssH = (int)sunsetMins  / 60,  ssM = (int)sunsetMins  % 60;
  Serial.printf("Sunrise: %02d:%02d | Sunset: %02d:%02d | Now: %02d:%02d\n",
                srH, srM, ssH, ssM, t->tm_hour, t->tm_min);

  return (nowMins >= sunriseMins && nowMins < sunsetMins);
}

// Read the latching switch — LOW means latched/ON (pull-up used)
bool isOverrideOn() {
  return (digitalRead(SWITCH_PIN) == LOW);
}

void updateLight() {
  if (isOverrideOn()) {
    // ── MANUAL OVERRIDE MODE ──────────────────────────────
    digitalWrite(RELAY_PIN, RELAY_ON);
    Serial.println("🔵 Override ON → Light FORCED ON");
  } else {
    // ── AUTOMATIC MODE ────────────────────────────────────
    if (isDaytime()) {
      digitalWrite(RELAY_PIN, RELAY_OFF);
      Serial.println("☀ Auto: Daytime → Light OFF");
    } else {
      digitalWrite(RELAY_PIN, RELAY_ON);
      Serial.println("🌙 Auto: Nighttime → Light ON");
    }
  }
}

// ── setup ───────────────────────────────────────────────

void setup() {
  Serial.begin(115200);
  Serial.println("\n=== Baghdad Auto Light Controller ===");

  pinMode(RELAY_PIN,  OUTPUT);
  pinMode(SWITCH_PIN, INPUT_PULLUP);   // internal pull-up, no resistor needed

  digitalWrite(RELAY_PIN, RELAY_OFF);  // safe default: light off

  connectWiFi();
  syncTime();

  updateLight();
  lastCheck = millis();
}

// ── loop ────────────────────────────────────────────────

void loop() {
  // Check switch state every loop for instant response to manual override
  bool overrideActive = isOverrideOn();
  static bool lastOverrideState = false;

  // If override state just changed, update immediately
  if (overrideActive != lastOverrideState) {
    lastOverrideState = overrideActive;
    Serial.println(overrideActive
      ? ">> Switch LATCHED — manual override activated"
      : ">> Switch RELEASED — returning to auto mode");
    updateLight();
    lastCheck = millis();
  }

  // Periodic check (every 60 seconds) for auto mode
  if (!overrideActive && millis() - lastCheck >= CHECK_INTERVAL_MS) {
    lastCheck = millis();

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Wi-Fi lost. Reconnecting...");
      connectWiFi();
      syncTime();
    }

    updateLight();
  }
}
