#include "storage.h"

#include <LittleFS.h>

#include "settings.h"
#include "weblog.h"

// SD (tidak dipakai, disimpan untuk referensi):
// #include <SD.h>
// #include <SPI.h>
// #include "config.h"

namespace {

fs::FS* activeFs = nullptr;
const char* activeName = "none";
uint32_t nextPhoto = 1;
uint32_t freeKb = 0;
char lastSaved[16] = "";
uint32_t lastCleared = 0;

const char kB64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// Ambil nama dasar (tanpa folder) dan cek pola IMG_xxxxx.JPG.
bool is_photo_name(const char* name, uint32_t* number = nullptr) {
  const char* base = strrchr(name, '/');
  base = base ? base + 1 : name;

  const size_t n = strlen(base);
  if (n != 13 || strncmp(base, "IMG_", 4) != 0 ||
      strcmp(base + 9, ".JPG") != 0)
    return false;

  for (size_t i = 4; i < 9; i++) {
    if (base[i] < '0' || base[i] > '9')
      return false;
  }

  if (number)
    *number = (uint32_t)strtoul(base + 4, nullptr, 10);
  return true;
}

const char* base_name(const char* name) {
  const char* base = strrchr(name, '/');
  return base ? base + 1 : name;
}

void refresh_free_kb() {
  if (!activeFs) {
    freeKb = 0;
    return;
  }

  const size_t total = LittleFS.totalBytes();
  const size_t used = LittleFS.usedBytes();
  freeKb = (uint32_t)((total - used) / 1024);
}

uint32_t count_photos() {
  if (!activeFs)
    return 0;
  File root = activeFs->open("/");
  if (!root)
    return 0;
  uint32_t count = 0;
  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      if (is_photo_name(nameBuf, nullptr))
        count++;
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();
  return count;
}

// Hapus foto dengan nomor terkecil. Return true kalau ada yang terhapus.
bool delete_oldest_photo() {
  if (!activeFs)
    return false;

  File root = activeFs->open("/");
  if (!root)
    return false;

  uint32_t minNum = 0xFFFFFFFFUL;
  char victim[32] = "";
  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      uint32_t num = 0;
      if (is_photo_name(nameBuf, &num) && num < minNum) {
        minNum = num;
        snprintf(victim, sizeof(victim), "/%s", base_name(nameBuf));
      }
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();

  if (victim[0] == '\0')
    return false;
  return activeFs->remove(victim);
}

// Cari nomor foto tertinggi yang sudah ada, supaya file baru tidak menimpa.
uint32_t find_next_photo_number(fs::FS& fs) {
  File root = fs.open("/");
  if (!root)
    return 1;

  uint32_t maxNum = 0;
  File entry = root.openNextFile();

  while (entry) {
    if (!entry.isDirectory()) {
      uint32_t num = 0;
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      if (is_photo_name(nameBuf, &num) && num > maxNum)
        maxNum = num;
    }
    entry.close();
    entry = root.openNextFile();
  }

  root.close();
  return maxNum + 1;
}

// SD (tidak dipakai, disimpan untuk referensi):
// bool mount_sd() {
//   // Bus SPI sudah dipakai TFT (VSPI). Panggil begin dengan pin yang sama
//   // supaya spi.begin() di dalam SD.begin() tidak mengubah pin ke default.
//   SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, -1);
//   if (!SD.begin(SD_CS, SPI, 1000000))
//     return false;
//   File root = SD.open("/");
//   if (!root)
//     return false;
//   root.close();
//   return true;
// }

bool mount_littlefs() {
  // true = format partisi kalau belum ada filesystem
  if (!LittleFS.begin(true))
    return false;

  File root = LittleFS.open("/");
  if (!root)
    return false;
  root.close();
  return true;
}

void write_base64(File& f, Print& out) {
  uint8_t in[3];
  size_t lineLen = 0;
  size_t n;

  while ((n = f.read(in, 3)) > 0) {
    const uint32_t v = ((uint32_t)in[0] << 16) |
                       (n > 1 ? ((uint32_t)in[1] << 8) : 0) |
                       (n > 2 ? (uint32_t)in[2] : 0);

    const char enc[4] = {
        kB64[(v >> 18) & 0x3F],
        kB64[(v >> 12) & 0x3F],
        (char)(n > 1 ? kB64[(v >> 6) & 0x3F] : '='),
        (char)(n > 2 ? kB64[v & 0x3F] : '=')};

    for (uint8_t i = 0; i < 4; i++) {
      out.write((uint8_t)enc[i]);
      if (++lineLen == 76) {
        out.write('\n');
        lineLen = 0;
      }
    }
  }

  if (lineLen)
    out.write('\n');
}

}  // namespace

