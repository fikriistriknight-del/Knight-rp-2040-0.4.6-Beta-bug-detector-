// src/ui_display.h
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#define I2C_OLED_HZ 800000UL
#include "wdt_diag.h"
#include "config.h"
#include "perf_protect.h"

// Deklarasi pendahuluan agar pengurasan paket USB Audio tetap berjalan selama splash screen
void uac2DrainRxTask();

class DisplayUi {
public:
  // clkDuring=800 kHz, clkAfter=400 kHz: library mengatur ulang clock di setiap transaksi,
  // jadi Wire.setClock() manual tidak berpengaruh.
  Adafruit_SSD1306 oled{OLED_WIDTH, OLED_HEIGHT, &Wire, -1, 800000UL, 400000UL};

  uint32_t lastActivityMs    = 0;
  uint32_t volOverlayUntilMs = 0;
  uint32_t lastVolSeq        = 0;
  uint32_t lastFrameHash     = 0;

  bool     isDimmed          = false;
  bool     isSleeping        = false;
  bool     tempWakeForVol    = false;
  bool     oledReady         = false;
  bool     isOff             = false;   // panel mati total (DISPLAYOFF + charge pump off)
  uint32_t rampStartMs       = 0;       // soft-start kecerahan saat layar menyala (0 = tidak aktif)
  uint32_t rampLastMs        = 0;
  uint32_t offTempUntilMs    = 0;       // WAKE eksplisit saat mode OFF: nyala sementara sampai waktu ini

  int      peakHoldL         = 0;
  int      peakHoldR         = 0;
  uint8_t  peakTimerL        = 0;
  uint8_t  peakTimerR        = 0;

  void begin() {
    pinMode(PIN_OLED_SDA, INPUT_PULLUP);
    pinMode(PIN_OLED_SCL, INPUT_PULLUP);
    Wire.setSDA(PIN_OLED_SDA);
    Wire.setSCL(PIN_OLED_SCL);
    Wire.begin();
    // I2C 800 kHz (Fast Mode Plus) memangkas durasi kirim 1024 byte layar menjadi ~12 ms
    // sehingga Core 0 tidak pernah menahan antrean USB Audio 96 kHz
    Wire.setClock(800000);

    oledReady = oled.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR);
    Wire.setClock(I2C_OLED_HZ);   // v0.4.6: seluruh penulisan setelah ini lewat i2cWrite() ber-timeout
    if (!oledReady) {
      lastActivityMs = millis();
      return;
    }

    // Turunkan arus pre-charge & VCOMH agar charge-pump SSD1306 jauh lebih senyap
    cmd(0xD9);
    cmd(0x22);
    cmd(0xDB);
    cmd(0x20);

    lastVolSeq = g_shared.volEventSeq.load();
    applyOrientationAndBrightness(false);

    if (g_sysCfg.bootLogoMs > 0 && g_sysCfg.screenMode != SCR_OFF) {
      oled.clearDisplay();
      oled.drawBitmap(0, 0, knight_logo, 128, 48, SSD1306_WHITE);
      oled.drawFastHLine(0, 49, 128, SSD1306_WHITE);
      oled.setTextSize(1);
      oled.setTextColor(SSD1306_WHITE);
      oled.setCursor(2, 53);
      oled.print("KNIGHT-PCM 5102A PICO");
      flushDisplay();

      uint32_t splashStart = millis();
      while ((uint32_t)(millis() - splashStart) < g_sysCfg.bootLogoMs) {
        uac2DrainRxTask();
        delay(2);
      }
    }

    lastActivityMs = millis();
    lastFrameHash = 0;

