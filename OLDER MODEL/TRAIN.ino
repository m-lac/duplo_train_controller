// Duplo Train Remote - older sets (10874/10875, system type 0x20).
// Driver version 2 (2026-12-22): timed connect setup sequence.
//
// Graduated from prototype 2026-12-20 after field-testing with
// the kids. This sketch is the older-generation remote: plain
// connect (no bonding), motor port 0, speaker 1, light 17,
// voltage 20. The newer 10427 (system type 0x21, bonding) gets
// its own subset split from this code once scanned.
//
// What it does: scans for a LEGO hub advertising system type 0x20,
// connects, and shows a 3x2 whack-proof grid (Martin's layout,
// 2026-12-20), colours mirroring the action bricks:
//   triangle up = faster  red = stop      yellow = honk
//   triangle down = slower  blue = refuel (water sound)
//                         white = light
// Kids drive STOP -> choose direction and never used the green
// reverse shortcut (field test 2026-12-20), so it became the
// blue refuel brick, completing the action-brick set.
// The left column is one throttle ladder (Martin, 2026-12-20):
// -40 / 0 / 35 / 45 / 55 (Martin, 2026-12-20). Up steps one rung,
// down one rung down; ends do nothing. 400 ms lockout, STOP
// cuts through.
// Every (re)connect brakes first so the ladder starts from
// known truth.
// Light cycles colours then off. Honk/light bytes per Pybricks'
// duplo.py (speaker port 1 mode 1, horn 9; light port 17).
//
// Motor command is LEGO Wireless Protocol Port Output Command:
//   08 00 81 <port> 11 51 00 <power>
// WriteDirectModeData (0x51), mode 0 (power), signed -100..100,
// 0x7F = brake. Speeds capped by skull session 2026-12-20: high
// speed only drains battery and wears the mechanism. Field test
// 2026-12-20: 65 too generous on fresh batteries, 40 barely moved
// on a worn set, so the ladder became five finer rungs:
// -40 / 0 / 35 / 45 / 55. Battery voltage (port 20) in status bar. Direction sign confirmed +1 on the real 10874,
// 2026-12-19 (forward goes forward).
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
// Throttle ladder rungs; index 1 is stop. Capped well below full:
// high speed only drains battery and wears the mechanism.
static const int8_t LADDER[5] = {-40, 0, 35, 45, 55};
static const int LADDER_STOP = 1;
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
static int ladderIndex = LADDER_STOP;
static volatile bool linkLost = false;  // set in callback, handled in loop()
static uint8_t lightIndex = 0;
static volatile int32_t batteryMv = 0;  // from voltage port 20

// ---- screen -------------------------------------------------------

static void drawStatus(const char* text) {
  display.fillRect(0, 0, 320, 36, TFT_BLACK);
  display.setTextColor(TFT_WHITE, TFT_BLACK);
  display.setTextSize(2);
  display.setCursor(10, 9);
  display.print(text);
  display.setCursor(196, 9);
  if (batteryMv > 0) display.printf("%d.%dV", batteryMv / 1000,
                                    (batteryMv % 1000) / 100);
  display.setCursor(272, 9);
  display.printf("%d", (int)currentPower);
}

