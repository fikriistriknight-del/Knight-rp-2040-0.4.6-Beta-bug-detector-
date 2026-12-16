// src/KnightDAC.ino
#include <Arduino.h>
#include <I2S.h>
#include <PWMAudio.h>
#include "config.h"
#include "usb_audio_hid.h"
#include "dsp_audio.h"
#include "flash_storage.h"
#include "ui_display.h"
#include "perf_protect.h"
#include "clock_ctl.h"
#include "wdt_diag.h"
#include "serial_ctrl.h"

#ifndef PIN_PWM_AUDIO
#define PIN_PWM_AUDIO 18
#endif

// ============================================================================
// INSTANCE GLOBAL LINTAS-CORE
// ============================================================================
SharedAudioState  g_shared;
SystemConfig      g_sysCfg;
DapConfig         g_activeDap;
PresetSlot        g_presets[5];
DspPreparedParams g_dspStagingCopy;

AudioRingBuffer      g_audioRing;
Adafruit_USBD_UAC1   g_usbAudio;
Adafruit_USBD_WebUSB g_usbWeb;

static DisplayUi        g_ui;
static SerialController g_serialCtrl;
static DspEngine        g_dsp;
static DspEngine        g_dspProbe;   // hanya dipakai Core 1 saat DSP di-bypass: mengukur biaya DSP (output dibuang)
static PerfMeter        g_meter;
PerfProtect             g_perf;       // keputusan proteksi: hanya disentuh Core 0

// Dua Driver Audio: I2S (PCM5102A: GP9/10/11) & PWM (Pico Bawaan: GP18/19)
static I2S      g_i2s(OUTPUT);
static PWMAudio g_pwm(PIN_PWM_AUDIO, true);

static volatile bool g_core0SetupDone = false;

// Tabel gelombang sinus 1 kHz murni @ 48 kHz di SRAM (48 sampel/siklus, level aman -12 dBFS)
__not_in_flash("kSine1kTable") static const int32_t kSine1kTable[48] = {
           0,   70075776,  138951552,  205450240,  268435456,  326825984,
   379619840,  425914368,  464927232,  496003072,  518619136,  532391936,
   536870912,  532391936,  518619136,  496003072,  464927232,  425914368,
   379619840,  326825984,  268435456,  205450240,  138951552,   70075776,
           0,  -70075776, -138951552, -205450240, -268435456, -326825984,
  -379619840, -425914368, -464927232, -496003072, -518619136, -532391936,
  -536870912, -532391936, -518619136, -496003072, -464927232, -425914368,
  -379619840, -326825984, -268435456, -205450240, -138951552,  -70075776
};

// ============================================================================
// CORE 0: SETUP & LOOP (USB AUDIO/WEBUSB/CDC, HITUNG DSP, OLED I2C, FLASH)
// ============================================================================
void setup() {
  dbgBootCapture();
  loadAllFromFlash();
  g_shared.dacOutputMode.store(g_sysCfg.dacOutputMode);

  // Izinkan Core 1 langsung menginisialisasi mesin audio sebelum USB & logo boot berjalan
  g_core0SetupDone = true;

  initUsbComposite();
  g_serialCtrl.begin();
  g_ui.begin();
#if KNIGHT_WATCHDOG_MS > 0
  watchdog_enable(KNIGHT_WATCHDOG_MS, true);
#endif
}

void loop() {
  static uint32_t lastUiRefreshMs = 0;

  dbgWatchdogTick(millis());

  // Prioritaskan pengurasan FIFO TinyUSB Audio di awal setiap siklus Core 0
  dbgCrumb(1);
  uac2DrainRxTask();

  if (g_shared.recalcDspReq.exchange(false)) {
    publishDapConfigToCore1(g_activeDap, g_shared.sampleRateHz.load());
  }

  dbgCrumb(2);
  g_serialCtrl.poll(g_ui);
  uac2DrainRxTask();

  dbgCrumb(3);
  g_perf.update(millis());    // aritmetika integer ringan; tidak menyentuh I2C/layar

  dbgCrumb(4);
  g_ui.updatePowerState();
  dbgCrumb(5);
  processFlashAutoSave();
  uac2DrainRxTask();

  uint32_t now = millis();
  uint32_t curSr = g_shared.sampleRateHz.load();
  uint32_t uiInterval = (curSr >= 96000U) ? 150U : 120U;   // v0.4.5: refresh OLED lebih jarang (kurangi aktivitas I2C)
  if ((now - lastUiRefreshMs) >= uiInterval) {
    lastUiRefreshMs = now;
    uac2DrainRxTask();
    dbgCrumb(6);
    g_ui.render();
    dbgCrumb(66);
    uac2DrainRxTask();
  }
}

// ============================================================================
// CORE 1: SETUP & LOOP AUDIO REAL-TIME (DUAL MODE: PCM I2S / PICO PWM + TES)
// ============================================================================
void setup1() {
  while (!g_core0SetupDone) {
    delay(1);
  }

  g_dsp.init(48000);
  g_dspProbe.init(48000);
  g_dspProbe.telemetryEnabled = false;   // probe tidak boleh menimpa VU / limiter GR
  g_shared.core1Ready.store(true);
}

