// src/config.h
#pragma once
#include <Arduino.h>

// Bersihkan makro C11 <stdatomic.h> dari Pico SDK agar tidak membajak std::memory_order_* di C++
#ifdef memory_order_relaxed
#undef memory_order_relaxed
#endif
#ifdef memory_order_consume
#undef memory_order_consume
#endif
#ifdef memory_order_acquire
#undef memory_order_acquire
#endif
#ifdef memory_order_release
#undef memory_order_release
#endif
#ifdef memory_order_acq_rel
#undef memory_order_acq_rel
#endif
#ifdef memory_order_seq_cst
#undef memory_order_seq_cst
#endif

#include <atomic>
#include <stdint.h>
#include <stdio.h>

// ============================================================================
// IDENTITAS USB & PIN MAPPING RP2040
// ============================================================================
#define USB_PRODUCT_NAME   "KNIGHT-PCM 5102A AUDIO PICO"
#define USB_MANUFACTURER   "KNIGHT AUDIO LAB"
#define FW_VERSION         "0.4.5"

// Auto Clock (v0.4.5). Batas atas 266 MHz: clock flash QSPI = clk_sys / 2, spesifikasi flash 133 MHz.
#define CLK_BOOT_MHZ       ((uint16_t)(F_CPU / 1000000UL))
#define CLK_MIN_MHZ        100
#define CLK_MAX_MHZ        266

// Watchdog (ms). 0 = nonaktif. Reset otomatis bila Core 0/1 macet selama ini.
#define KNIGHT_WATCHDOG_MS 5000
#define USB_VID_DEFAULT    0x2E8A
#define USB_PID_DEFAULT    0x5102

// I2S PCM5102A (LRCK otomatis berada di PIN_I2S_BCK + 1)
#define PIN_I2S_DIN        9
#define PIN_I2S_BCK        10
#define PIN_I2S_LRCK       11

// Output Audio PWM Bawaan Pico (GP18 = L, GP19 = R)
#define PIN_PWM_AUDIO      18

// I2C0 OLED SSD1306 (128x64)
#define PIN_OLED_SDA       4
#define PIN_OLED_SCL       5
#define OLED_I2C_ADDR      0x3C
#define OLED_WIDTH         128
#define OLED_HEIGHT        64

// Konstanta DSP, Timing UI & Flash (ms)
#define EQ_BAND_COUNT      10
#define BOOT_SPLASH_MS     1500
#define AUTO_DIM_MS        10000
#define AUTO_SLEEP_MS      15000
#define VOL_OVERLAY_MS     2500
#define FLASH_SAVE_DELAY   3000

