#include "camera.h"

#include <Arduino.h>
#include <TJpg_Decoder.h>
#include <esp32cam.h>
#include <esp_camera.h>

#include "display.h"
#include "settings.h"
#include "storage.h"
#include "weblog.h"

using namespace Eloquent::Esp32cam;

namespace {
Cam camera;
FilmEffect currentEffect = FILM_DEFAULT;
bool cameraReady = false;

// Reset semua parameter yang bisa diubah preset ke nilai default sensor,
// supaya state tidak "bocor" dari preset sebelumnya (sensor_t menyimpan
// nilai terakhir, tidak auto-reset).
void reset_sensor(sensor_t* s) {
  s->set_special_effect(s, 0);   // 0 = none
  s->set_saturation(s, 0);
  s->set_contrast(s, 0);
  s->set_brightness(s, 0);
  s->set_ae_level(s, 0);         // exposure compensation 0
  s->set_whitebal(s, 1);         // AWB auto
  s->set_awb_gain(s, 1);         // AWB gain auto
  s->set_wb_mode(s, 0);          // 0 = auto
}

// Terapkan satu preset: reset dulu, baru override parameter yang relevan.
void apply_effect(FilmEffect e) {
  sensor_t* s = camera.sensor;
  if (!s)
    return;

  reset_sensor(s);

  switch (e) {
    case FILM_NEGATIVE:
      // Warna terbalik seperti klise/negatif roll film (inverted).
      s->set_special_effect(s, 1);   // 1 = negative (OV2640)
      break;

    case FILM_CUSTOM: {
      // Profil custom dari web: tanpa special effect + parameter sensor custom.
      const Settings& cfg = settings_get();
      s->set_special_effect(s, 0);
      s->set_brightness(s, cfg.cus_bri);
      s->set_contrast(s, cfg.cus_con);
      s->set_saturation(s, cfg.cus_sat);
      break;
    }

    case FILM_DEFAULT:
    default:
      // B&W Vintage: grayscale + kontras sedikit naik.
      s->set_special_effect(s, 2);   // 2 = grayscale
      s->set_contrast(s, 1);
      break;
  }
}

// Skala decode agar gambar muat di TFT 320x240:
// QVGA 320x240 -> 1:1; CIF 400x296 -> 1/2 (200x148); VGA 640x480 -> 1/2 (320x240).
uint8_t jpg_scale_for_frame(uint8_t frame) {
  return frame == FRAME_QVGA ? 1 : 2;
}

bool camera_begin_configured() {
  const Settings& cfg = settings_get();
  camera.aithinker();    // Select ESP32-CAM
  switch (cfg.frame) {
    case FRAME_CIF: camera.cif(); break;
    case FRAME_VGA: camera.vga(); break;
    case FRAME_QVGA:
    default: camera.qvga(); break;
  }
  camera.setQuality(cfg.quality);  // JPEG quality: 10 (best) .. 63 (low)

  if (!camera.begin()) {
    weblog_printf("%s\n", camera.getErrorMessage().c_str());
    return false;
  }

  cameraReady = true;
  TJpgDec.setJpgScale(jpg_scale_for_frame(cfg.frame));
  TJpgDec.setCallback(send_to_tft);  // Determine the callback function
  return true;
}
}  // namespace

void set_film_effect(FilmEffect effect) {
  if (effect < FILM_DEFAULT || effect >= FILM_COUNT)
    return;

  currentEffect = effect;
  if (cameraReady)
    apply_effect(effect);
  weblog_printf("Film effect: %s\n", film_effect_name(effect));
}

FilmEffect film_effect_current() {
  return currentEffect;
}

FilmEffect film_effect_cycle() {
  FilmEffect next = (FilmEffect)((currentEffect + 1) % FILM_COUNT);
  set_film_effect(next);
  return next;
}

const char* film_effect_name(FilmEffect effect) {
  switch (effect) {
    case FILM_NEGATIVE:   return "Negative";
    case FILM_CUSTOM:     return "Custom";
    case FILM_DEFAULT:
    default:              return "Default";
  }
}

void init_camera() {
  while (!camera_begin_configured()) {
    weblog_println("Retry camera init...");
    delay(200);
  }

  weblog_println("The camera can be accessed!");

  // Efek film tersimpan di NVS diterapkan sejak boot (tekan 't' di serial untuk ganti theme).
  set_film_effect((FilmEffect)settings_get().film);
}

void deinit_camera() {
  if (!cameraReady)
    return;
  esp_camera_deinit();
  cameraReady = false;
  weblog_println("Camera deinit");
}

bool reinit_camera() {
  if (cameraReady)
    return true;

  if (!camera_begin_configured())
    return false;

  apply_effect(currentEffect);
  weblog_printf("Camera reinit, effect: %s\n", film_effect_name(currentEffect));
  return true;
}

bool take_picture(bool save) {
  if (!cameraReady)
    return false;

  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    weblog_println("Fail to take a picture!");
    return false;
  }

  if (save) {
    // Log detail hanya saat menyimpan, supaya Serial Monitor tidak banjir.
    uint16_t width = 0, height = 0;
    TJpgDec.getJpgSize(&width, &height, fb->buf, fb->len);
    weblog_printf("Captured %ux%u, %u byte\n",
                  (unsigned)width, (unsigned)height, (unsigned)fb->len);
  }

  // Draw on (0,0) -> run the callback function
  TJpgDec.drawJpg(0, 0, fb->buf, fb->len);

  if (save)
    save_jpeg(fb->buf, fb->len);

  // Free the memory (buffer harus masih valid saat save_jpeg dipanggil)
  esp_camera_fb_return(fb);

  return true;
}
