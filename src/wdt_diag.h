// src/wdt_diag.h
// Diagnosis hang (v0.4.6-dev): watchdog hardware + "breadcrumb" tahap terakhir yang selamat dari reset watchdog.
//  * Bila Core 0 atau Core 1 macet > KNIGHT_WATCHDOG_MS, Pico reset sendiri (USB tersambung ulang, musik bisa lanjut).
//  * Tahap terakhir yang sedang dijalankan disimpan di scratch[0] watchdog; setelah reset, perintah STATUS menampilkannya.
//    Tahap: 1=kuras USB 2=serial/web 3=proteksi 4=daya layar 5=flash 6=siklus layar 66=kuras USB setelah layar
//           61=menggambar 62=hash frame 63=KIRIM I2C layar (display) 64=selesai kirim
//           99=Core1 macet  101=DISPLAYON 102=DISPLAYOFF(OFF) 103=charge pump(SLEEP) 104=DISPLAYOFF(SLEEP)
//           105=kecerahan 110/111=pemulihan bus I2C
#pragma once
#include <Arduino.h>
#include <hardware/watchdog.h>
#include "config.h"

static uint32_t g_resetCrumb = 0;
static bool     g_resetByWdt = false;

static bool g_crumbFreeze = false;      // true: tahap 99 dikunci agar tidak tertimpa loop Core 0
static inline void dbgCrumb(uint32_t id) { if (!g_crumbFreeze) watchdog_hw->scratch[0] = id; }

static inline void dbgBootCapture() {
  g_resetByWdt = watchdog_caused_reboot();
  g_resetCrumb = watchdog_hw->scratch[0];
  watchdog_hw->scratch[0] = 0;
}

// Core 0, tiap siklus loop(): beri makan watchdog selama Core 1 masih berdetak
static inline void dbgWatchdogTick(uint32_t now) {
#if KNIGHT_WATCHDOG_MS > 0
  static bool     init = false;
  static uint32_t lastBeat = 0, lastBeatMs = 0;
  if (!init) { init = true; lastBeatMs = now; }
  const uint32_t b = g_shared.core1Beat.load(std::memory_order_relaxed);
  if (b != lastBeat) { lastBeat = b; lastBeatMs = now; }
  if ((uint32_t)(now - lastBeatMs) < 3000U) watchdog_update();
  else { g_crumbFreeze = true; watchdog_hw->scratch[0] = 99; }   // Core 1 macet: berhenti memberi makan, watchdog mereset
#endif
}