    if (g_sysCfg.screenMode == SCR_OFF) {
      oled.clearDisplay();
      flushDisplay();
      powerOffPanel();
    }
  }

  // Aktivitas biasa (perintah EQ/preset/dll). Pada mode OFF layar TIDAK dinyalakan oleh aktivitas biasa.
  void wakeFromSleep() {
    if (!oledReady) return;
    if (g_sysCfg.screenMode == SCR_OFF) return;
    tempWakeForVol = false;
    if (isSleeping) {
      showPanel();
      isSleeping = false;
    }
    if (isDimmed) {
      isDimmed = false;
    }
    applyOrientationAndBrightness(false);
    lastActivityMs = millis();
    lastFrameHash = 0;
  }

  // Perintah WAKE eksplisit dari pengguna: pada mode OFF layar menyala sementara (AUTO_SLEEP_MS)
  // lalu mati lagi; pada mode lain sama seperti wakeFromSleep().
  void userWake() {
    if (!oledReady) return;
    if (g_sysCfg.screenMode != SCR_OFF) {
      wakeFromSleep();
      return;
    }
    if (isSleeping) {
      showPanel();
      isSleeping = false;
    }
    applyOrientationAndBrightness(false);
    offTempUntilMs = millis() + AUTO_SLEEP_MS;
    if (offTempUntilMs == 0) offTempUntilMs = 1;
    lastFrameHash = 0;
  }

  // Mode OFF: OLED SSD1306 tidak punya backlight terpisah; yang dimatikan adalah seluruh panel
  // (DISPLAYOFF). Charge pump SENGAJA dibiarkan hidup: menyalakannya kembali saat bangun
  // menarik arus lonjakan dan memerlukan tunggu ~100 ms di Core 0, yang diduga membuat musik
  // berhenti dan Pico hang. Pasokan VCC modul OLED tetap tersambung (bukan pemutusan daya fisik).
  void powerOffPanel() {
    if (!oledReady) return;
    tempWakeForVol = false;
    offTempUntilMs = 0;
    volOverlayUntilMs = 0;
    isDimmed   = false;
    isSleeping = true;
    isOff      = true;
    dbgCrumb(102);
    cmd(SSD1306_DISPLAYOFF);
  }

  void sleepNow() {
    if (!oledReady) return;
    tempWakeForVol = false;
    offTempUntilMs = 0;
    if (isOff) {                       // dari OFF ke SLEEP: hidupkan charge pump lagi agar wake normal berfungsi
      dbgCrumb(103);
      cmd(SSD1306_CHARGEPUMP);
      cmd(0x14);
      isOff = false;
    }
    isSleeping = true;
    dbgCrumb(104);
    cmd(SSD1306_DISPLAYOFF);
  }

  void applyOrientationAndBrightness(bool dimmed) {
    if (!oledReady) return;
    dbgCrumb(105);
    oled.setRotation(g_sysCfg.rotate180 ? 2 : 0);
    uint8_t contrast = dimmed ? 2 : (uint8_t)((g_sysCfg.brightnessPct * 255) / 100);
    if (contrast < 1) contrast = 1;
    if (rampStartMs != 0) {               // soft-start: kecerahan naik bertahap ~300 ms agar arus tidak melonjak
      uint32_t dt = millis() - rampStartMs;
      if (dt < 300U) {
        uint32_t c = ((uint32_t)contrast * (dt + 20U)) / 320U;
        contrast = (uint8_t)(c < 1U ? 1U : c);
      }
    }
    cmd(SSD1306_SETCONTRAST);
    cmd(contrast);
  }

  void updatePowerState() {
    if (!oledReady) return;
    uint32_t now = millis();

    if (rampStartMs != 0 && (uint32_t)(now - rampLastMs) >= 30U) {
      rampLastMs = now;
      bool done = (uint32_t)(now - rampStartMs) >= 300U;
      applyOrientationAndBrightness(isDimmed);
      if (done) rampStartMs = 0;
    }

    // ---- Mode OFF: tidak ada overlay volume, tidak ada bangun otomatis ----
    if (g_sysCfg.screenMode == SCR_OFF) {
      lastVolSeq = g_shared.volEventSeq.load();
      volOverlayUntilMs = 0;
      if (offTempUntilMs != 0) {
        if ((int32_t)(offTempUntilMs - now) > 0) return;   // masih dalam WAKE sementara
        offTempUntilMs = 0;
      }
      if (!isOff || !isSleeping) powerOffPanel();
      return;
    }
    if (isOff) {                      // keluar dari mode OFF (mode diganti lewat SCR)
      wakeFromSleep();
    }

    // Cek perubahan volume / mute dari HP (UAC2 Volume / Mute)
    uint32_t vSeq = g_shared.volEventSeq.load();
    if (vSeq != lastVolSeq) {
      lastVolSeq = vSeq;
      volOverlayUntilMs = now + VOL_OVERLAY_MS;
      lastFrameHash = 0;

      if (isSleeping) {
        rampStartMs = millis();
        if (rampStartMs == 0) rampStartMs = 1;
        rampLastMs = rampStartMs;
        cmd(SSD1306_DISPLAYON);
        isSleeping = false;
        tempWakeForVol = true;
        applyOrientationAndBrightness(false);
      } else if (isDimmed) {
        applyOrientationAndBrightness(false);
      }
    }

    bool volOverlayActive = (volOverlayUntilMs != 0 && (int32_t)(volOverlayUntilMs - now) > 0);
    if (!volOverlayActive && volOverlayUntilMs != 0) {
      volOverlayUntilMs = 0;
      lastFrameHash = 0;
      if (tempWakeForVol && g_sysCfg.screenMode == SCR_SLEEP) {
        tempWakeForVol = false;
        isSleeping = true;
        cmd(SSD1306_DISPLAYOFF);
        return;
      }
      tempWakeForVol = false;
    }

    if (volOverlayActive) return;

    uint32_t idle = now - lastActivityMs;

    if (g_sysCfg.screenMode == SCR_NORMAL) {
      if (isSleeping || isDimmed) wakeFromSleep();
    } else if (g_sysCfg.screenMode == SCR_MEREDUP) {
      if (isSleeping) wakeFromSleep();
      if (!isDimmed && idle >= AUTO_DIM_MS) {
        isDimmed = true;
        applyOrientationAndBrightness(true);
      }
    } else if (g_sysCfg.screenMode == SCR_SLEEP) {
      if (!isDimmed && idle >= AUTO_DIM_MS) {
        isDimmed = true;
        applyOrientationAndBrightness(true);
      }
      if (!isSleeping && idle >= AUTO_SLEEP_MS) {
        isSleeping = true;
        cmd(SSD1306_DISPLAYOFF);
      }
    }
  }

  void render() {
    if (!oledReady || isSleeping) return;
    dbgCrumb(61);
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    drawMainScreen();

    uint32_t now = millis();
    if (volOverlayUntilMs != 0 && (int32_t)(volOverlayUntilMs - now) > 0) {
      uint8_t pct   = g_shared.hostVolPct.load();
      bool    muted = g_shared.hostMuted.load();
      drawFloatingVolume(pct, muted);
    }

    // Dirty-screen check: jangan kirim paket I2C kalau tampilan OLED tidak berubah
    dbgCrumb(62);
    uint32_t h = computeFrameHash();
    if (h != lastFrameHash) {
      lastFrameHash = h;
      dbgCrumb(63);
      flushDisplay();
      dbgCrumb(64);
    }
  }

