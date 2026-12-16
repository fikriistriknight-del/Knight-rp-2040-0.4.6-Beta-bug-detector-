# Changelog

## 0.4.6-dev
- Bangun dari tidur/OFF: bus I2C dipulihkan dulu (`i2cUnstick`); tahap baru 61–64 di dalam siklus layar.
- Watchdog 5 s: bila Core 0/1 macet, Pico reset sendiri. `STATUS` menampilkan "Reset terakhir" beserta tahap yang sedang berjalan
  (1 USB, 2 serial/web, 3 proteksi, 4 daya layar, 5 flash, 6 gambar layar, 99 Core 1 macet, 101–105 perintah OLED).

## 0.4.5
- **Auto-kembali dari bypass**: menu ON/OFF dan slider 10–90 % beban DSP (web + perintah `PROTAUTO`, `PROTREC`).
  OFF = perilaku manual seperti sebelumnya (tombol COBA SEKARANG / `PROT RECOVER`).
  Ambang efektif dibatasi 85 % (5 % di bawah ambang trip 90 %) agar tidak langsung trip lagi.
- **Auto Clock CPU (eksperimental, default OFF)**: clock mengikuti sample rate 44,1 / 48 / 96 kHz, masing-masing bisa diatur
  100–266 MHz (slider web atau `CLK 441|48|96 <MHz>`, `CLK ON/OFF`). OFF = clock normal dari build (240 MHz).
  Clock hanya diganti saat sample rate berganti / musik berhenti. Tegangan inti hanya dinaikkan, tidak pernah diturunkan.
- **OLED**: mode OFF tidak lagi mematikan charge pump (penyebab dugaan hang saat bangun); tanpa tunggu 100 ms di Core 0;
  kecerahan naik bertahap (soft-start ~300 ms); refresh layar lebih jarang (120 / 150 ms).
- Format Flash naik ke v5 dengan migrasi otomatis dari v4 dan v3 (preset tidak hilang).
- Versi firmware tampil di `STATUS` dan di web.

## 0.4.x
- Versi sebelumnya (EQ 10 band, Automatic Performance Protection, WebUSB PWA).