// ============================================================================
// LOGO BITMAP 128x48 (768 BYTE) - KNIGHT EDITION
// ============================================================================
static const unsigned char knight_logo[768] PROGMEM = {
	0x3f, 0xfe, 0xfe, 0x7c, 0x72, 0x6f, 0xff, 0xff, 0x7f, 0xff, 0xff, 0xbf, 0xcf, 0xff, 0xa3, 0xff, 
	0x3f, 0xfc, 0xfe, 0x76, 0x64, 0x2f, 0xff, 0xff, 0x3f, 0xff, 0xdf, 0xdf, 0xef, 0xff, 0x93, 0xff, 
	0x3f, 0xfc, 0xfe, 0x7f, 0xec, 0xbf, 0xff, 0xfe, 0x7f, 0xff, 0xc7, 0xdb, 0xef, 0xff, 0xc1, 0xff, 
	0x3f, 0xfc, 0xfe, 0x79, 0x59, 0x7f, 0xff, 0xf0, 0xff, 0xff, 0xef, 0xd9, 0xe7, 0xff, 0xe0, 0xff, 
	0x1f, 0xfd, 0xfe, 0xfe, 0x92, 0xff, 0xff, 0x86, 0xff, 0xff, 0xef, 0xdc, 0xf7, 0xff, 0xf0, 0xff, 
	0x1f, 0xf9, 0xfc, 0xff, 0xa5, 0xff, 0xfc, 0x3c, 0xff, 0xff, 0xdf, 0xde, 0x37, 0xff, 0xf0, 0x7f, 
	0x9f, 0xf9, 0xfc, 0xff, 0x4f, 0xdf, 0xff, 0xfc, 0xff, 0xff, 0xdf, 0xdf, 0x83, 0xff, 0xf8, 0x7f, 
	0x9f, 0xf9, 0xfc, 0xfe, 0x57, 0xbf, 0xff, 0xfc, 0xff, 0xff, 0xbf, 0xbf, 0xf3, 0xff, 0xfc, 0xbf, 
	0x9f, 0xf9, 0xbc, 0xbe, 0x97, 0x7f, 0xff, 0xf8, 0xff, 0xff, 0x7f, 0xbf, 0xf3, 0xff, 0xfc, 0x8f, 
	0x9f, 0xf9, 0x78, 0x5c, 0x2e, 0xff, 0xff, 0xf8, 0xff, 0xfe, 0xff, 0x7f, 0xf1, 0xff, 0xfe, 0xe3, 
	0x9f, 0xf9, 0xb3, 0x6d, 0x3e, 0xff, 0xff, 0xf6, 0xff, 0xfc, 0xfc, 0x7f, 0xf5, 0xff, 0xfe, 0x7c, 
	0x9f, 0xfb, 0xa7, 0x3a, 0x5d, 0xff, 0xff, 0xe6, 0xff, 0xff, 0x03, 0xff, 0xf4, 0xff, 0xff, 0x3c, 
	0x9f, 0xfb, 0xcb, 0x3a, 0x7b, 0xff, 0xff, 0xee, 0x7f, 0xff, 0xff, 0xff, 0xf6, 0x7f, 0xff, 0x99, 
	0x9f, 0xf3, 0x97, 0x30, 0xb7, 0xff, 0xff, 0xdf, 0x7f, 0xff, 0xff, 0xff, 0xe7, 0x7f, 0xff, 0xc3, 
	0x9f, 0xf3, 0x0e, 0x34, 0x6f, 0xff, 0xff, 0x90, 0x3f, 0xff, 0xff, 0xe5, 0xef, 0x3f, 0xff, 0xe3, 
	0x9f, 0xf8, 0x67, 0x81, 0xcf, 0xff, 0xff, 0x7f, 0xbf, 0xff, 0xff, 0xff, 0xef, 0x9f, 0xff, 0xf1, 
	0x9f, 0xf1, 0xfb, 0xe1, 0x9f, 0xff, 0xf6, 0x01, 0xdf, 0xff, 0xff, 0xff, 0x00, 0x0f, 0xff, 0xf8, 
	0x9f, 0xe7, 0xfd, 0xb8, 0x7f, 0xfc, 0x00, 0x00, 0x2f, 0xff, 0xfb, 0xe0, 0x00, 0x03, 0xff, 0xfe, 
	0x9f, 0xe7, 0xfc, 0xe8, 0xff, 0xf0, 0x00, 0x00, 0x33, 0xff, 0xfb, 0xc0, 0x00, 0x00, 0xff, 0xff, 
	0x9f, 0xf3, 0xfc, 0xa3, 0xff, 0xf0, 0x00, 0x00, 0x19, 0xff, 0xf7, 0xc0, 0x00, 0x04, 0x1f, 0xfe, 
	0x9f, 0xf0, 0xf9, 0x61, 0xff, 0xf0, 0x1f, 0xff, 0x7c, 0xff, 0xf7, 0xdf, 0x3f, 0xfc, 0x80, 0x00, 
	0x9f, 0xf4, 0x73, 0x80, 0x7f, 0xfc, 0x3f, 0xff, 0xff, 0x3f, 0xe7, 0xff, 0x7f, 0xfc, 0xd8, 0x07, 
	0x9f, 0xe7, 0x0d, 0x1a, 0x1f, 0xf8, 0xff, 0x03, 0xff, 0x87, 0xcf, 0xfe, 0x03, 0xfc, 0xd3, 0x3f, 
	0x9f, 0xe7, 0x9f, 0x05, 0x80, 0x03, 0xf8, 0x38, 0xff, 0xe1, 0xcf, 0xf8, 0x60, 0xfc, 0x99, 0x3f, 
	0x9f, 0xe5, 0xcf, 0x4e, 0x50, 0x1f, 0xf1, 0xfc, 0x3f, 0xfc, 0x1f, 0xf3, 0xf0, 0x7c, 0xe1, 0x3f, 
	0x9f, 0xef, 0x8e, 0x4f, 0x7d, 0xff, 0xe7, 0xfc, 0x1f, 0xff, 0xbf, 0x87, 0xf0, 0x3c, 0xfd, 0x3f, 
	0x9f, 0xcf, 0x44, 0xcf, 0x85, 0xff, 0xcf, 0xfc, 0x1f, 0xff, 0x38, 0x0f, 0xe0, 0x3c, 0xff, 0x3f, 
	0x9f, 0xce, 0x04, 0xcf, 0xe5, 0xff, 0x9f, 0xf8, 0x0f, 0xff, 0x03, 0xdf, 0xe0, 0x1c, 0xff, 0xbf, 
	0x9f, 0xde, 0x81, 0xcf, 0xfd, 0xff, 0x9f, 0xf8, 0x0f, 0xff, 0xff, 0x9f, 0xe0, 0x1c, 0xff, 0x9f, 
	0x9f, 0x9c, 0x39, 0xef, 0xfd, 0xff, 0xbf, 0xf0, 0x0f, 0xff, 0xff, 0xbf, 0xc0, 0x1c, 0x7f, 0x9f, 
	0x9f, 0xbd, 0x01, 0xef, 0xfc, 0xff, 0x1f, 0xe0, 0x0f, 0xff, 0xff, 0x3f, 0xc0, 0x1c, 0xff, 0x9f, 
	0x9f, 0x39, 0x45, 0xef, 0xfc, 0xff, 0x0f, 0xd8, 0x0f, 0xff, 0xff, 0x1f, 0xfc, 0x1c, 0x7f, 0x9f, 
	0x9f, 0x3a, 0x7d, 0xef, 0xfe, 0xff, 0x07, 0xbf, 0x1f, 0xff, 0xff, 0x3f, 0xff, 0x38, 0xff, 0xdf, 
	0x9e, 0x72, 0x55, 0xef, 0xfe, 0xff, 0x1f, 0xef, 0x9f, 0xff, 0xff, 0x6f, 0xff, 0x38, 0x7f, 0xcf, 
	0x9e, 0x70, 0x44, 0xef, 0xfe, 0xff, 0x3c, 0x7f, 0x9f, 0xff, 0xff, 0x3a, 0x7d, 0x39, 0x7f, 0xcf, 
	0x9e, 0xf0, 0xbc, 0xef, 0xfe, 0x7f, 0x3b, 0xef, 0x3f, 0xff, 0xff, 0x2f, 0xfe, 0x79, 0xff, 0xef, 
	0x9c, 0xf4, 0xbc, 0xef, 0xfe, 0x7f, 0x95, 0xbf, 0x7f, 0xff, 0xff, 0x3d, 0xbe, 0x78, 0x7f, 0xe7, 
	0x1c, 0xe0, 0xbc, 0xe7, 0xff, 0x7f, 0x8f, 0xfe, 0xff, 0xff, 0xff, 0x9f, 0x7c, 0xf8, 0xbd, 0xe7, 
	0x1c, 0xe0, 0xfc, 0xa7, 0xff, 0x7f, 0xc7, 0xf9, 0xff, 0xff, 0xff, 0x87, 0xf1, 0xfc, 0xbc, 0xf3, 
	0x3c, 0xe0, 0x7c, 0xa7, 0xff, 0x7f, 0xf0, 0x03, 0xfe, 0x00, 0x0f, 0xe0, 0x07, 0xfc, 0xfe, 0xf9, 
	0x3c, 0x21, 0xfc, 0xa7, 0xff, 0x3f, 0xfc, 0x0f, 0xfc, 0x00, 0x07, 0xf8, 0x1f, 0xfc, 0xfe, 0x18, 
	0x00, 0x21, 0xfc, 0xa7, 0xff, 0xbf, 0xff, 0xff, 0xf8, 0x00, 0x03, 0xff, 0xff, 0xfc, 0xbe, 0x00, 
	0x00, 0x61, 0xfc, 0xef, 0xff, 0xbf, 0xff, 0xff, 0xf8, 0x00, 0x13, 0xff, 0xff, 0xfc, 0xbe, 0x60, 
	0xc2, 0x61, 0xfc, 0xef, 0xff, 0x9f, 0xff, 0xff, 0xfb, 0x00, 0x03, 0xff, 0xff, 0xfc, 0xbe, 0x7f, 
	0x0e, 0x23, 0xfc, 0xef, 0xff, 0xcf, 0xff, 0xff, 0xf3, 0xc0, 0x03, 0xff, 0xff, 0xfc, 0xbe, 0x7f, 
	0x3f, 0x03, 0xfc, 0xef, 0xff, 0xcf, 0xff, 0xff, 0xf3, 0xf0, 0x03, 0xff, 0xff, 0xfc, 0xbe, 0x7f, 
	0x3f, 0x83, 0xfc, 0xef, 0xff, 0xe7, 0xff, 0xff, 0xf7, 0xf8, 0x07, 0xff, 0xff, 0xfc, 0xbe, 0x7f, 
	0x3f, 0xe7, 0xfc, 0xef, 0xff, 0xf3, 0xff, 0xff, 0xe7, 0xfc, 0x07, 0xff, 0xff, 0xf9, 0xbe, 0x7f
};

