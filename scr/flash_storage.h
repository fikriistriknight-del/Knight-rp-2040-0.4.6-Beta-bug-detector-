// src/flash_storage.h
#pragma once
#include <Arduino.h>
#include <EEPROM.h>
#include <stddef.h>
#include <string.h>
#include "config.h"
#include "dsp_audio.h"
#include "usb_audio_hid.h"   // uac2DrainRxTask()

#define FLASH_MAGIC_CODE  0x4B4E4754UL // "KNGT"
#define FLASH_STRUCT_VER  0x0005
#define FLASH_STRUCT_VER_V4 0x0004
#define FLASH_STRUCT_VER_V3 0x0003
#define EEPROM_TOTAL_SIZE 2048

static_assert(sizeof(FlashImage) <= EEPROM_TOTAL_SIZE, "FlashImage melebihi ukuran EEPROM");

static bool     s_dspDirty         = false;
static bool     s_uiDirty          = false;
static uint32_t s_lastKnobChangeMs = 0;

static uint32_t calcCrc32(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; b++) {
      crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
    }
  }
  return ~crc;
}

inline void markConfigDirty() {
  s_dspDirty = true;
  s_lastKnobChangeMs = millis();
}

inline void markUiConfigDirty() {
  s_uiDirty = true;
  s_lastKnobChangeMs = millis();
}

inline void clearConfigDirty() {
  s_dspDirty = false;
  s_uiDirty  = false;
}

inline bool isConfigDirty() {
  return (s_dspDirty || s_uiDirty);
}

// Handshake hening sebelum operasi Flash. Core 0 meminta hening, Core 1 mengonfirmasi (flashMuteAck)
// setelah output meluruh mendekati nol (anti-pop). Selama menunggu, FIFO USB tetap dikuras.
// Pengganti delay(70) buta pada versi lama; ada batas waktu agar tidak pernah menggantung.
inline bool flashQuiesceAudio() {
  if (!g_shared.streamActive.load() || !g_shared.core1Ready.load()) return false;
  g_shared.flashMuteAck.store(false);
  g_shared.flashSyncMute.store(true);
  uint32_t t0 = millis();
  while (!g_shared.flashMuteAck.load() && (uint32_t)(millis() - t0) < 250U) {
    uac2DrainRxTask();
    delay(1);
  }
  return true;
}

inline void flashResumeAudio() {
  g_shared.flashSyncMute.store(false);
  g_shared.flashMuteAck.store(false);
}

inline void saveAllToFlashNow() {
  if (g_sysCfg.activePresetIdx >= 5) {
    g_sysCfg.activePresetIdx = 0;
  }
  g_presets[g_sysCfg.activePresetIdx].dap = g_activeDap;

  FlashImage img = {};
  img.magic   = FLASH_MAGIC_CODE;
  img.version = FLASH_STRUCT_VER;
  img.sys     = g_sysCfg;
  for (int i = 0; i < 5; i++) {
    img.presets[i] = g_presets[i];
    img.presets[i].name[9] = '\0';
  }
  img.crc32 = calcCrc32((const uint8_t*)&img, offsetof(FlashImage, crc32));

  FlashImage existing = {};
  EEPROM.get(0, existing);
  if (memcmp(&existing, &img, sizeof(FlashImage)) == 0) {
    clearConfigDirty();
    return;
  }

  // Penulisan Flash menghentikan Core 1 (dan eksekusi XIP) selama puluhan ms. Bila sedang streaming,
  // output diredam lewat handshake dua arah dulu agar tidak ada bunyi pop/lonjakan.
  bool quiesced = flashQuiesceAudio();

  EEPROM.put(0, img);
  EEPROM.commit();

  if (quiesced) {
    flashResumeAudio();
  }
  clearConfigDirty();
}

// Dipanggil oleh perintah AUTOSAVE dari WebUSB: simpan langsung jika hening,
// atau tunda tanpa jeda suara jika musik (terutama 96 kHz) sedang diputar
inline void syncAutoSaveSlot(uint8_t idx) {
  if (idx < 5) {
    g_sysCfg.activePresetIdx = idx;
    g_presets[idx].dap = g_activeDap;
  }
  s_dspDirty = true;
  // Setel timestamp mundur melampaui FLASH_SAVE_DELAY agar langsung disimpan begitu musik berhenti
  s_lastKnobChangeMs = millis() - FLASH_SAVE_DELAY;

  if (!g_shared.streamActive.load()) {
    saveAllToFlashNow();
  }
}

