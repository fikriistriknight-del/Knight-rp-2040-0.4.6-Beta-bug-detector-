# KNIGHT DAC (RP2040 / PCM5102A) — v0.4.5

DAC USB Audio Class 2 berbasis Raspberry Pi Pico (RP2040) + PCM5102A, dengan EQ 10 band, limiter, crossfeed, night mode,
5 preset, layar OLED, dan kontrol lewat WebUSB (PWA) atau serial.

## Build
```
pio run -e pico
```
Hasil UF2 ada di `.pio/build/pico/firmware.uf2`. CI GitHub Actions (`.github/workflows/build.yml`) membangun otomatis.

## Fitur baru v0.4.5
| Fitur | Perintah serial | Default |
|---|---|---|
| Auto-kembali dari bypass ON/OFF | `PROTAUTO ON/OFF` | ON |
| Ambang auto-kembali 10–90 % | `PROTREC <10..90>` | 60 |
| Auto Clock ON/OFF | `CLK ON/OFF` | OFF (240 MHz dari build) |
| Clock per sample rate | `CLK <441\|48\|96> <100..266>` | 240 MHz |
| Status clock | `CLK` | |

Batas clock 100–266 MHz: flash QSPI berjalan di clock/2 (spesifikasi 133 MHz). Nilai harus dapat dihasilkan PLL
(semua angka genap 100–266 valid; slider memakai langkah 2).

## Catatan keselamatan
- Auto Clock **eksperimental** dan belum diuji di hardware; default OFF. Jika suara aneh atau putus, matikan lalu cabut-colok.
- Boot selalu memakai clock dari `platformio.ini` (240 MHz).
