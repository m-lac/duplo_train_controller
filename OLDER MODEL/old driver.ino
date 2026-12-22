// Duplo Train Remote — milestone 3 prototype, 10874 only.
//
// First motor test, built the evening the scanner confirmed the
// older train's credentials (2026-12-19): system type 0x20, plain
// connect (no bonding), motor on port 0 (ioType 0x0029).
// The 10427 joins once it has been unpacked (by its owner) and
// scanned; then both generations combine into the real remote.
//
// What it does: scans for a LEGO hub advertising system type 0x20,
// connects, and shows three enormous whack-proof buttons —
// REVERSE / STOP / FORWARD — plus a SLOW/FAST toggle in the top
// bar. One press registers, then 400 ms lockout; STOP cuts through
// the lockout. Repeated whacks on the same direction do nothing.
//
// Motor command is LEGO Wireless Protocol Port Output Command:
//   08 00 81 <port> 11 51 00 <power>
// WriteDirectModeData (0x51), mode 0 (power), signed -100..100,
// 0x7F = brake. Speeds are capped well below full: SLOW 40,
// FAST 75. Direction sign is a guess until the first run — if
// FORWARD drives the train backwards, flip POWER_SIGN below.
//
// Arduino IDE: ESP32 Dev Module, LovyanGFX + NimBLE-Arduino 2.x.
// Cable: micro-USB or USB-A-to-C (PWR connector is power only).

#include <Arduino.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include "board.h"

static const char* LEGO_SERVICE_UUID =
    "00001623-1212-efde-1623-785feabcd123";
static const char* LEGO_CHAR_UUID =
    "00001624-1212-efde-1623-785feabcd123";

static const uint8_t MOTOR_PORT = 0;      // from scanner run
static const int8_t POWER_SLOW = 40;
static const int8_t POWER_FAST = 75;
static const int8_t POWER_SIGN = 1;       // flip if forward is reverse
static const uint32_t SCAN_TIME_MS = 30000;

static board::Display display;
static Preferences prefs;

static const NimBLEAdvertisedDevice* advDevice = nullptr;
static bool doConnect = false;
static bool connected = false;
static NimBLEClient* client = nullptr;
static NimBLERemoteCharacteristic* legoChar = nullptr;

static int8_t currentPower = 0;  // what the train was last told
static bool fast = false;

// ---- screen -------------------------------------------------------

static void drawStatus(const char* text) {
  display.fillRect(0, 0, 320, 44, TFT_BLACK);
  display.setTextColor(TFT_WHITE, TFT_BLACK);
  display.setTextSize(2);
  display.setCursor(10, 8);
  display.print(text);
  display.setCursor(10, 26);
  display.setTextSize(1);
  display.printf("speed: %s   power: %d", fast ? "FAST" : "SLOW",
                 (int)currentPower);
  // speed toggle zone, top right
  display.fillRoundRect(238, 4, 76, 36, 8, fast ? TFT_ORANGE : TFT_DARKGREY);
  display.setTextColor(TFT_BLACK);
  display.setTextSize(2);
  display.setCursor(252, 14);
  display.print(fast ? "FAST" : "SLOW");
}

static void drawButtons() {
  // REVERSE | STOP | FORWARD, each ~106x196 below the status bar.
  const struct { int x; uint16_t colour; const char* label; } btns[3] = {
      {2, TFT_BLUE, "REV"}, {108, TFT_RED, "STOP"}, {214, TFT_GREEN, "FWD"}};
  for (int i = 0; i < 3; i++) {
    bool active = (i == 0 && currentPower < 0) ||
                  (i == 1 && currentPower == 0) ||
                  (i == 2 && currentPower > 0);
    display.fillRoundRect(btns[i].x, 48, 104, 188, 14,
                          active ? btns[i].colour : TFT_DARKGREY);
    display.setTextColor(TFT_WHITE);
    display.setTextSize(3);
    int w = strlen(btns[i].label) * 18;
    display.setCursor(btns[i].x + (104 - w) / 2, 128);
    display.print(btns[i].label);
  }
}

static void redraw(const char* status) {
  drawStatus(status);
  drawButtons();
}

// ---- train --------------------------------------------------------

static bool sendPower(int8_t power) {
  if (!connected || !legoChar) return false;
  // power is logical (+ = forward). POWER_SIGN is applied only
  // here, on the wire, so currentPower, the REV/FWD guards, the
  // button highlighting and the speed toggle all stay logical
  // whichever way the sign ends up. Brake (0x7F) is not signed.
  int8_t wire = (power == 0x7F) ? power : power * POWER_SIGN;
  uint8_t msg[8] = {0x08, 0x00, 0x81, MOTOR_PORT,
                    0x11, 0x51, 0x00, (uint8_t)wire};
  bool ok = legoChar->writeValue(msg, sizeof(msg), false);
  Serial.printf("power %d -> %s\n", (int)power, ok ? "sent" : "FAILED");
  if (ok) currentPower = (power == 0x7F) ? 0 : power;
  return ok;
}

static void notifyCB(NimBLERemoteCharacteristic* chr, uint8_t* data,
                     size_t length, bool isNotify) {
  (void)chr; (void)isNotify;
  Serial.print("[notify]");
  for (size_t i = 0; i < length; i++) Serial.printf(" %02X", data[i]);
  Serial.println();
}