private:
  // Nyalakan kembali panel. Charge pump tidak pernah dimatikan, jadi cukup DISPLAYON
  // (tanpa lonjakan arus dan tanpa tunggu yang memblokir Core 0).
  // Pulihkan bus I2C yang mungkin macet (SDA tertahan rendah): sampai 9 pulsa SCL + kondisi STOP,
  // lalu aktifkan Wire lagi. Pada bus sehat tidak berefek (hanya satu STOP kosong).
  void i2cUnstick() {
    dbgCrumb(110);
    Wire.end();
    gpio_init(PIN_OLED_SCL);
    gpio_init(PIN_OLED_SDA);
    gpio_set_dir(PIN_OLED_SDA, GPIO_IN);
    gpio_pull_up(PIN_OLED_SDA);
    gpio_set_dir(PIN_OLED_SCL, GPIO_OUT);
    gpio_put(PIN_OLED_SCL, 1);
    for (int i = 0; i < 9 && !gpio_get(PIN_OLED_SDA); i++) {
      gpio_put(PIN_OLED_SCL, 0); busy_wait_us_32(5);
      gpio_put(PIN_OLED_SCL, 1); busy_wait_us_32(5);
    }
    gpio_set_dir(PIN_OLED_SDA, GPIO_OUT);
    gpio_put(PIN_OLED_SDA, 0); busy_wait_us_32(5);
    gpio_put(PIN_OLED_SCL, 1); busy_wait_us_32(5);
    gpio_put(PIN_OLED_SDA, 1); busy_wait_us_32(5);
    Wire.setSDA(PIN_OLED_SDA);
    Wire.setSCL(PIN_OLED_SCL);
    Wire.begin();
    Wire.setClock(I2C_OLED_HZ);
    dbgCrumb(111);
  }

  // Penulisan I2C ber-timeout (SDK). Bila bus macet: timeout -> pulihkan bus -> frame diulang di siklus berikut.
  // Setelah 3 kegagalan beruntun layar dilewati 3 detik agar Core 0 tidak terus tertahan.
  uint8_t  i2cFails          = 0;
  uint32_t i2cBackoffUntilMs = 0;

  bool i2cWrite(const uint8_t* d, size_t n) {
    if ((int32_t)(millis() - i2cBackoffUntilMs) < 0) return false;
    dbgCrumb(120);
    int r = i2c_write_timeout_us(i2c0, OLED_I2C_ADDR, d, n, false, 10000);
    dbgCrumb(121);
    if (r == (int)n) { i2cFails = 0; return true; }
    if (++i2cFails >= 3) { i2cFails = 0; i2cBackoffUntilMs = millis() + 3000U; }
    i2cUnstick();
    return false;
  }

  void cmd(uint8_t c) {
    uint8_t b[2] = {0x00, c};
    i2cWrite(b, 2);
  }

  void flushDisplay() {
    const uint8_t* buf = oled.getBuffer();
    if (!buf) return;
    static const uint8_t addr[] = {0x00, 0x22, 0x00, 0xFF, 0x21, 0x00, (uint8_t)(OLED_WIDTH - 1)};
    if (!i2cWrite(addr, sizeof(addr))) { lastFrameHash = 0; return; }
    uint8_t pkt[1 + OLED_WIDTH];
    pkt[0] = 0x40;
    for (uint8_t page = 0; page < OLED_HEIGHT / 8; page++) {
      memcpy(pkt + 1, buf + page * OLED_WIDTH, OLED_WIDTH);
      if (!i2cWrite(pkt, sizeof(pkt))) { lastFrameHash = 0; return; }
    }
  }

  void showPanel() {
    i2cUnstick();
    isOff = false;
    rampStartMs = millis();
    if (rampStartMs == 0) rampStartMs = 1;
    rampLastMs = rampStartMs;
    dbgCrumb(101);
    cmd(SSD1306_DISPLAYON);
  }

  uint32_t computeFrameHash() {
    const uint8_t* buf = oled.getBuffer();
    if (!buf) return 1;
    uint32_t h = 2166136261UL;
    for (size_t i = 0; i < (OLED_WIDTH * OLED_HEIGHT / 8); i++) {
      h ^= buf[i];
      h *= 16777619UL;
    }
    return (h == 0) ? 1UL : h;
  }

  void drawFloatingVolume(uint8_t pct, bool muted) {
    // Kapsul floating di sisi kanan layar (x=104..126, y=3..60)
    oled.fillRect(102, 2, 26, 60, SSD1306_BLACK);
    oled.drawRect(104, 3, 23, 58, SSD1306_WHITE);

    // Ikon speaker mungil di bagian atas kapsul
    oled.fillRect(110, 7, 3, 5, SSD1306_WHITE);
    oled.drawLine(113, 7, 116, 5, SSD1306_WHITE);
    oled.drawLine(113, 11, 116, 13, SSD1306_WHITE);
    oled.drawFastVLine(116, 5, 9, SSD1306_WHITE);

    if (muted || pct == 0) {
      oled.drawLine(118, 7, 122, 11, SSD1306_WHITE);
      oled.drawLine(122, 7, 118, 11, SSD1306_WHITE);
    } else {
      oled.drawFastVLine(119, 8, 3, SSD1306_WHITE);
      if (pct >= 50) {
        oled.drawFastVLine(121, 7, 5, SSD1306_WHITE);
      }
    }

    // Batang level vertikal di tengah kapsul (tinggi total 32 px)
    oled.drawRect(111, 16, 9, 32, SSD1306_WHITE);
    if (!muted && pct > 0) {
      int fillH = ((int)pct * 28) / 100;
      if (fillH < 1) fillH = 1;
      if (fillH > 28) fillH = 28;
      oled.fillRect(113, 46 - fillH, 5, fillH, SSD1306_WHITE);
    }

    // Angka persentase di bagian bawah kapsul
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    if (muted) {
      oled.setCursor(110, 51);
      oled.print("MT");
    } else if (pct >= 100) {
      oled.setCursor(107, 51);
      oled.print("100");
    } else if (pct >= 10) {
      oled.setCursor(110, 51);
      oled.print(pct);
    } else {
      oled.setCursor(113, 51);
      oled.print(pct);
    }
  }

  void drawMainScreen() {
    bool active   = g_shared.streamActive.load();
    bool muted    = g_shared.hostMuted.load();
    bool testTone = g_shared.pcmTestTone.load();
    uint8_t mode  = g_shared.dacOutputMode.load();
    uint32_t sr   = testTone ? 48000U : g_shared.sampleRateHz.load();
    uint32_t bd   = g_shared.bitDepth.load();
    uint8_t pIdx  = (g_sysCfg.activePresetIdx < 5) ? g_sysCfg.activePresetIdx : 0;

    oled.setCursor(0, 0);
    if (testTone) {
      oled.print("TES 1kHz");
    } else if (muted) {
      oled.print("USB MUTE");
    } else if (active) {
      oled.print((mode == DAC_OUT_PICO_PWM) ? "PWM DAC*" : "PCM DAC*");
    } else {
      oled.print((mode == DAC_OUT_PICO_PWM) ? "PWM DAC " : "PCM DAC ");
    }

    oled.setCursor(62, 0);
    oled.print("[");
    oled.print(g_presets[pIdx].name);
    oled.print("]");

    oled.setCursor(0, 12);
    char srBuf[28];
    uint32_t khzInt = sr / 1000U;
    uint32_t khzDec = (sr % 1000U) / 100U;
    snprintf(srBuf, sizeof(srBuf), "%lu-BIT / %lu.%lu kHz",
             (unsigned long)bd, (unsigned long)khzInt, (unsigned long)khzDec);
    oled.print(srBuf);

    if (g_activeDap.bitPerfectBypass && !testTone) {
      oled.setCursor(102, 12);
      oled.print("BYP");
    } else if (g_perf.isActive() && !testTone) {
      oled.setCursor(102, 12);
      oled.print("PRT");
    }

    if (g_sysCfg.vuMeterEnabled) {
      uint32_t sens = g_sysCfg.vuSensitivityPct;
      uint32_t vuL  = (g_shared.vuLeftMilli.load() * sens) / 100U;
      uint32_t vuR  = (g_shared.vuRightMilli.load() * sens) / 100U;
      if (vuL > 1000U) vuL = 1000U;
      if (vuR > 1000U) vuR = 1000U;

      int wL = (int)((vuL * 106U) / 1000U);
      int wR = (int)((vuR * 106U) / 1000U);

      if (wL >= peakHoldL) {
        peakHoldL  = wL;
        peakTimerL = 18;
      } else if (peakTimerL > 0) {
        peakTimerL--;
      } else if (peakHoldL > 0) {
        peakHoldL -= 2;
        if (peakHoldL < 0) peakHoldL = 0;
      }

      if (wR >= peakHoldR) {
        peakHoldR  = wR;
        peakTimerR = 18;
      } else if (peakTimerR > 0) {
        peakTimerR--;
      } else if (peakHoldR > 0) {
        peakHoldR -= 2;
        if (peakHoldR < 0) peakHoldR = 0;
      }

      oled.setCursor(0, 26); oled.print("L");
      oled.drawRect(10, 26, 110, 7, SSD1306_WHITE);
      if (wL > 0) oled.fillRect(12, 28, wL, 3, SSD1306_WHITE);
      if (peakHoldL > 1) oled.drawFastVLine(11 + peakHoldL, 27, 5, SSD1306_WHITE);

      oled.setCursor(0, 36); oled.print("R");
      oled.drawRect(10, 36, 110, 7, SSD1306_WHITE);
      if (wR > 0) oled.fillRect(12, 38, wR, 3, SSD1306_WHITE);
      if (peakHoldR > 1) oled.drawFastVLine(11 + peakHoldR, 37, 5, SSD1306_WHITE);
    } else {
      oled.drawFastHLine(0, 34, 128, SSD1306_WHITE);
      oled.setCursor(18, 38);
      oled.print(g_activeDap.bitPerfectBypass ? "BIT-PERFECT MODE" : "DSP ENGINE READY");
    }

    oled.drawFastHLine(0, 50, 128, SSD1306_WHITE);
    oled.setCursor(0, 54);
    if (g_activeDap.bitPerfectBypass) {
      oled.print("DIRECT BIT-PERFECT");
    } else if (g_perf.state == PERF_STATE_ACTIVE) {
      char pb[24];
      uint32_t ld = g_perf.loadValid && g_perf.loadFromProbe ? g_perf.loadPermille / 10U : 0U;
      if (ld > 999U) ld = 999U;
      if (ld) snprintf(pb, sizeof(pb), "PROT:BYPASS est%lu%%", (unsigned long)ld);
      else    snprintf(pb, sizeof(pb), "PROT:DSP BYPASS");
      oled.print(pb);
    } else if (g_perf.state == PERF_STATE_WARN) {
      char pw[24];
      uint32_t ld = g_perf.loadPermille / 10U;
      if (ld > 999U) ld = 999U;
      snprintf(pw, sizeof(pw), "PERF WARN DSP %lu%%", (unsigned long)ld);
      oled.print(pw);
    } else {
      char dspBar[24];
      snprintf(dspBar, sizeof(dspBar), "10EQ:%s LM:%s CF:%s",
               g_activeDap.eqEnabled ? "ON" : "OF",
               g_activeDap.limiterEnabled ? "ON" : "OF",
               g_activeDap.crossfeedEnabled ? "ON" : "OF");
      oled.print(dspBar);
    }
  }
};