inline void deletePresetSlotNow(uint8_t idx) {
  if (idx >= 5) return;
  initSingleDefaultPreset(idx, g_presets[idx]);
  if (idx == g_sysCfg.activePresetIdx) {
    g_activeDap = g_presets[idx].dap;
    publishDapConfigToCore1(g_activeDap, g_shared.sampleRateHz.load());
  }
  saveAllToFlashNow();
}

static inline void sanitizeSysCfg() {
  if (g_sysCfg.activePresetIdx >= 5) g_sysCfg.activePresetIdx = 0;
  if (g_sysCfg.screenMode > SCR_OFF) g_sysCfg.screenMode = SCR_NORMAL;
  if (g_sysCfg.brightnessPct < 10 || g_sysCfg.brightnessPct > 100) g_sysCfg.brightnessPct = 80;
  if (g_sysCfg.vuSensitivityPct < 50 || g_sysCfg.vuSensitivityPct > 400) g_sysCfg.vuSensitivityPct = 100;
  if (g_sysCfg.bootLogoMs > 5000) g_sysCfg.bootLogoMs = BOOT_SPLASH_MS;
  if (g_sysCfg.dacOutputMode > DAC_OUT_PICO_PWM) g_sysCfg.dacOutputMode = DAC_OUT_PCM_I2S;
  g_sysCfg.perfProtectEnabled = g_sysCfg.perfProtectEnabled ? 1 : 0;
  g_sysCfg.perfAutoBypass     = g_sysCfg.perfAutoBypass ? 1 : 0;
  if (g_sysCfg.perfRecoverPct < 10 || g_sysCfg.perfRecoverPct > 90) g_sysCfg.perfRecoverPct = 60;
  g_sysCfg.perfAutoRecover = g_sysCfg.perfAutoRecover ? 1 : 0;
  g_sysCfg.clkAuto = g_sysCfg.clkAuto ? 1 : 0;
  if (g_sysCfg.clkMhz441 < CLK_MIN_MHZ || g_sysCfg.clkMhz441 > CLK_MAX_MHZ) g_sysCfg.clkMhz441 = CLK_BOOT_MHZ;
  if (g_sysCfg.clkMhz48  < CLK_MIN_MHZ || g_sysCfg.clkMhz48  > CLK_MAX_MHZ) g_sysCfg.clkMhz48  = CLK_BOOT_MHZ;
  if (g_sysCfg.clkMhz96  < CLK_MIN_MHZ || g_sysCfg.clkMhz96  > CLK_MAX_MHZ) g_sysCfg.clkMhz96  = CLK_BOOT_MHZ;
}