class ClientCallbacks : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient* pClient) override {
    Serial.printf("connected to %s\n",
                  pClient->getPeerAddress().toString().c_str());
  }
  void onDisconnect(NimBLEClient* pClient, int reason) override {
    Serial.printf("disconnected, reason=%d\n", reason);
    bool wasConnected = connected;
    connected = false;
    legoChar = nullptr;
    currentPower = 0;
    if (wasConnected && !doConnect) {
      redraw("train gone - scanning");
      NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
    }
  }
} clientCallbacks;

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    if (connected || doConnect) return;
    if (!device->isAdvertisingService(NimBLEUUID(LEGO_SERVICE_UUID)))
      return;
    uint8_t sys = 0;
    if (device->haveManufacturerData()) {
      std::string mfg = device->getManufacturerData();
      if (mfg.size() >= 4 && (uint8_t)mfg[0] == 0x97 &&
          (uint8_t)mfg[1] == 0x03) {
        sys = (uint8_t)mfg[3];
      }
    }
    Serial.printf("LEGO hub %s system type 0x%02X\n",
                  device->getAddress().toString().c_str(), sys);
    if (sys != 0x20) {
      Serial.println("not the 10874, ignoring (prototype)");
      return;
    }
    NimBLEDevice::getScan()->stop();
    advDevice = device;
    doConnect = true;
  }
  void onScanEnd(const NimBLEScanResults& results, int reason) override {
    (void)results; (void)reason;
    if (!connected && !doConnect) {
      NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
    }
  }
} scanCallbacks;

static bool connectToTrain() {
  redraw("connecting...");
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCallbacks, false);
    client->setConnectTimeout(10000);
  }
  if (!client->connect(advDevice)) {
    Serial.println("connect failed");
    redraw("connect failed - scanning");
    return false;
  }
  NimBLERemoteService* svc = client->getService(LEGO_SERVICE_UUID);
  legoChar = svc ? svc->getCharacteristic(LEGO_CHAR_UUID) : nullptr;
  if (!legoChar) {
    Serial.println("LEGO characteristic not found");
    client->disconnect();
    redraw("no LEGO service - scanning");
    return false;
  }
  if (legoChar->canNotify()) legoChar->subscribe(true, notifyCB);
  connected = true;
  currentPower = 0;
  Serial.println("ready: whack FWD");
  redraw("10874 ready");
  return true;
}

// ---- touch --------------------------------------------------------

static void loadTouchCalibration() {
  uint16_t cal[8];
  prefs.begin("duplo", false);
  bool haveCal = prefs.getBytesLength("touchcal") == sizeof(cal) &&
                 prefs.getBytes("touchcal", cal, sizeof(cal)) ==
                     sizeof(cal);
  int32_t x = 0, y = 0;
  bool heldAtBoot = display.getTouch(&x, &y);
  if (haveCal && !heldAtBoot) {
    display.setTouchCalibrate(cal);
    Serial.println("touch calibration loaded from NVS");
  } else {
    display.fillScreen(TFT_BLACK);
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    display.setTextSize(2);
    display.setCursor(20, 100);
    display.print("Tap the arrows");
    display.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 30);
    display.setTouchCalibrate(cal);
    prefs.putBytes("touchcal", cal, sizeof(cal));
    Serial.println("touch calibration saved to NVS");
  }
  prefs.end();
}

static void handlePress(int32_t x, int32_t y) {
  Serial.printf("press %ld,%ld\n", (long)x, (long)y);
  if (y < 44) {  // status bar: speed toggle on the right
    if (x >= 238) {
      fast = !fast;
      Serial.printf("speed %s\n", fast ? "FAST" : "SLOW");
      // Re-apply at the new speed if already moving.
      if (currentPower != 0) {
        sendPower((currentPower > 0 ? 1 : -1) *
                  (fast ? POWER_FAST : POWER_SLOW));
      }
      redraw(connected ? "10874 ready" : "scanning for 10874");
    }
    return;
  }
  if (!connected) return;
  int8_t speed = fast ? POWER_FAST : POWER_SLOW;
  if (x < 106) {           // REVERSE
    if (currentPower >= 0) sendPower(-speed);
  } else if (x < 212) {    // STOP (brake)
    sendPower(0x7F);
  } else {                 // FORWARD
    if (currentPower <= 0) sendPower(speed);
  }
  redraw("10874 ready");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("Duplo remote prototype (10874 only)");

  pinMode(board::PIN_LED_R, OUTPUT);
  pinMode(board::PIN_LED_G, OUTPUT);
  pinMode(board::PIN_LED_B, OUTPUT);
  digitalWrite(board::PIN_LED_R, HIGH);
  digitalWrite(board::PIN_LED_G, HIGH);
  digitalWrite(board::PIN_LED_B, HIGH);

  display.init();
  display.setRotation(1);  // landscape 320x240
  display.setBrightness(200);
  loadTouchCalibration();
  display.fillScreen(TFT_BLACK);
  redraw("scanning for 10874");

  NimBLEDevice::init("DuploRemote");
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(100);
  scan->start(SCAN_TIME_MS, false, true);
  Serial.println("scanning; switch the 10874 on");
}

void loop() {
  if (doConnect) {
    doConnect = false;
    if (!connectToTrain()) {
      NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
    }
  }

  static uint32_t lockoutUntil = 0;
  static bool wasTouched = false;
  int32_t x = 0, y = 0;
  bool touched = display.getTouch(&x, &y);
  if (touched && !wasTouched) {
    bool isStop = (y >= 44 && x >= 106 && x < 212);
    if (isStop || millis() >= lockoutUntil) {
      handlePress(x, y);
      lockoutUntil = millis() + 400;
    }
  }
  wasTouched = touched;
  delay(10);
}