// ============================================================================
// ENUMERASI MODE & STRUKTUR KONFIGURASI (10-BAND EQ EDITION)
// ============================================================================
enum DacOutputMode : uint8_t {
  DAC_OUT_PCM_I2S  = 0,
  DAC_OUT_PICO_PWM = 1
};

enum LimiterMode : uint8_t {
  LIM_MODE_OFF  = 0,
  LIM_MODE_SOFT = 1,
  LIM_MODE_HARD = 2
};

enum ScreenPowerMode : uint8_t {
  SCR_NORMAL  = 0,
  SCR_MEREDUP = 1,
  SCR_SLEEP   = 2,
  SCR_OFF     = 3   // Panel OLED dimatikan total & tetap mati (audio tidak terpengaruh)
};

// Alasan Automatic Performance Protection (nilai disimpan di RAM saja, bukan di Flash)
enum PerfReason : uint8_t {
  PERF_REASON_NONE     = 0,
  PERF_REASON_DSP_LOAD = 1,   // waktu proses DSP mendekati/melebihi batas waktu frame audio
  PERF_REASON_LATE     = 2,   // banyak frame DSP selesai melewati batas waktu
  PERF_REASON_RING     = 3,   // ring buffer USB penuh terus-menerus (konsumen tidak sanggup)
  PERF_REASON_UNDERRUN = 4,   // buffer kosong berulang (kemungkinan penyebab di sisi USB/Core 0)
  PERF_REASON_MANUAL   = 5
};

