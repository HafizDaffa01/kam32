/*
 * Panel tombol untuk ESP32-CAM (Kam32)
 *
 * Wiring:
 *   Tombol (kaki 1) -> D2 / D3 / D4 / D5
 *   Tombol (kaki 2) -> GND
 *   (tombol lain langsung ke GND, pakai pull-up internal)
 *
 *   Nano D1 (TX, 5V) --[1k]--> ESP32 GPIO3 (U0R)
 *                                 |
 *                                [2k]
 *                                 |
 *                                GND
 *
 *   Nano D0 (RX) <----------- ESP32 GPIO1 (U0T)  (3.3V, biasanya cukup)
 *   Nano GND <---------------> ESP32 GND
 *   Nano 5V  <--------------- ESP32 5V (atau supply 5V terpisah)
 *
 * Tombol:
 *   D2 = simpan foto            (kirim "s")
 *   D3 = list foto              (kirim "l")
 *   D4 = cycle theme            (kirim "t")
 *   D5 = toggle flash LED       (kirim "f")
 *
 * Catatan:
 *   - LED D13 berkedip sebentar tiap perintah terkirim.
 *   - Saat upload ESP32, lepas kabel TX Nano atau tahan RESET Nano.
 *     Saat upload Nano, lepas ESP32 / tahan RESET ESP32.
 */

#include <Arduino.h>

const uint8_t BTN_SAVE = 2;
const uint8_t BTN_LIST = 3;
const uint8_t BTN_THEME = 4;
const uint8_t BTN_FLASH = 5;

struct Button {
  uint8_t pin;
  const char* cmd;
  bool last;
  uint32_t changedAt;
};

Button buttons[] = {
    {BTN_SAVE, "s", false, 0},
    {BTN_LIST, "l", false, 0},
    {BTN_THEME, "t", false, 0},
    {BTN_FLASH, "f", false, 0},
};

uint32_t ledUntil = 0;

void send_cmd(const char* cmd) {
  Serial.println(cmd);
  digitalWrite(LED_BUILTIN, HIGH);
  ledUntil = millis() + 40;
}

void setup() {
  for (auto& b : buttons)
    pinMode(b.pin, INPUT_PULLUP);

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  Serial.begin(115200);
}

void loop() {
  const uint32_t now = millis();

  for (auto& b : buttons) {
    const bool pressed = (digitalRead(b.pin) == LOW);

    // Debounce 30 ms
    if (pressed != b.last && (now - b.changedAt) > 30) {
      b.changedAt = now;
      b.last = pressed;

      if (pressed)
        send_cmd(b.cmd);
    }
  }

  if (ledUntil && now >= ledUntil) {
    digitalWrite(LED_BUILTIN, LOW);
    ledUntil = 0;
  }
}
