// Duplo Train Remote — milestone 2: BLE scanner (first compile
// is in Martin's IDE, 2026-12-19; bring-up passed same evening).
//
// Pure observer. It scans, logs every advertiser, connects to anything
// advertising the LEGO Wireless Protocol service, subscribes to the
// one characteristic, and logs every notification as hex with the
// message type named. It sends NO commands to the train — no motor,
// no light, no sound. The point is to learn how Martin's two trains
// (10874 first generation, 10427 newer) differ: advertisement,
// attached-I/O port map, pairing behaviour.
//
// How to run, one train at a time:
//   1. Install NimBLE-Arduino 2.x (Library Manager) — same board
//      settings as the bring-up sketch: ESP32 Dev Module.
//   2. Upload this sketch, open serial monitor at 115200.
//   3. Switch ONE train on (light blinking white = connectable,
//      roughly 30 s). Close the LEGO app first; one BLE connection
//      at a time.
//   4. It connects, logs notifications for up to 90 s, disconnects,
//      and resumes scanning. Switch the train off, repeat with the
//      other one, and compare the two logs.
//
// Expected notifications include Hub Attached I/O (type 0x04) listing
// each port and device type — that is the port map we need before
// any motor command is sent in milestone 3.
//
// Bonding: the 10427 (system type 0x21) reportedly requires BLE
// bonding, the 10874 (0x20) does not. So when the advertisement says
// 0x21, this sketch asks for a secured (Just Works, bonded) link
// right after connecting and logs whether encryption/bonding
// succeeded; for 0x20 it stays plain. Either way it keeps going and
// logs what happens, so a pairing refusal shows up in the log as
// itself instead of as a mysterious disconnect. Bonds are stored by
// NimBLE in NVS, so a second run should reconnect without pairing
// again — that, too, is worth seeing in the log.

#include <Arduino.h>
#include <NimBLEDevice.h>

static const char* LEGO_SERVICE_UUID =
    "00001623-1212-efde-1623-785feabcd123";
static const char* LEGO_CHAR_UUID =
    "00001624-1212-efde-1623-785feabcd123";

static const uint32_t SCAN_TIME_MS = 30000;
static const uint32_t CONNECTED_LOG_MS = 90000;

static const NimBLEAdvertisedDevice* advDevice = nullptr;
static uint8_t advSystemType = 0;  // from LEGO manufacturer data
static bool doConnect = false;
static bool connected = false;
static uint32_t connectedSinceMs = 0;
static NimBLEClient* client = nullptr;

static const char* messageTypeName(uint8_t type) {
  switch (type) {
    case 0x01: return "Hub Properties";
    case 0x02: return "Hub Actions";
    case 0x03: return "Hub Alerts";
    case 0x04: return "Hub Attached I/O";
    case 0x05: return "Generic Error";
    case 0x21: return "Port Information";
    case 0x22: return "Port Mode Information";
    case 0x41: return "Port Input Format (single)";
    case 0x42: return "Port Input Format (combined)";
    case 0x45: return "Port Value (single)";
    case 0x46: return "Port Value (combined)";
    case 0x81: return "Port Output Command";
    case 0x82: return "Port Output Command Feedback";
    default:   return "unknown";
  }
}

static void printHex(const uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; i++) {
    Serial.printf("%02X%s", data[i], i + 1 < length ? " " : "");
  }
}

static void notifyCB(NimBLERemoteCharacteristic* chr, uint8_t* data,
                     size_t length, bool isNotify) {
  (void)chr;
  Serial.printf("[%s] ", isNotify ? "notify" : "indicate");
  printHex(data, length);
  if (length >= 3) {
    Serial.printf("  <- type 0x%02X %s", data[2],
                  messageTypeName(data[2]));
    if (data[2] == 0x04 && length >= 5) {
      // Hub Attached I/O: [len][hub][0x04][port][event][io type lo][hi]...
      Serial.printf("  port=%u event=%u", data[3], data[4]);
      if (length >= 7) {
        Serial.printf(" ioType=0x%04X",
                      (unsigned)(data[5] | (data[6] << 8)));
      }
    }
  }
  Serial.println();
}