inline void loadAllFromFlash() {
  EEPROM.begin(EEPROM_TOTAL_SIZE);
  FlashImage img = {};
  EEPROM.get(0, img);

  uint32_t expectedCrc = calcCrc32((const uint8_t*)&img, offsetof(FlashImage, crc32));
  bool loaded = false;

  if (img.magic == FLASH_MAGIC_CODE && img.version == FLASH_STRUCT_VER && img.crc32 == expectedCrc) {
    g_sysCfg = img.sys;
    sanitizeSysCfg();
    for (int i = 0; i < 5; i++) {
      g_presets[i] = img.presets[i];
      g_presets[i].name[9] = '\0';
    }
    loaded = true;
  } else if (img.magic == FLASH_MAGIC_CODE && img.version == FLASH_STRUCT_VER_V4) {
    // Migrasi v4 -> v5: pengaturan & preset lama dipertahankan, field baru diberi default.
    FlashImageV4 old = {};
    EEPROM.get(0, old);
    uint32_t oldCrc = calcCrc32((const uint8_t*)&old, offsetof(FlashImageV4, crc32));
    if (old.crc32 == oldCrc) {
      g_sysCfg.vuMeterEnabled     = old.sys.vuMeterEnabled;
      g_sysCfg.screenMode         = old.sys.screenMode;
      g_sysCfg.brightnessPct      = old.sys.brightnessPct;
      g_sysCfg.rotate180          = old.sys.rotate180;
      g_sysCfg.activePresetIdx    = old.sys.activePresetIdx;
      g_sysCfg.dacOutputMode      = old.sys.dacOutputMode;
      g_sysCfg.vuSensitivityPct   = old.sys.vuSensitivityPct;
      g_sysCfg.bootLogoMs         = old.sys.bootLogoMs;
      g_sysCfg.perfProtectEnabled = old.sys.perfProtectEnabled;
      g_sysCfg.perfAutoBypass     = old.sys.perfAutoBypass;
      g_sysCfg.perfRecoverPct     = 60;
      g_sysCfg.perfAutoRecover    = 1;
      g_sysCfg.clkAuto            = 0;
      g_sysCfg.clkMhz441 = g_sysCfg.clkMhz48 = g_sysCfg.clkMhz96 = CLK_BOOT_MHZ;
      sanitizeSysCfg();
      for (int i = 0; i < 5; i++) {
        g_presets[i] = old.presets[i];
        g_presets[i].name[9] = '\0';
      }
      loaded = true;
      s_dspDirty = true;
      s_lastKnobChangeMs = millis() - FLASH_SAVE_DELAY;
    }
  } else if (img.magic == FLASH_MAGIC_CODE && img.version == FLASH_STRUCT_VER_V3) {
    // Migrasi dari layout lama: preset & pengaturan lama dipertahankan, field baru diberi default.
    FlashImageV3 old = {};
    EEPROM.get(0, old);
    uint32_t oldCrc = calcCrc32((const uint8_t*)&old, offsetof(FlashImageV3, crc32));
    if (old.crc32 == oldCrc) {
      g_sysCfg.vuMeterEnabled   = old.sys.vuMeterEnabled;
      g_sysCfg.screenMode       = old.sys.screenMode;
      g_sysCfg.brightnessPct    = old.sys.brightnessPct;
      g_sysCfg.rotate180        = old.sys.rotate180;
      g_sysCfg.activePresetIdx  = old.sys.activePresetIdx;
      g_sysCfg.dacOutputMode    = old.sys.dacOutputMode;
      g_sysCfg.vuSensitivityPct = old.sys.vuSensitivityPct;
      g_sysCfg.bootLogoMs       = old.sys.bootLogoMs;
      g_sysCfg.perfProtectEnabled = 1;
      g_sysCfg.perfAutoBypass     = 1;
      g_sysCfg.perfRecoverPct     = 60;
      g_sysCfg.perfAutoRecover    = 1;
      g_sysCfg.clkAuto            = 0;
      g_sysCfg.clkMhz441 = g_sysCfg.clkMhz48 = g_sysCfg.clkMhz96 = CLK_BOOT_MHZ;
      sanitizeSysCfg();
      for (int i = 0; i < 5; i++) {
        g_presets[i] = old.presets[i];
        g_presets[i].name[9] = '\0';
      }
      loaded = true;
      s_dspDirty = true;                       // tulis ulang dalam format baru
      s_lastKnobChangeMs = millis() - FLASH_SAVE_DELAY;
    }
  }

  if (loaded) {
    g_activeDap = g_presets[g_sysCfg.activePresetIdx].dap;
  } else {
    initDefaultPresets(g_sysCfg, g_presets);
    g_activeDap = g_presets[0].dap;
    saveAllToFlashNow();
  }

  publishDapConfigToCore1(g_activeDap, g_shared.sampleRateHz.load());
}

inline void processFlashAutoSave() {
  if (!s_dspDirty && !s_uiDirty) return;
  if ((millis() - s_lastKnobChangeMs) < FLASH_SAVE_DELAY) return;

  // Jangan pernah melakukan penghapusan/penulisan Flash saat USB Audio sedang aktif
  // agar eksekusi XIP Flash tidak menyebabkan putus-putus pada aliran 96 kHz
  if (g_shared.streamActive.load()) {
    return;
  }

  saveAllToFlashNow();
}
