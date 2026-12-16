// src/perf_protect.h
// Automatic Performance Protection untuk RP2040.
//
// Pembagian kerja (tidak ada mutex, tidak ada alokasi memori, tidak ada kerja LCD di jalur audio):
//   * Core 1 (PerfMeter)  : hanya MENGUKUR waktu proses DSP per frame dengan timer hardware 1 MHz,
//                           lalu menerbitkan hasil per jendela 1024 sampel lewat atomic (satu penulis).
//   * Core 0 (PerfProtect): membaca hasil ukur, menerapkan ambang + hysteresis + waktu konfirmasi,
//                           lalu meminta Core 1 mem-bypass DSP lewat g_shared.protBypass.
//
// Yang DIUKUR (nyata, bukan perkiraan): waktu eksekusi DspEngine::processFrame() dibanding durasi satu
// frame audio (1/sample-rate). Angka ini disebut "DSP load", BUKAN persentase CPU total: RP2040 tidak
// punya counter siklus/CPU-usage hardware dan firmware ini tidak memalsukannya.
#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "config.h"

#if defined(PERF_HOST_TEST)
extern uint32_t g_hostNowUs;
#define PERF_NOW_US() (g_hostNowUs)
#else
#include <hardware/timer.h>
#define PERF_NOW_US() (timer_hw->timerawl)
#endif

// ---------------------------------------------------------------------------
// Parameter (satuan permil dari durasi satu frame audio, ms untuk waktu)
// ---------------------------------------------------------------------------
#define PERF_WINDOW_SAMPLES     1024U   // sampel ukur per jendela (10.7 ms @96k, 21 ms @48k bila DSP aktif)
#define PERF_PROBE_DIVIDER      16U     // saat bypass: 1 dari 16 frame diukur lewat instance probe

#define PERF_WARN_LOAD          750U    // >= 75 %  -> WARNING
#define PERF_TRIP_LOAD          900U    // >= 90 %  -> kandidat proteksi
#define PERF_RECOVER_LOAD       600U    // < 60 %   -> boleh kembali ke DSP (jarak 30 % = hysteresis)
#define PERF_TRIP_CONFIRM_MS    300U    // beban tinggi harus bertahan selama ini (abaikan lonjakan sesaat)
#define PERF_LATE_TRIP          24U     // frame terlambat per 500 ms
#define PERF_RING_HI_PERMILLE   850U    // okupansi ring >= 85 %
#define PERF_RING_CONFIRM_MS    1000U
#define PERF_UNDERRUN_TRIP      3U      // episode ring kosong per 2 detik
#define PERF_WARN_HOLD_MS       3000U   // WARNING tetap tampil sekian lama setelah indikator hilang
#define PERF_RECOVER_BASE_MS    8000U   // beban probe harus rendah terus-menerus selama ini
#define PERF_RECOVER_MAX_MS     120000U // batas backoff bila proteksi kembali aktif saat masa uji
#define PERF_PROBATION_MS       10000U  // masa uji setelah kembali ke DSP
#define PERF_STALE_MS           1500U   // tanpa jendela ukur baru selama ini -> pengukuran dianggap tidak valid

// ---------------------------------------------------------------------------
// CORE 1: pengukur (dipanggil dari loop1, tanpa pembagian 64-bit di jalur per-frame)
// ---------------------------------------------------------------------------
struct PerfMeter {
  uint32_t sumUs   = 0;
  uint32_t maxUs   = 0;
  uint32_t n       = 0;
  bool     probe   = false;

