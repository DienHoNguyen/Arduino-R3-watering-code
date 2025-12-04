// Valve scheduler with RTC (DS3231/DS1307 compatible)
// Wiring summary (matches your diagram):
//  - RTC (ZS-042) : SDA -> A4, SCL -> A5 (or SDA/SCL pins), VCC -> 5V, GND -> GND
//  - Relay module  : VCC -> 5V, GND -> GND, IN -> digital pin (relayPin)
//  - Power         : Arduino VIN -> battery/charge controller LOAD+, GND -> LOAD-
//
// Requires: Adafruit RTClib (install via Library Manager)

#include <Wire.h>
#include <RTClib.h>

RTC_DS3231 rtc;         // use DS3231 class; DS1307 also works with RTClib

// -------------------- USER CONFIG --------------------
const uint8_t relayPin = 7;      // Arduino digital pin connected to RELAY IN
const bool RELAY_ACTIVE_LOW = true; // true if relay module is active LOW (common)
                                      // set to false if your relay turns ON with HIGH

// Set daily open/close times (24-hour)
const uint8_t openHour   = 6;    // hour valve should open (0-23)
const uint8_t openMinute = 0;    // minute
const uint8_t closeHour  = 6;    // hour valve should close
const uint8_t closeMinute= 30;   // minute

// Serial print interval (ms)
const unsigned long STATUS_INTERVAL = 10000UL;
// -----------------------------------------------------

unsigned long lastStatus = 0;
bool valveState = false; // true -> valve powered (relay ON), false -> valve OFF

// Helper to drive relay respecting active level
void setRelayHardware(bool on) {
  if (RELAY_ACTIVE_LOW) {
    digitalWrite(relayPin, on ? LOW : HIGH);
  } else {
    digitalWrite(relayPin, on ? HIGH : LOW);
  }
}

// Convenience to turn valve on/off (updates state & hardware)
void setValve(bool on) {
  if (valveState == on) return;
  valveState = on;
  setRelayHardware(on);
  Serial.print("Valve turned ");
  Serial.println(on ? "ON" : "OFF");
}

bool timeEquals(DateTime t, uint8_t hh, uint8_t mm) {
  return (t.hour() == hh && t.minute() == mm);
}

// Return true if current time is in [openTime, closeTime).
// Handles wrap-around (e.g., open 23:00, close 01:00).
bool isWithinOpenPeriod(DateTime now,
                        uint8_t oh, uint8_t om,
                        uint8_t ch, uint8_t cm) {
  int nowMin = now.hour() * 60 + now.minute();
  int openMin = oh * 60 + om;
  int closeMin = ch * 60 + cm;

  if (openMin <= closeMin) {
    return (nowMin >= openMin && nowMin < closeMin);
  } else {
    // wraps past midnight
    return (nowMin >= openMin || nowMin < closeMin);
  }
}

void printTime(const DateTime &t) {
  char buf[32];
  sprintf(buf, "%04u-%02u-%02u %02u:%02u:%02u",
          t.year(), t.month(), t.day(),
          t.hour(), t.minute(), t.second());
  Serial.println(buf);
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000) ; // allow serial to start (USB)
  Serial.println(F("Valve scheduler starting..."));

  pinMode(relayPin, OUTPUT);
  // set relay to OFF initially
  setRelayHardware(false);

  if (! rtc.begin()) {
    Serial.println("Couldn't find RTC. Check wiring!");
    // continue, but times will be wrong
  } else {
    // If your RTC lost power and the time is wrong, uncomment the next line
    // rtc.adjust(DateTime(F(__DATE__), F(__TIME__))); // set to compile time

    if (rtc.lostPower()) {
      Serial.println("RTC lost power, set time manually or uncomment compile-time set in code.");
    }
    DateTime now = rtc.now();
    Serial.print("RTC time: ");
    printTime(now);
  }

  lastStatus = millis();
}

void loop() {
  DateTime now;
  if (rtc.begin()) {
    now = rtc.now();
  } else {
    // fallback: use millis() / approximate time (not recommended)
    // Generate a dummy time so code doesn't crash
    now = DateTime(2024, 1, 1, 0, 0, 0);
  }

  // Automatic scheduled control:
  bool shouldBeOn = isWithinOpenPeriod(now, openHour, openMinute, closeHour, closeMinute);
  setValve(shouldBeOn);

  // Periodic status
  unsigned long t = millis();
  if (t - lastStatus >= STATUS_INTERVAL) {
    lastStatus = t;
    Serial.print("Now: ");
    printTime(now);
    Serial.print("Schedule: open ");
    Serial.print(openHour); Serial.print(":"); Serial.print(openMinute);
    Serial.print("  close ");
    Serial.print(closeHour); Serial.print(":"); Serial.println(closeMinute);
    Serial.print("Valve state: ");
    Serial.println(valveState ? "ON" : "OFF");
  }

  // Serial command handling (non-blocking)
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    cmd.toUpperCase();

    if (cmd == "ON") {
      setValve(true);
    } else if (cmd == "OFF") {
      setValve(false);
    } else if (cmd == "STATUS") {
      Serial.print("Valve: "); Serial.println(valveState ? "ON" : "OFF");
      Serial.print("Time: ");
      printTime(now);
    } else if (cmd.startsWith("SET ")) {
      // SET yyyy mm dd hh mm ss
      int y, mo, d, hh, mmu, ss;
      int n = sscanf(cmd.c_str()+4, "%d %d %d %d %d %d", &y, &mo, &d, &hh, &mmu, &ss);
      if (n == 6) {
        if (rtc.begin()) {
          rtc.adjust(DateTime(y, mo, d, hh, mmu, ss));
          Serial.println("RTC updated.");
          printTime(rtc.now());
        } else {
          Serial.println("RTC not found; cannot set time.");
        }
      } else {
        Serial.println("Invalid SET format. Use: SET yyyy mm dd hh mm ss");
      }
    } else {
      Serial.println("Commands: ON, OFF, STATUS, SET yyyy mm dd hh mm ss");
    }
  }

  delay(250); // short sleep to reduce CPU usage
}