enum PerfState : uint8_t {
  PERF_STATE_OFF    = 0,      // proteksi dimatikan pengguna
  PERF_STATE_NORMAL = 1,
  PERF_STATE_WARN   = 2,
  PERF_STATE_ACTIVE = 3       // DSP di-bypass otomatis
};

struct DapConfig {
  bool     eqEnabled;
  int16_t  eqGain01dB[EQ_BAND_COUNT]; // 31, 62, 125, 250, 500, 1k, 2k, 4k, 8k, 16k (-120..+120)

  bool     limiterEnabled;
  uint8_t  limiterMode;               // LimiterMode: 0=OFF, 1=SOFT, 2=HARD
  int16_t  limiterThresh01dB;         // -240..0 (-24.0..0.0 dB)
  uint16_t limiterAttackMs;           // RESERVED: limiter memakai attack instan (tanpa lookahead, 0 latensi);
                                      // field dipertahankan hanya agar layout Flash/preset tidak berubah
  uint16_t limiterReleaseMs;          // 10..500 ms

  bool     crossfeedEnabled;
  uint8_t  crossfeedLevelPct;         // 10..100 %

  bool     balanceEnabled;
  int16_t  balance01dB;               // -60..+60 (-6.0..+6.0 dB)

  bool     preampEnabled;
  int16_t  preamp01dB;                // -240..+240 (-24.0..+24.0 dB)