  inline void __not_in_flash_func(add)(uint32_t dtUs, uint32_t sr, bool fromProbe) {
    if (fromProbe != probe) {          // sumber berganti (DSP <-> probe): mulai jendela baru
      probe = fromProbe;
      sumUs = maxUs = n = 0;
    }
    if (dtUs > 20000U) dtUs = 20000U;  // 20000 * 96000 < 2^32
    sumUs += dtUs;
    if (dtUs > maxUs) maxUs = dtUs;
    // Terlambat = waktu proses melebihi satu periode frame (dt/1e6 > 1/sr). Hanya DSP nyata yang dihitung.
    if (!fromProbe && (dtUs * sr) > 1000000U) {
      g_shared.perfLateFrames.store(g_shared.perfLateFrames.load(std::memory_order_relaxed) + 1U,
                                    std::memory_order_relaxed);
    }
    if (++n >= PERF_WINDOW_SAMPLES) publish(sr);
  }

  // Dipanggil ~tiap 1024 frame dari loop1 (di luar bagian yang diukur)
  inline void __not_in_flash_func(publishRing)(uint32_t ringMaxFrames) {
    g_shared.perfRingMaxPermille.store((ringMaxFrames * 125U) >> 9, std::memory_order_relaxed); // *1000/4096
  }

private:
  inline void __not_in_flash_func(publish)(uint32_t sr) {
    // load(permil) = sum / (n * periode_us) * 1000 = sum * sr / (n * 1000)
    uint32_t load = (uint32_t)(((uint64_t)sumUs * sr) / ((uint64_t)n * 1000ULL));
    uint32_t peak = (uint32_t)(((uint64_t)maxUs * sr) / 1000ULL);
    g_shared.perfLoadPermille.store(load, std::memory_order_relaxed);
    g_shared.perfPeakPermille.store(peak, std::memory_order_relaxed);
    g_shared.perfFromProbe.store(probe, std::memory_order_relaxed);
    g_shared.perfWindowSeq.store(g_shared.perfWindowSeq.load(std::memory_order_relaxed) + 1U);
    sumUs = maxUs = n = 0;
  }
};

// ---------------------------------------------------------------------------
// CORE 0: pengambil keputusan
// ---------------------------------------------------------------------------
class PerfProtect {
public:
  PerfState  state  = PERF_STATE_NORMAL;
  PerfReason reason = PERF_REASON_NONE;     // penyebab proteksi aktif / peringatan terakhir

  uint32_t loadPermille = 0;                // jendela ukur terakhir
  uint32_t peakPermille = 0;
  uint32_t ringPermille = 0;
  bool     loadValid    = false;            // ada jendela ukur baru dalam PERF_STALE_MS
  bool     loadFromProbe = false;           // angka berasal dari probe (estimasi biaya DSP saat di-bypass)
  uint32_t tripCount    = 0;
  uint32_t recoverDelayMs = PERF_RECOVER_BASE_MS;