static void drawButtons() {
  // 3x2 grid below the status bar, each cell ~106x102.
  // Colours mirror the action bricks deliberately (Martin):
  // red stop, yellow honk, green reverse, white light.
  struct Cell { uint16_t colour; const char* label; };
  const Cell cells[6] = {
      {0x2104, "UP"},  {TFT_RED, "STOP"}, {TFT_YELLOW, "HONK"},
      {0x2104, "DOWN"},  {TFT_BLUE, "FUEL"}, {TFT_WHITE, "LIGHT"}};
  for (int i = 0; i < 6; i++) {
    int cx = (i % 3) * 107 + 2;
    int cy = 38 + (i / 3) * 101;
    // Colours are the language (they mirror the action bricks),
    // so a cell always shows its colour. No highlight: honk,
    // light and reverse are momentary, and the ladder's state
    // is the train moving. Grey only while disconnected.
    display.fillRoundRect(cx, cy, 103, 98, 14,
                          connected ? cells[i].colour : TFT_DARKGREY);
    uint16_t ink = (connected &&
                    (cells[i].colour == TFT_YELLOW ||
                     cells[i].colour == TFT_WHITE))
                       ? TFT_BLACK : TFT_WHITE;
    display.setTextColor(ink);
    if (i == 0 || i == 3) {
      // Ladder: plain yellow triangles on dark. Green/blue here
      // confused the kids (field test 2026-12-20); colour language
      // belongs to the action-brick buttons only.
      uint16_t tri = connected ? TFT_YELLOW : TFT_WHITE;
      if (i == 0)
        display.fillTriangle(cx + 51, cy + 18, cx + 20, cy + 80,
                             cx + 82, cy + 80, tri);
      else
        display.fillTriangle(cx + 51, cy + 80, cx + 20, cy + 18,
                             cx + 82, cy + 18, tri);
    } else {
      display.setTextSize(3);
      int w = strlen(cells[i].label) * 18;
      display.setCursor(cx + (103 - w) / 2, cy + 38);
      display.print(cells[i].label);
    }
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

static bool sendSound(uint8_t index, const char* name) {
  if (!connected || !legoChar) return false;
  uint8_t msg[8] = {0x08, 0x00, 0x81, 0x01, 0x11, 0x51, 0x01, index};
  bool ok = legoChar->writeValue(msg, sizeof(msg), false);
  Serial.printf("%s -> %s\n", name, ok ? "sent" : "FAILED");
  return ok;
}

static bool sendLight() {
  if (!connected || !legoChar) return false;
  // LEGO colour ids: none, magenta, blue, green, yellow, orange, red
  static const uint8_t colours[7] = {0, 2, 3, 6, 7, 8, 9};
  lightIndex = (lightIndex + 1) % 7;
  uint8_t msg[8] = {0x08, 0x00, 0x81, 0x11,
                    0x11, 0x51, 0x00, colours[lightIndex]};
  bool ok = legoChar->writeValue(msg, sizeof(msg), false);
  Serial.printf("light %d -> %s\n", colours[lightIndex],
                ok ? "sent" : "FAILED");
  return ok;
}

static void notifyCB(NimBLERemoteCharacteristic* chr, uint8_t* data,
                     size_t length, bool isNotify) {
  (void)chr; (void)isNotify;
  if (length >= 6 && data[2] == 0x45 && data[3] == 20) {
    batteryMv = data[4] | (data[5] << 8);
    Serial.printf("battery %ld mV\n", (long)batteryMv);
    return;
  }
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
    // No drawing or scan-start from inside the NimBLE callback:
    // it runs on the stack's task and would race loop()'s touch
    // handling and redraws. loop() picks this up instead.
    if (wasConnected && !doConnect) linkLost = true;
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
      Serial.println("not an older set, ignoring");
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
  // Timed setup sequence (driver v2, Martin 2026-12-22). These are
  // no-response writes; sent in a burst straight after subscribe,
  // the speaker setup can be dropped and sound stays dead while
  // motor and light (no setup needed) work. Pace them instead:
  // handshake, wait, battery setup, wait, sound setup.
  delay(500);
  // Voltage notifications: port 20, mode 0, delta 100 mV.
  uint8_t volt[10] = {0x0A, 0x00, 0x41, 20, 0x00,
                      100, 0x00, 0x00, 0x00, 0x01};
  bool voltOk = legoChar->writeValue(volt, sizeof(volt), false);
  Serial.printf("battery setup -> %s\n", voltOk ? "sent" : "FAILED");
  delay(500);
  // Port Input Format Setup: enables the speaker (Pybricks duplo.py).
  uint8_t spk[10] = {0x0A, 0x00, 0x41, 0x01, 0x01,
                     0x01, 0x00, 0x00, 0x00, 0x01};
  bool spkOk = legoChar->writeValue(spk, sizeof(spk), false);
  Serial.printf("sound setup -> %s\n", spkOk ? "sent" : "FAILED");
  delay(500);
  // Establish a known state: if the train kept rolling through a
  // BLE drop (or an action brick set it going), the ladder must not
  // reason from a stale "stopped" and step straight into reverse
  // against a moving train. Brake first, then the ladder is truth.
  ladderIndex = LADDER_STOP;
  currentPower = 0;
  sendPower(0x7F);
  Serial.println("ready: whack FWD");
  redraw("train ready");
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
  if (!connected || y < 38) return;
  int col = x / 107; if (col > 2) col = 2;
  int row = (y - 38) / 101; if (row > 1) row = 1;
  int cell = row * 3 + col;
  switch (cell) {
    case 0:  // throttle up one rung
      if (ladderIndex < 4) {
        int next = ladderIndex + 1;
        if (sendPower(next == LADDER_STOP ? 0x7F : LADDER[next]))
          ladderIndex = next;
      }
      break;
    case 1:  // stop
      if (sendPower(0x7F)) ladderIndex = LADDER_STOP;
      break;
    case 2:  // honk
      sendSound(9, "honk");  // horn
      break;
    case 3:  // throttle down one rung
      if (ladderIndex > 0) {
        int next = ladderIndex - 1;
        if (sendPower(next == LADDER_STOP ? 0x7F : LADDER[next]))
          ladderIndex = next;
      }
      break;
    case 4:  // refuel: water sound, blue action brick
      sendSound(7, "refuel");
      break;
    case 5:  // light
      sendLight();
      break;
  }
  redraw("train ready");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("Duplo remote (older sets, 10874)");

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
  redraw("scanning for train");

  NimBLEDevice::init("DuploRemote");
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(100);
  scan->start(SCAN_TIME_MS, false, true);
  Serial.println("scanning; switch the train on");
}

void loop() {
  static int32_t shownMv = 0;
  if (connected && batteryMv != shownMv) {
    shownMv = batteryMv;
    drawStatus("10874 ready");
  }
  if (linkLost) {
    linkLost = false;
    redraw("train gone - scanning");
    NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
  }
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
    bool isStop = (y >= 38 && y < 139 && x >= 107 && x < 214);
    if (isStop || millis() >= lockoutUntil) {
      handlePress(x, y);
      lockoutUntil = millis() + 400;
    }
  }
  wasTouched = touched;
  delay(10);
}