  bool     nightEnabled;
  uint8_t  nightIntensityPct;         // 10..100 %

  bool     bitPerfectBypass;

  bool     softFadeEnabled;
  uint16_t softFadeMs;                // 10..200 ms
};

// Koefisien Biquad Q28 (BIQUAD_SHIFT = 28 di dsp_audio.h): nilai 1.0 = 2^28, rentang int32 = +/-8.0.
// State filter disimpan int64 sehingga tidak ada pemotongan bit di jalur umpan balik.
struct BiquadCoefsQ28 {
  int32_t b0;
  int32_t b1;
  int32_t b2;
  int32_t a1;
  int32_t a2;
  bool    active;
};


struct DspPreparedParams {
  uint32_t       sampleRate;
  DapConfig      cfg;
  BiquadCoefsQ28 eqCoefs[EQ_BAND_COUNT];
  BiquadCoefsQ28 cfLpCoefs;

  int32_t        preampQ16;
  int32_t        balLeftQ16;
  int32_t        balRightQ16;
  int32_t        crossfeedMixQ16;
  int32_t        crossfeedDirectQ16;

  int32_t        limThreshQ27;
  uint32_t       limReleaseCoefQ16;

  uint32_t       nightAtkQ16;
  uint32_t       nightRelQ16;
  int32_t        fadeStepQ16;
};

struct SystemConfig {
  bool     vuMeterEnabled;
  uint8_t  screenMode;          // ScreenPowerMode
  uint8_t  brightnessPct;       // 10..100
  bool     rotate180;
  uint8_t  activePresetIdx;     // 0..4 (P1..P5)
  uint8_t  dacOutputMode;       // DacOutputMode: 0=PCM I2S, 1=PICO PWM
  uint16_t vuSensitivityPct;    // 50..400 % (default 100%)
  uint16_t bootLogoMs;          // 0..5000 ms (default 1500 ms)
  // --- Ditambahkan pada FLASH_STRUCT_VER 4 (WAJIB tetap di akhir struct) ---
  uint8_t  perfProtectEnabled;  // Automatic Performance Protection: 0=OFF, 1=ON (default ON)
  uint8_t  perfAutoBypass;      // Automatic DSP Bypass: 0=OFF (hanya memantau), 1=ON (default ON)
  // --- Ditambahkan pada FLASH_STRUCT_VER 5 (v0.4.5; WAJIB tetap di akhir struct) ---
  uint8_t  perfRecoverPct;      // 10..90: kembali dari bypass ke DSP bila beban DSP terukur di bawah nilai ini (default 60)
  uint8_t  perfAutoRecover;     // 1=ON: kembali otomatis dari bypass (default); 0=OFF: hanya manual (tombol COBA SEKARANG)
  uint8_t  clkAuto;             // Auto Clock: 0=OFF (clock tetap seperti build), 1=ON (default OFF)
  uint16_t clkMhz441;           // MHz untuk 44,1 kHz (CLK_MIN_MHZ..CLK_MAX_MHZ)
  uint16_t clkMhz48;            // MHz untuk 48 kHz
  uint16_t clkMhz96;            // MHz untuk 96 kHz
};

// Layout FLASH_STRUCT_VER 4, dipakai hanya untuk migrasi.
struct SystemConfigV4 {
  bool     vuMeterEnabled;
  uint8_t  screenMode;
  uint8_t  brightnessPct;
  bool     rotate180;
  uint8_t  activePresetIdx;
  uint8_t  dacOutputMode;
  uint16_t vuSensitivityPct;
  uint16_t bootLogoMs;
  uint8_t  perfProtectEnabled;
  uint8_t  perfAutoBypass;
};

// Layout lama (FLASH_STRUCT_VER 3), dipakai hanya untuk migrasi agar preset pengguna tidak hilang.
struct SystemConfigV3 {
  bool     vuMeterEnabled;
  uint8_t  screenMode;
  uint8_t  brightnessPct;
  bool     rotate180;
  uint8_t  activePresetIdx;
  uint8_t  dacOutputMode;
  uint16_t vuSensitivityPct;
  uint16_t bootLogoMs;
};