  void update(uint32_t now) {
    pullMeasurements(now);

    // ---- Proteksi dimatikan pengguna: kembalikan audio ke mode normal secara eksplisit ----
    if (!g_sysCfg.perfProtectEnabled) {
      if (state == PERF_STATE_ACTIVE) exitActive(now, false);
      state  = PERF_STATE_OFF;
      reason = PERF_REASON_NONE;
      clearEvidence();
      return;
    }
    if (state == PERF_STATE_OFF) {
      state = PERF_STATE_NORMAL;
      resyncCounters(now);
    }
    const bool autoBypass = (g_sysCfg.perfAutoBypass != 0);

    if (state == PERF_STATE_ACTIVE && !autoBypass) {   // Automatic DSP Bypass dimatikan pengguna
      exitActive(now, false);
    }

    if (!g_shared.streamActive.load()) {               // jeda stream: bukti lama tidak boleh menumpuk
      hiSince = ringSince = 0;
    }

    if (probationUntil != 0 && (int32_t)(now - probationUntil) >= 0) {
      probationUntil = 0;
      recoverDelayMs = PERF_RECOVER_BASE_MS;           // lolos masa uji: backoff direset
    }

    if (state == PERF_STATE_ACTIVE) {
      updateActive(now);
      return;
    }

    // ---- Evaluasi indikator saat DSP berjalan normal ----
    if (newWindow && !loadFromProbe) {
      if (loadPermille >= PERF_TRIP_LOAD) { if (!hiSince) hiSince = now; } else hiSince = 0;
      if (loadPermille >= PERF_WARN_LOAD) markWarn(now, PERF_REASON_DSP_LOAD);

      if (ringPermille >= PERF_RING_HI_PERMILLE && loadPermille >= 700U) { if (!ringSince) ringSince = now; }
      else ringSince = 0;
    }

    bool lateTrip = false, underrunTrip = false;
    if ((uint32_t)(now - lateBaseMs) >= 500U) {
      uint32_t late = g_shared.perfLateFrames.load();
      uint32_t d = late - lateBase;
      lateBase = late; lateBaseMs = now;
      if (d >= PERF_LATE_TRIP) lateTrip = true;
      if (d >= 1U) markWarn(now, PERF_REASON_LATE);
    }
    if ((uint32_t)(now - underBaseMs) >= 2000U) {
      uint32_t u = g_shared.perfUnderruns.load();
      uint32_t d = u - underBase;
      underBase = u; underBaseMs = now;
      if (d >= PERF_UNDERRUN_TRIP) {
        // Bypass DSP hanya membantu bila DSP memang berat; kalau tidak, underrun berasal dari sisi USB/Core 0.
        if (loadValid && !loadFromProbe && loadPermille >= 700U) underrunTrip = true;
        else markWarn(now, PERF_REASON_UNDERRUN);
      }
    }

    if (autoBypass && g_shared.streamActive.load()) {
      if (hiSince && (uint32_t)(now - hiSince) >= PERF_TRIP_CONFIRM_MS) { enterActive(now, PERF_REASON_DSP_LOAD); return; }
      if (lateTrip)                                                      { enterActive(now, PERF_REASON_LATE);     return; }
      if (ringSince && (uint32_t)(now - ringSince) >= PERF_RING_CONFIRM_MS) { enterActive(now, PERF_REASON_RING);  return; }
      if (underrunTrip)                                                  { enterActive(now, PERF_REASON_UNDERRUN); return; }
    }

    if (warnUntil != 0 && (int32_t)(warnUntil - now) > 0) {
      state = PERF_STATE_WARN;
    } else {
      warnUntil = 0;
      state  = PERF_STATE_NORMAL;
      reason = PERF_REASON_NONE;
    }
  }

  // Perintah pengguna "PROT RECOVER": kembalikan DSP ke normal sekarang (akan trip lagi bila masih berat)
  void forceRecover(uint32_t now) {
    if (state == PERF_STATE_ACTIVE) exitActive(now, true);
  }

  bool isActive() const { return state == PERF_STATE_ACTIVE; }

  const char* stateText() const {
    switch (state) {
      case PERF_STATE_OFF:    return "OFF";
      case PERF_STATE_NORMAL: return "NORMAL";
      case PERF_STATE_WARN:   return "WARNING";
      default:                return "PROTECTION ACTIVE";
    }
  }
  static const char* reasonText(PerfReason r) {
    switch (r) {
      case PERF_REASON_DSP_LOAD: return "DSP LOAD HIGH";
      case PERF_REASON_LATE:     return "LATE DSP FRAMES";
      case PERF_REASON_RING:     return "BUFFER FULL";
      case PERF_REASON_UNDERRUN: return "BUFFER UNDERRUN";
      case PERF_REASON_MANUAL:   return "MANUAL";
      default:                   return "NONE";
    }
  }
  const char* reasonText() const { return reasonText(reason); }

  // 0 = NORMAL, 1 = BIT-PERFECT (pilihan pengguna), 2 = BYPASS (proteksi)
  uint8_t dspMode() const {
    if (g_activeDap.bitPerfectBypass) return 1;
    return g_shared.dspBypassActive.load() ? 2 : 0;
  }
  const char* dspModeText() const {
    uint8_t m = dspMode();
    return (m == 1) ? "BIT-PERFECT" : (m == 2) ? "BYPASS (PROT)" : "NORMAL";
  }

private:
  uint32_t lastSeq = 0, lastWinMs = 0;
  bool     newWindow = false;