bool init_storage() {
  // SD (tidak dipakai, disimpan untuk referensi):
  // if (mount_sd()) { activeFs = &SD; activeName = "SD"; usingLittleFS = false; } else

  if (mount_littlefs()) {
    activeFs = &LittleFS;
    activeName = "LittleFS";
  } else {
    activeFs = nullptr;
    activeName = "none";
    weblog_println("Storage: LittleFS tidak bisa dipakai");
    return false;
  }

  nextPhoto = find_next_photo_number(*activeFs);
  refresh_free_kb();

  weblog_printf("Storage: %s siap, foto berikutnya IMG_%05lu.JPG, free %luK\n",
                activeName, (unsigned long)nextPhoto, (unsigned long)freeKb);
  return true;
}

bool save_jpeg(const uint8_t* buf, size_t len) {
  lastSaved[0] = '\0';

  if (!activeFs) {
    weblog_println("Storage: tidak aktif, simpan dilewati");
    return false;
  }

  const Settings& cfg = settings_get();
  if (cfg.max_photos > 0) {
    uint32_t count = count_photos();
    while (count >= cfg.max_photos) {
      if (!delete_oldest_photo())
        break;
      count--;
    }
    refresh_free_kb();
  }

  char path[24];
  for (int attempt = 0; attempt < 100; attempt++) {
    snprintf(path, sizeof(path), "/IMG_%05lu.JPG", (unsigned long)nextPhoto);

    File f = activeFs->open(path, FILE_WRITE);
    bool ok = false;
    if (f) {
      const size_t written = f.write(buf, len);
      f.close();
      ok = (written == len);
    }

    if (ok) {
      strncpy(lastSaved, base_name(path), sizeof(lastSaved) - 1);
      lastSaved[sizeof(lastSaved) - 1] = '\0';
      nextPhoto++;
      refresh_free_kb();
      weblog_printf("Storage: tersimpan %s (%u byte), free %luK\n",
                    path, (unsigned)len, (unsigned long)freeKb);
      return true;
    }

    if (activeFs->exists(path))
      activeFs->remove(path);
    weblog_printf("Storage: tulis gagal %s\n", path);
    if (!cfg.auto_del) {
      weblog_println("Storage: auto_del nonaktif, simpan gagal");
      return false;
    }
    if (!delete_oldest_photo()) {
      weblog_println("Storage: auto_del tidak ada foto untuk dihapus");
      return false;
    }
    refresh_free_kb();
  }

  weblog_println("Storage: simpan gagal setelah retry");
  return false;
}

uint32_t storage_free_kb() {
  return freeKb;
}

const char* storage_label() {
  if (!activeFs)
    return "--";
  return "FS";
}

bool storage_is_photo_name(const char* name, uint32_t* number) {
  return is_photo_name(name, number);
}

void storage_stats(StorageStats& out) {
  memset(&out, 0, sizeof(out));
  if (!activeFs)
    return;

  out.total_bytes = LittleFS.totalBytes();
  out.used_bytes = LittleFS.usedBytes();
  out.free_bytes = (out.total_bytes >= out.used_bytes)
                       ? (out.total_bytes - out.used_bytes)
                       : 0;

  File root = activeFs->open("/");
  if (!root)
    return;

  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      uint32_t number = 0;
      if (is_photo_name(nameBuf, &number)) {
        out.photo_count++;
        out.photo_bytes += (uint32_t)entry.size();
      }
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();
}

bool storage_format() {
  if (!activeFs)
    return false;
  if (!LittleFS.format())
    return false;
  if (!LittleFS.begin(true))
    return false;
  nextPhoto = 1;
  refresh_free_kb();
  weblog_println("Storage: LittleFS diformat");
  return true;
}

void storage_list(Print& out) {
  if (!activeFs) {
    out.println("Storage tidak aktif");
    return;
  }

  File root = activeFs->open("/");
  if (!root) {
    out.println("Gagal buka root");
    return;
  }

  uint32_t count = 0;
  File entry = root.openNextFile();

  out.println("Gunakan 'p <nomor>' untuk dump:");
  while (entry) {
    if (!entry.isDirectory()) {
      uint32_t number = 0;
      const char* nm = entry.name();
      const char* nmCopy = nm ? nm : "(null)";
      const uint32_t sz = (unsigned)entry.size();
      char nameBuf[32];
      snprintf(nameBuf, sizeof(nameBuf), "%s", nmCopy);
      if (is_photo_name(nameBuf, &number)) {
        out.printf("p %-3lu %s (%u byte)\n", (unsigned long)number,
                   base_name(nameBuf), (unsigned)sz);
        count++;
      }
    }
    entry.close();
    entry = root.openNextFile();
  }

  root.close();
  out.printf("Total: %lu foto, free %luK\n", (unsigned long)count,
             (unsigned long)freeKb);
}