struct PresetSlot {
  char      name[10];
  DapConfig dap;
};

struct FlashImage {
  uint32_t     magic;
  uint16_t     version;
  SystemConfig sys;
  PresetSlot   presets[5];
  uint32_t     crc32;
};

struct FlashImageV4 {
  uint32_t       magic;
  uint16_t       version;
  SystemConfigV4 sys;
  PresetSlot     presets[5];
  uint32_t       crc32;
};

struct FlashImageV3 {
  uint32_t       magic;
  uint16_t       version;
  SystemConfigV3 sys;
  PresetSlot     presets[5];
  uint32_t       crc32;
};

// ============================================================================
// LOCK-FREE ATOMIC BRIDGE ANTARA CORE 0 (UI/WEBUSB/CDC) <-> CORE 1 (AUDIO/DSP)
// ============================================================================
struct SharedAudioState {
  std::atomic<uint32_t> cfgSeq{0};

  std::atomic<uint32_t> sampleRateHz{48000};
  std::atomic<uint32_t> bitDepth{24};
  std::atomic<bool>     streamActive{false};
  std::atomic<bool>     hostMuted{false};
  std::atomic<int32_t>  hostVol01dB{0};
  std::atomic<uint8_t>  hostVolPct{100};
  std::atomic<uint32_t> volEventSeq{0};

  std::atomic<bool>     recalcDspReq{false};

  std::atomic<uint32_t> vuLeftMilli{0};
  std::atomic<uint32_t> vuRightMilli{0};
  std::atomic<uint32_t> limiterGr01dB{0};

  std::atomic<bool>     flashSyncMute{false};   // Core 0 -> Core 1: minta hening sebelum tulis Flash
  std::atomic<bool>     flashMuteAck{false};    // Core 1 -> Core 0: output sudah hening (handshake)
  std::atomic<bool>     core1Ready{false};      // Core 1 selesai init mesin DSP

  std::atomic<uint8_t>  dacOutputMode{DAC_OUT_PCM_I2S};
  std::atomic<bool>     pcmTestTone{false};

  // ---- Automatic Performance Protection ----
  // Core 0 -> Core 1
  std::atomic<bool>     protBypass{false};      // minta jalur DSP dilewati (crossfade di Core 1)
  std::atomic<bool>     probeWanted{false};     // saat bypass: ukur biaya DSP dengan sampling 1/16 frame
  // Core 1 -> Core 0 (satu penulis per variabel, hanya load/store biasa)
  std::atomic<uint32_t> perfWindowSeq{0};       // naik setiap jendela ukur selesai (1024 sampel ukur)
  std::atomic<uint32_t> perfLoadPermille{0};    // rata-rata waktu proses DSP / durasi 1 frame audio (permil)
  std::atomic<uint32_t> perfPeakPermille{0};    // frame terlambat terburuk dalam jendela (permil)
  std::atomic<bool>     perfFromProbe{false};   // true = angka berasal dari probe (DSP sedang di-bypass)
  std::atomic<uint32_t> perfLateFrames{0};      // kumulatif: frame DSP yang selesai > 1 periode frame
  std::atomic<uint32_t> perfUnderruns{0};       // kumulatif: episode ring kosong saat streaming
  std::atomic<uint32_t> perfRingMaxPermille{0}; // okupansi ring maksimum pada jendela terakhir (permil)
  std::atomic<uint32_t> core1Beat{0};            // detak Core 1 (naik tiap 1024 frame) untuk watchdog
  std::atomic<uint16_t> clkActualMhz{(uint16_t)(F_CPU / 1000000UL)}; // clock sistem yang sedang berjalan (MHz)
  std::atomic<bool>     dspBypassActive{false}; // true bila jalur DSP benar-benar sedang dilewati (efektif)
};

extern SharedAudioState  g_shared;
extern SystemConfig      g_sysCfg;
extern DapConfig         g_activeDap;
extern PresetSlot        g_presets[5];
extern DspPreparedParams g_dspStagingCopy;