  uint32_t hiSince = 0, ringSince = 0, warnUntil = 0;
  uint32_t lateBase = 0, lateBaseMs = 0, underBase = 0, underBaseMs = 0;
  uint32_t activeSinceMs = 0, okSince = 0, probationUntil = 0;

  void pullMeasurements(uint32_t now) {
    uint32_t seq = g_shared.perfWindowSeq.load();
    newWindow = (seq != lastSeq);
    if (newWindow) {
      lastSeq       = seq;
      lastWinMs     = now ? now : 1U;
      loadPermille  = g_shared.perfLoadPermille.load();
      peakPermille  = g_shared.perfPeakPermille.load();
      loadFromProbe = g_shared.perfFromProbe.load();
    }
    ringPermille = g_shared.perfRingMaxPermille.load();
    loadValid    = (lastWinMs != 0) && ((uint32_t)(now - lastWinMs) < PERF_STALE_MS);
  }

  void markWarn(uint32_t now, PerfReason r) {
    warnUntil = now + PERF_WARN_HOLD_MS;
    reason    = r;
  }

  void clearEvidence() {
    hiSince = ringSince = warnUntil = okSince = 0;
  }

  void resyncCounters(uint32_t now) {
    lateBase  = g_shared.perfLateFrames.load();  lateBaseMs  = now;
    underBase = g_shared.perfUnderruns.load();   underBaseMs = now;
    clearEvidence();
  }

  void enterActive(uint32_t now, PerfReason r) {
    if (probationUntil != 0 && (int32_t)(probationUntil - now) > 0) {
      // Kembali bermasalah tepat setelah dicoba normal: perpanjang waktu tunggu (backoff ganda)
      recoverDelayMs = (recoverDelayMs * 2U > PERF_RECOVER_MAX_MS) ? PERF_RECOVER_MAX_MS : recoverDelayMs * 2U;
    }
    probationUntil = 0;
    tripCount++;
    reason        = r;
    state         = PERF_STATE_ACTIVE;
    activeSinceMs = now;
    clearEvidence();
    // Urutan: probe dulu, baru bypass; Core 1 melakukan crossfade ~8 ms (tanpa klik, tanpa reset USB).
    g_shared.probeWanted.store(true);
    g_shared.protBypass.store(true);
  }

  void exitActive(uint32_t now, bool startProbation) {
    g_shared.protBypass.store(false);
    g_shared.probeWanted.store(false);
    state  = PERF_STATE_NORMAL;
    reason = PERF_REASON_NONE;
    okSince = 0;
    resyncCounters(now);
    probationUntil = startProbation ? (now + PERF_PROBATION_MS) : 0;
  }

  // Ambang kembali ke DSP dari slider web (10..90 %). Dibatasi 5 % di bawah ambang trip agar tidak langsung trip lagi.
  uint32_t recoverLoad() const {
    uint32_t pct = g_sysCfg.perfRecoverPct;
    if (pct < 10U || pct > 90U) return PERF_RECOVER_LOAD;
    uint32_t v = pct * 10U;
    return (v > PERF_TRIP_LOAD - 50U) ? (PERF_TRIP_LOAD - 50U) : v;
  }

  void updateActive(uint32_t now) {
    // Pemulihan hanya berdasarkan biaya DSP yang DIUKUR lewat probe (bukan tebakan/timer buta).
    if (newWindow && loadFromProbe) {
      if (loadPermille < recoverLoad()) { if (!okSince) okSince = now; }
      else okSince = 0;
    }
    if (!loadValid) okSince = 0;          // tidak bisa memverifikasi (mis. stream berhenti): tetap bypass
    if (g_sysCfg.perfAutoRecover && okSince != 0 &&
        (uint32_t)(now - okSince) >= recoverDelayMs &&
        (uint32_t)(now - activeSinceMs) >= recoverDelayMs) {
      exitActive(now, true);
    }
  }
};

extern PerfProtect g_perf;