// Anti-pop: output tidak pernah melompat langsung ke nol atau dari nol
static int32_t  s_outL = 0, s_outR = 0;
static uint16_t s_ramp = 0;
static uint16_t s_gap  = 0;   // jumlah frame hening berturut-turut

static void __not_in_flash_func(emitFrame)(uint8_t mode, int32_t l, int32_t r) {
  s_outL = l;
  s_outR = r;
  if (mode == DAC_OUT_PCM_I2S) {
    g_i2s.write(l);
    g_i2s.write(r);
  } else {
    g_pwm.write((int16_t)(l >> 16));
    g_pwm.write((int16_t)(r >> 16));
  }
}

static void __not_in_flash_func(idleFrame)(uint8_t mode) {
  // Jeda data sangat singkat tidak perlu fade ulang
  if (s_gap < 32U) s_gap++;
  else s_ramp = 0;
  emitFrame(mode, s_outL - s_outL / 256, s_outR - s_outR / 256);
}

void __not_in_flash_func(loop1)() {
  static uint16_t beatTick = 0;
  if ((++beatTick & 0x3FFU) == 0) g_shared.core1Beat.store(g_shared.core1Beat.load(std::memory_order_relaxed) + 1U, std::memory_order_relaxed);

  static uint8_t  activeMode     = 255;
  static uint32_t activeSr       = 48000;
  static uint8_t  toneIdx        = 0;
  static uint16_t toneVuCnt      = 0;
  static bool     primedStream   = false;
  static uint32_t lastSampleMs   = 0;
  static uint16_t driftGuardTick = 0;
  static bool     hadData        = false;   // untuk menghitung episode underrun (bukan tiap frame)
  static uint16_t probeTick      = 0;
  static uint16_t ringTick       = 0;
  static uint32_t ringMax        = 0;
  static bool     protBypassPub  = false;

  bool     testToneOn  = g_shared.pcmTestTone.load();
  uint8_t  desiredMode = g_shared.dacOutputMode.load();
  uint32_t desiredSr   = testToneOn ? 48000U : g_shared.sampleRateHz.load();

  // Auto Clock (v0.4.5): dicek saat rate berganti dan tiap 256 frame; clock hanya diganti pada saat aman
  static uint8_t clkTick = 0;
  const bool rateChanging = (activeMode != 255 && desiredMode == activeMode && desiredSr != activeSr);
  bool clkChanged = false;
  if (rateChanging || (++clkTick == 0)) {
    clkChanged = clkCore1Sync(desiredSr, rateChanging || !g_shared.streamActive.load() || !primedStream);
  }

  if (desiredMode == activeMode && desiredSr != activeSr) {
    // Ganti sample rate tanpa mematikan output (mencegah jedug)
    if (activeMode == DAC_OUT_PCM_I2S) g_i2s.setFrequency(desiredSr);
    else g_pwm.setFrequency(desiredSr);
    activeSr     = desiredSr;
    primedStream = false;
  } else if (clkChanged && desiredMode == activeMode && activeMode != 255) {
    // Clock berubah: hitung ulang pembagi clock output untuk sample rate yang sama
    if (activeMode == DAC_OUT_PCM_I2S) g_i2s.setFrequency(activeSr);
    else g_pwm.setFrequency(activeSr);
    primedStream = false;
  }

  if (desiredMode != activeMode) {
    if (activeMode == DAC_OUT_PCM_I2S) {
      g_i2s.end();
    } else if (activeMode == DAC_OUT_PICO_PWM) {
      g_pwm.end();
    }

    if (desiredMode == DAC_OUT_PCM_I2S) {
      g_i2s.setDATA(PIN_I2S_DIN);
      g_i2s.setBCLK(PIN_I2S_BCK);
      g_i2s.setBitsPerSample(32);
      g_i2s.setBuffers(8, 256);
      g_i2s.begin(desiredSr);
    } else {
      g_pwm.setBuffers(8, 256);
      g_pwm.begin(desiredSr);
    }

    activeMode     = desiredMode;
    activeSr       = desiredSr;
    primedStream   = false;
    driftGuardTick = 0;
  }

  // Mode Tes Mandiri 1 kHz (berjalan di PCM I2S maupun PICO PWM)
  if (testToneOn) {
    int32_t s = kSine1kTable[toneIdx];
    toneIdx = (uint8_t)((toneIdx + 1U) % 48U);

    if (activeMode == DAC_OUT_PCM_I2S) {
      g_i2s.write(s);
      g_i2s.write(s);
    } else {
      g_pwm.write((int16_t)(s >> 16));
      g_pwm.write((int16_t)(s >> 16));
    }

    if ((++toneVuCnt & 0x1FFU) == 0) {
      g_shared.vuLeftMilli.store(250);
      g_shared.vuRightMilli.store(250);
    }
    return;
  }

  g_dsp.syncParameters(activeSr);
  const bool probeWanted = g_shared.probeWanted.load(std::memory_order_relaxed);
  if (probeWanted) g_dspProbe.syncParameters(activeSr);
  g_dsp.setProtectionBypass(g_shared.protBypass.load(std::memory_order_relaxed));

  bool targetPlay = g_shared.streamActive.load() && !g_shared.hostMuted.load() &&
                    !g_shared.flashSyncMute.load();

  if (!targetPlay) {
    primedStream = false;
    hadData      = false;
    StereoSample24 dump;
    while (g_audioRing.pop(dump)) {}
    g_dsp.goIdle();
    idleFrame(activeMode);
    // Handshake Flash: konfirmasi ke Core 0 hanya setelah output meluruh mendekati nol
    if (g_shared.flashSyncMute.load() &&
        s_outL > -8192 && s_outL < 8192 && s_outR > -8192 && s_outR < 8192) {
      g_shared.flashMuteAck.store(true);
    }
    return;
  }

  uint32_t nowMs = millis();
  if (!primedStream) {
    if (g_audioRing.available() < ((activeSr >= 96000U) ? 384U : 192U)) {
      idleFrame(activeMode);
      return;
    }
    primedStream = true;
    lastSampleMs = nowMs;
  }

  // Pantau okupansi ring (sampel tiap 16 frame, terbit tiap 1024 frame) -> indikator konsumen terlalu lambat
  if ((++ringTick & 15U) == 0) {
    uint32_t a = g_audioRing.available();
    if (a > ringMax) ringMax = a;
    if ((ringTick & 1023U) == 0) {
      g_meter.publishRing(ringMax);
      ringMax = 0;
    }
  }

  const uint32_t avail = g_audioRing.available();
  // Kompensasi clock drift: hanya bila ring > 80%, dan paling sering sekali per 256 frame.
  // Dua frame berurutan DIGABUNG (dirata-rata) menjadi satu, bukan frame dibuang mentah-mentah,
  // sehingga tidak ada diskontinuitas tajam (klik). Laju koreksi maks ~0.4% hanya saat buffer penuh.
  const bool driftMerge = (avail > ((AUDIO_RING_FRAMES * 4U) / 5U)) && ((++driftGuardTick & 0xFFU) == 0);

  StereoSample24 sample;
  if (!g_audioRing.pop(sample)) {
    if (hadData) {                                   // satu episode underrun (data -> kosong)
      hadData = false;
      g_shared.perfUnderruns.store(g_shared.perfUnderruns.load(std::memory_order_relaxed) + 1U,
                                   std::memory_order_relaxed);
    }
    if ((nowMs - lastSampleMs) >= 45U) {
      primedStream = false;
      g_dsp.goIdle();
    }
    idleFrame(activeMode);
    return;
  }
  hadData = true;
  lastSampleMs = nowMs;
  s_gap = 0;

  if (driftMerge) {
    StereoSample24 nxt;
    if (g_audioRing.pop(nxt)) {
      sample.l = (int32_t)(((int64_t)sample.l + nxt.l) >> 1);
      sample.r = (int32_t)(((int64_t)sample.r + nxt.r) >> 1);
    }
  }

  // ---- Jalur DSP (diukur): waktu proses processFrame() vs durasi satu frame audio ----
  int32_t outL = 0, outR = 0;
  const uint32_t t0 = PERF_NOW_US();
  g_dsp.processFrame(sample.l, sample.r, true, outL, outR);
  const uint32_t dt = PERF_NOW_US() - t0;

  if (g_dsp.isDspRunning()) {
    g_meter.add(dt, activeSr, false);
  } else if (probeWanted && !g_dsp.p.cfg.bitPerfectBypass && ((++probeTick) & (PERF_PROBE_DIVIDER - 1U)) == 0) {
    // DSP sedang di-bypass oleh proteksi: ukur biaya DSP pada 1 dari 16 frame (output dibuang)
    int32_t pl, pr;
    const uint32_t p0 = PERF_NOW_US();
    g_dspProbe.processFrame(sample.l, sample.r, true, pl, pr);
    g_meter.add(PERF_NOW_US() - p0, activeSr, true);
  }

  const bool bypPub = (g_dsp.protW >= 65536);
  if (bypPub != protBypassPub) {
    protBypassPub = bypPub;
    g_shared.dspBypassActive.store(bypPub);
  }

  // Ramp anti-pop dilewati pada Bit-Perfect: keluaran harus identik dengan masukan (setelah gain host).
  if (g_dsp.p.cfg.bitPerfectBypass) {
    s_ramp = 256U;
  } else if (s_ramp < 256U) {
    outL = s_outL + (int32_t)((((int64_t)outL - s_outL) * s_ramp) >> 8);
    outR = s_outR + (int32_t)((((int64_t)outR - s_outR) * s_ramp) >> 8);
    s_ramp++;
  }
  emitFrame(activeMode, outL, outR);
}