inline DapConfig makeBaseDapConfig() {
  DapConfig base = {};
  base.eqEnabled          = false;
  for (int i = 0; i < EQ_BAND_COUNT; i++) {
    base.eqGain01dB[i] = 0;
  }
  base.limiterEnabled     = true;
  base.limiterMode        = LIM_MODE_SOFT;
  base.limiterThresh01dB  = -10;
  base.limiterAttackMs    = 2;
  base.limiterReleaseMs   = 120;
  base.crossfeedEnabled   = false;
  base.crossfeedLevelPct  = 35;
  base.balanceEnabled     = false;
  base.balance01dB        = 0;
  base.preampEnabled      = false;
  base.preamp01dB         = 0;
  base.nightEnabled       = false;
  base.nightIntensityPct  = 50;
  base.bitPerfectBypass   = false;
  base.softFadeEnabled    = true;
  base.softFadeMs         = 40;
  return base;
}

inline void initSingleDefaultPreset(uint8_t idx, PresetSlot& slot) {
  DapConfig base = makeBaseDapConfig();
  switch (idx) {
    case 0:
      snprintf(slot.name, 10, "P1:FLAT");
      slot.dap = base;
      break;
    case 1:
      snprintf(slot.name, 10, "P2:BASS");
      slot.dap = base;
      slot.dap.eqEnabled      = true;
      slot.dap.eqGain01dB[0]  = 55;  // 31 Hz  +5.5 dB
      slot.dap.eqGain01dB[1]  = 45;  // 62 Hz  +4.5 dB
      slot.dap.eqGain01dB[2]  = 20;  // 125 Hz +2.0 dB
      slot.dap.preampEnabled  = true;
      slot.dap.preamp01dB     = -55;
      break;
    case 2:
      snprintf(slot.name, 10, "P3:VOCAL");
      slot.dap = base;
      slot.dap.eqEnabled        = true;
      slot.dap.eqGain01dB[0]    = -20; // 31 Hz  -2.0 dB
      slot.dap.eqGain01dB[1]    = -15; // 62 Hz  -1.5 dB
      slot.dap.eqGain01dB[5]    = 25;  // 1 kHz  +2.5 dB
      slot.dap.eqGain01dB[6]    = 35;  // 2 kHz  +3.5 dB
      slot.dap.eqGain01dB[7]    = 25;  // 4 kHz  +2.5 dB
      slot.dap.crossfeedEnabled = true;
      break;
    case 3:
      snprintf(slot.name, 10, "P4:GAMING");
      slot.dap = base;
      slot.dap.nightEnabled      = true;
      slot.dap.nightIntensityPct = 70;
      slot.dap.crossfeedEnabled  = true;
      slot.dap.crossfeedLevelPct = 25;
      slot.dap.eqEnabled         = true;
      slot.dap.eqGain01dB[6]     = 25;  // 2 kHz  +2.5 dB
      slot.dap.eqGain01dB[7]     = 40;  // 4 kHz  +4.0 dB
      slot.dap.eqGain01dB[8]     = 30;  // 8 kHz  +3.0 dB
      break;
    default:
      snprintf(slot.name, 10, "P5:CUSTOM");
      slot.dap = base;
      break;
  }
}

inline void initDefaultPresets(SystemConfig& sys, PresetSlot presets[5]) {
  sys.vuMeterEnabled   = true;
  sys.screenMode       = SCR_NORMAL;
  sys.brightnessPct    = 80;
  sys.rotate180        = false;
  sys.activePresetIdx  = 0;
  sys.dacOutputMode    = DAC_OUT_PCM_I2S;
  sys.vuSensitivityPct = 100;
  sys.bootLogoMs       = BOOT_SPLASH_MS;
  sys.perfProtectEnabled = 1;
  sys.perfAutoBypass     = 1;
  sys.perfRecoverPct     = 60;
  sys.perfAutoRecover    = 1;
  sys.clkAuto            = 0;
  sys.clkMhz441          = CLK_BOOT_MHZ;
  sys.clkMhz48           = CLK_BOOT_MHZ;
  sys.clkMhz96           = CLK_BOOT_MHZ;

  for (uint8_t i = 0; i < 5; i++) {
    initSingleDefaultPreset(i, presets[i]);
  }
}