bool storage_dump(uint32_t number, Print& out) {
  if (!activeFs) {
    out.println("Storage tidak aktif");
    return false;
  }

  char path[20];
  snprintf(path, sizeof(path), "/IMG_%05lu.JPG", (unsigned long)number);

  File f = activeFs->open(path, FILE_READ);
  if (!f) {
    out.printf("IMG_%05lu.JPG tidak ditemukan\n", (unsigned long)number);
    return false;
  }

  const char* name = base_name(path);
  out.printf("-----BEGIN %s-----\n", name);
  write_base64(f, out);
  f.close();
  out.printf("-----END %s-----\n", name);
  return true;
}

bool storage_rename(const char* from, const char* to) {
  if (!activeFs || !from || !to)
    return false;
  if (strchr(from, '/') || strchr(from, '\\') || strchr(to, '/') ||
      strchr(to, '\\'))
    return false;
  uint32_t fromNum = 0, toNum = 0;
  if (!is_photo_name(from, &fromNum) || !is_photo_name(to, &toNum))
    return false;

  char fromPath[24];
  char toPath[24];
  snprintf(fromPath, sizeof(fromPath), "/%s", base_name(from));
  snprintf(toPath, sizeof(toPath), "/%s", base_name(to));
  if (strcmp(fromPath, toPath) == 0)
    return true;
  if (!activeFs->exists(fromPath) || activeFs->exists(toPath))
    return false;
  if (!activeFs->rename(fromPath, toPath))
    return false;
  if (toNum >= nextPhoto)
    nextPhoto = toNum + 1;
  return true;
}

bool storage_delete(const char* name) {
  if (!activeFs || !is_photo_name(name))
    return false;

  char path[24];
  snprintf(path, sizeof(path), "/%s", base_name(name));
  if (!activeFs->exists(path))
    return false;

  const bool ok = activeFs->remove(path);
  if (ok)
    refresh_free_kb();
  return ok;
}

uint32_t storage_delete_all() {
  if (!activeFs)
    return 0;

  uint32_t count = 0;
  bool ok = true;

  while (true) {
    File root = activeFs->open("/");
    if (!root) {
      ok = false;
      break;
    }

    File entry = root.openNextFile();
    char victim[32] = "";

    while (entry) {
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      const bool match = !entry.isDirectory() && is_photo_name(nameBuf);
      if (match) {
        snprintf(victim, sizeof(victim), "/%s", base_name(nameBuf));
        entry.close();  // LittleFS menolak unlink selama file masih terbuka
        break;
      }
      entry.close();
      entry = root.openNextFile();
    }

    root.close();

    if (victim[0] == '\0')
      break;

    if (!activeFs->remove(victim)) {
      ok = false;
      break;
    }
    count++;
  }

  if (ok)
    nextPhoto = 1;

  lastCleared = count;
  refresh_free_kb();
  return count;
}

bool storage_exists(const char* name) {
  if (!activeFs || !is_photo_name(name))
    return false;
  char path[24];
  snprintf(path, sizeof(path), "/%s", base_name(name));
  return activeFs->exists(path);
}

void storage_clear(Print& out) {
  if (!activeFs) {
    out.println("Storage tidak aktif");
    return;
  }

  const uint32_t count = storage_delete_all();
  out.printf("Dihapus %lu foto, free %luK\n", (unsigned long)count,
             (unsigned long)freeKb);
}

uint32_t storage_entries(StorageEntry* out, uint32_t max) {
  if (!activeFs)
    return 0;

  File root = activeFs->open("/");
  if (!root)
    return 0;

  uint32_t count = 0;
  File entry = root.openNextFile();

  while (entry) {
    if (!entry.isDirectory()) {
      uint32_t number = 0;
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      const uint32_t sz = (uint32_t)entry.size();
      if (is_photo_name(nameBuf, &number)) {
        if (out && count < max) {
          out[count].number = number;
          out[count].size = sz;
        }
        count++;
      }
    }
    entry.close();
    entry = root.openNextFile();
  }

  root.close();
  return count;
}

const char* storage_last_saved() {
  return lastSaved;
}

uint32_t storage_last_cleared() {
  return lastCleared;
}