class ClientCallbacks : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient* pClient) override {
    Serial.printf("connected to %s\n",
                  pClient->getPeerAddress().toString().c_str());
  }
  void onDisconnect(NimBLEClient* pClient, int reason) override {
    Serial.printf("disconnected from %s, reason=%d\n",
                  pClient->getPeerAddress().toString().c_str(), reason);
    // Restart scanning here, not only in loop()'s 90 s timeout: if
    // the train drops the link early (switched off, idle timeout,
    // out of range), connected goes false and loop() would never
    // restart the scan — the scanner would sit idle until reset.
    // Only for a session that actually subscribed; connectToTrain()
    // failure paths restart the scan themselves.
    bool wasConnected = connected;
    connected = false;
    if (wasConnected && !doConnect) {
      Serial.println("rescanning; switch the next train on");
      NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
    }
  }
  // Pairing/bonding outcome. We only log it: if encryption failed,
  // service discovery below will show the consequences, and the log
  // will say why.
  void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
    Serial.printf("authentication complete: encrypted=%d, bonds stored=%d\n",
                  connInfo.isEncrypted() ? 1 : 0,
                  NimBLEDevice::getNumBonds());
  }
  // Just Works should never ask, but if the train wants numeric
  // comparison, this is a parent-run scanner: confirm and log it.
  void onConfirmPasskey(NimBLEConnInfo& connInfo, uint32_t passkey) override {
    Serial.printf("confirming passkey %06u (numeric comparison)\n",
                  (unsigned)passkey);
    NimBLEDevice::injectConfirmPasskey(connInfo, true);
  }
} clientCallbacks;

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    Serial.printf("adv: %s\n", device->toString().c_str());
    if (device->isAdvertisingService(NimBLEUUID(LEGO_SERVICE_UUID))) {
      advSystemType = 0;  // re-read from this advertisement below
    }
    if (device->haveManufacturerData()) {
      std::string mfg = device->getManufacturerData();
      Serial.print("     manufacturer data: ");
      printHex(reinterpret_cast<const uint8_t*>(mfg.data()), mfg.size());
      Serial.println();
      // LEGO company ID 0x0397 (little-endian 97 03), then button state,
      // then system-type byte: 0x20 = Duplo train 1st gen (10874),
      // 0x21 = Duplo train 2nd gen (10427, needs BLE pairing).
      if (mfg.size() >= 4 && (uint8_t)mfg[0] == 0x97 &&
          (uint8_t)mfg[1] == 0x03) {
        uint8_t sys = (uint8_t)mfg[3];
        advSystemType = sys;
        Serial.printf("     LEGO hub, system type 0x%02X%s\n", sys,
                      sys == 0x20 ? " = Duplo train 1st gen (10874)"
                      : sys == 0x21 ? " = Duplo train 2nd gen (10427)"
                                    : "");
      }
    }
    if (!connected && !doConnect &&
        device->isAdvertisingService(NimBLEUUID(LEGO_SERVICE_UUID))) {
      Serial.println(">>> LEGO hub found, connecting");
      NimBLEDevice::getScan()->stop();
      advDevice = device;
      doConnect = true;
    }
  }
  void onScanEnd(const NimBLEScanResults& results, int reason) override {
    Serial.printf("scan ended, reason=%d, devices=%d\n", reason,
                  results.getCount());
    if (!connected && !doConnect) {
      NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
    }
  }
} scanCallbacks;

static bool connectToTrain() {
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCallbacks, false);
    client->setConnectTimeout(10000);
  }
  if (!client->connect(advDevice)) {
    Serial.println("connect failed (train still blinking white?)");
    return false;
  }
  Serial.printf("system type 0x%02X, already bonded=%d\n", advSystemType,
                NimBLEDevice::isBonded(client->getPeerAddress()) ? 1 : 0);
  if (advSystemType == 0x21) {
    // 10427: bond before touching the service, like the LEGO app
    // would. Log the outcome either way and carry on observing.
    Serial.println("10427: requesting secured/bonded link");
    bool secured = client->secureConnection();
    Serial.printf("secureConnection -> %d, bonds stored=%d\n",
                  secured ? 1 : 0, NimBLEDevice::getNumBonds());
  }
  NimBLERemoteService* svc = client->getService(LEGO_SERVICE_UUID);
  if (!svc) {
    Serial.println("LEGO service not found after connect");
    client->disconnect();
    return false;
  }
  NimBLERemoteCharacteristic* chr = svc->getCharacteristic(LEGO_CHAR_UUID);
  if (!chr) {
    Serial.println("LEGO characteristic not found");
    client->disconnect();
    return false;
  }
  Serial.printf("characteristic: canNotify=%d canWrite=%d canRead=%d\n",
                chr->canNotify(), chr->canWrite(), chr->canRead());
  if (chr->canNotify() && !chr->subscribe(true, notifyCB)) {
    Serial.println("subscribe failed");
    client->disconnect();
    return false;
  }
  Serial.println("subscribed; logging notifications, sending nothing");
  connected = true;
  connectedSinceMs = millis();
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("Duplo BLE scanner (observer only, no commands sent)");
  NimBLEDevice::init("DuploRemoteScanner");
  // Bonding on, no MITM, secure connections on; no input/output
  // capability, so pairing is Just Works — no passkey for anyone to
  // type, least of all a child. Only actually invoked for the 10427.
  NimBLEDevice::setSecurityAuth(true, false, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  Serial.printf("bonds already stored: %d\n", NimBLEDevice::getNumBonds());
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCallbacks, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(100);
  scan->start(SCAN_TIME_MS, false, true);
  Serial.println("scanning; switch one train on");
}

void loop() {
  if (doConnect) {
    doConnect = false;
    if (!connectToTrain()) {
      NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
    }
  }
  if (connected && millis() - connectedSinceMs >= CONNECTED_LOG_MS) {
    Serial.println("90 s logged; disconnecting to scan again");
    // onDisconnect() restarts the scan; do not also start it here,
    // or the duplicate restart churns the scan for nothing.
    if (client) client->disconnect();
  }
  delay(10);
}
