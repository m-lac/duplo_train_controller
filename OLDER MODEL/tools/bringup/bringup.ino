// Duplo Train Remote — milestone 1: board bring-up.
//
// Target: classic yellow CYD (ESP32-2432S028, two-USB revision),
// Martin's two identical Heemol boards. One sketch for both remotes.
//
// Proves, in order: serial over USB, display (colour bars + text),
// backlight, resistive touch with calibration stored in NVS.
// No Bluetooth yet; that is milestone 2 (BLE scanner).
//
// First boot (or after erasing flash): touch calibration — tap the
// arrows in the corners firmly, resistive panel. The result is saved
// and reused. Hold the screen while powering on to recalibrate.
//
// Expected after that: landscape colour bars, "DUPLO REMOTE" text,
// whacking the screen draws white dots and logs one press per whack
// (400 ms lockout — the kids are not gentle souls).
// If colours look like a photographic negative, flip cfg.invert in
// board.h. If the screen stays white, the panel is likely ILI9341
// instead of ST7789; say so and the panel class changes.
//
// Arduino IDE setup (see README for the full list):
//   Board: ESP32 Dev Module. Everything else default.
//   Library: LovyanGFX (Library Manager).
//   Cable: USB-A to USB-C or micro-USB (the C port has no CC
//   resistors, so C-to-C does not power the board).

#include <Arduino.h>
#include <Preferences.h>
#include "board.h"

static board::Display display;
static Preferences prefs;

static void drawTestScreen() {
  display.fillScreen(TFT_BLACK);

  const uint16_t bars[] = {TFT_RED, TFT_ORANGE, TFT_YELLOW, TFT_GREEN,
                           TFT_CYAN, TFT_BLUE, TFT_MAGENTA};
  const int barWidth = display.width() / 7;
  for (int i = 0; i < 7; i++) {
    display.fillRect(i * barWidth, 0, barWidth, 60, bars[i]);
  }

  display.setTextColor(TFT_WHITE, TFT_BLACK);
  display.setTextSize(3);
  display.setCursor(20, 90);
  display.print("DUPLO REMOTE");

  display.setTextSize(2);
  display.setCursor(20, 140);
  display.print("bring-up: whack me");
}

static void loadOrCalibrateTouch() {
  uint16_t cal[8];
  prefs.begin("duplo", false);
  const bool haveCal = prefs.getBytesLength("touchcal") == sizeof(cal) &&
                       prefs.getBytes("touchcal", cal, sizeof(cal)) ==
                           sizeof(cal);

  // Holding the screen at power-on forces recalibration.
  int32_t x = 0, y = 0;
  const bool heldAtBoot = display.getTouch(&x, &y);

  if (haveCal && !heldAtBoot) {
    display.setTouchCalibrate(cal);
    Serial.println("touch calibration loaded from NVS");
  } else {
    Serial.println("touch calibration: tap the corner arrows firmly");
    display.fillScreen(TFT_BLACK);
    display.setTextColor(TFT_WHITE, TFT_BLACK);
    display.setTextSize(2);
    display.setCursor(20, 100);
    display.print("Tap the arrows");
    display.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 30);
    display.setTouchCalibrate(cal);  // apply now, not just next boot
    prefs.putBytes("touchcal", cal, sizeof(cal));
    Serial.println("touch calibration saved to NVS");
  }
  prefs.end();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("Duplo remote bring-up");
  Serial.printf("chip: %s rev %d, cores %d, flash %u MB\n",
                ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(),
                ESP.getFlashChipSize() / (1024 * 1024));

  // RGB LED off (active low).
  pinMode(board::PIN_LED_R, OUTPUT);
  pinMode(board::PIN_LED_G, OUTPUT);
  pinMode(board::PIN_LED_B, OUTPUT);
  digitalWrite(board::PIN_LED_R, HIGH);
  digitalWrite(board::PIN_LED_G, HIGH);
  digitalWrite(board::PIN_LED_B, HIGH);

  display.init();
  display.setRotation(1);  // landscape 320x240
  display.setBrightness(200);

  loadOrCalibrateTouch();
  drawTestScreen();

  Serial.printf("display %dx%d ready\n", display.width(), display.height());
}

void loop() {
  static uint32_t lockoutUntil = 0;
  static bool wasTouched = false;

  int32_t x = 0, y = 0;
  const bool touched = display.getTouch(&x, &y);

  if (touched && !wasTouched && millis() >= lockoutUntil) {
    // One press per whack; ignore the follow-through for 400 ms.
    display.fillCircle(x, y, 10, TFT_WHITE);
    Serial.printf("whack at %ld,%ld\n", (long)x, (long)y);
    lockoutUntil = millis() + 400;
  }
  wasTouched = touched;

  delay(10);
}
