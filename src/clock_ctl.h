// src/clock_ctl.h
// Auto Clock (v0.4.5): clock CPU mengikuti sample rate (44,1 / 48 / 96 kHz), default OFF.
//
// Aturan keselamatan:
//  * Hanya MENAIKKAN tegangan inti (vreg) saat clock dinaikkan; tidak pernah menurunkannya.
//  * Batas clock CLK_MIN_MHZ..CLK_MAX_MHZ (100..266 MHz), nilai harus dapat dihasilkan PLL.
//  * Clock hanya diganti saat sample rate berganti, stream berhenti, atau stream belum "primed".
//  * Boot selalu memakai clock dari build (platformio.ini); Auto Clock OFF mengembalikan clock itu.
#pragma once
#include <Arduino.h>
#include <pico/stdlib.h>
#include <hardware/clocks.h>
#include <hardware/vreg.h>
#include "config.h"

static inline uint16_t clkClampMhz(int32_t mhz) {
  if (mhz < CLK_MIN_MHZ) return CLK_MIN_MHZ;
  if (mhz > CLK_MAX_MHZ) return CLK_MAX_MHZ;
  return (uint16_t)mhz;
}

// true bila PLL dapat menghasilkan persis nilai MHz ini
static inline bool clkIsValidMhz(int32_t mhz) {
  if (mhz < CLK_MIN_MHZ || mhz > CLK_MAX_MHZ) return false;
  uint vco, pd1, pd2;
  return check_sys_clock_khz((uint32_t)mhz * 1000U, &vco, &pd1, &pd2);
}

static inline uint16_t clkForRate(uint32_t sr) {
  if (sr >= 88000U) return clkClampMhz(g_sysCfg.clkMhz96);
  if (sr >= 46000U) return clkClampMhz(g_sysCfg.clkMhz48);
  return clkClampMhz(g_sysCfg.clkMhz441);
}

static inline enum vreg_voltage clkVregFor(uint16_t mhz) {
  if (mhz > 250) return VREG_VOLTAGE_1_25;
  if (mhz > 200) return VREG_VOLTAGE_1_20;
  return VREG_VOLTAGE_1_15;
}

// Terapkan clock baru. Mengembalikan true bila clock benar-benar berubah.
static inline bool clkApplyMhz(uint16_t mhz) {
  mhz = clkClampMhz(mhz);
  const uint16_t cur = (uint16_t)(clock_get_hz(clk_sys) / 1000000UL);
  if (mhz == cur || !clkIsValidMhz(mhz)) return false;
  if (mhz > cur) {                       // naik: tegangan dulu, lalu clock
    vreg_set_voltage(clkVregFor(mhz));
    busy_wait_us_32(2000);
  }
  return set_sys_clock_khz((uint32_t)mhz * 1000U, false);
}

// Dipanggil dari Core 1. allowNow=false: hanya hitung, jangan ganti clock sekarang.
static inline bool clkCore1Sync(uint32_t sr, bool allowNow) {
  static uint16_t applied = CLK_BOOT_MHZ;
  const uint16_t want = g_sysCfg.clkAuto ? clkForRate(sr) : CLK_BOOT_MHZ;
  if (want == applied || !allowNow) return false;
  applied = want;                        // satu percobaan per target (tidak mengulang bila gagal)
  const bool changed = clkApplyMhz(want);
  g_shared.clkActualMhz.store((uint16_t)(clock_get_hz(clk_sys) / 1000000UL));
  return changed;
}
