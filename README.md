# Struk Belanja Mini — Thermal Printer 58mm + ESP32 + Keypad 4x4

Mesin struk mini untuk warung: ketik harga di keypad 4x4, tekan A untuk
menambah item, tekan # untuk mencetak struk di printer termal 58mm.
Total belanja tampil di LCD 16x2, dan struk tercetak rapi lengkap dengan
nama warung, daftar item, dan total.

Video: https://www.youtube.com/shorts/kmJdFdIJ6Pk

## Yang dibutuhkan

| Komponen | Keterangan |
| --- | --- |
| ESP32 DevKit | WiFi + Bluetooth, dicatu USB 5V |
| Printer termal 58mm TTL | Modul serial, mis. CSN-A2, 9600 baud |
| Keypad membran 4x4 | Pasif, 8 pin baris/kolom |
| LCD 16x2 I2C | Alamat 0x27, backpack PCF8574 |
| Adaptor 5V 2A | Catu daya printer + ESP32 + LCD |
| Kertas termal 58mm | Gulungan kertas struk |

## Wiring

| Keypad 4x4 | ESP32 |
| --- | --- |
| R1 | GPIO13 |
| R2 | GPIO14 |
| R3 | GPIO27 |
| R4 | GPIO26 |
| C1 | GPIO25 |
| C2 | GPIO33 |
| C3 | GPIO32 |
| C4 | GPIO4 |

| LCD 16x2 I2C (0x27) | ESP32 |
| --- | --- |
| SDA | GPIO21 |
| SCL | GPIO22 |
| VCC | 5V (dari adaptor) |
| GND | GND |

| Printer termal 58mm | ESP32 |
| --- | --- |
| RX | GPIO17 (TX2) |
| TX | GPIO16 (RX2) |
| VCC | 5V adaptor 2A |
| GND | GND |

| Adaptor 5V 2A | |
| --- | --- |
| 5V | VIN ESP32, VCC LCD, VCC printer |
| GND | GND ESP32, GND LCD, GND printer |

Lihat `schematic.png` untuk skema lengkapnya.

> PERHATIAN: printer termal butuh catu 5V 1,5A sendiri dari adaptor.
> Jangan ambil dayanya dari pin 5V ESP32 — arus puncak saat mencetak
> bisa membuat ESP32 restart.

## Cara kerja

Keypad 4x4 dibaca sebagai matriks baris-kolom (library Keypad).
Harga yang diketik tampil di baris pertama LCD, jumlah item dan total
tampil di baris kedua. Tombol A menyimpan harga jadi satu item (maks
20 item per struk), tombol * menghapus digit terakhir, tombol D
me-reset semuanya.

Saat tombol # ditekan, ESP32 mengirim teks struk ke printer lewat
Serial2 (9600 baud) memakai perintah ESC/POS mentah — tanpa library
tambahan: ESC @ untuk reset printer, ESC a untuk rata teks, GS ! untuk
ukuran huruf besar pada nama warung dan total, lalu GS V untuk
memotong kertas. Kertas 58mm muat 32 karakter per baris, jadi tiap
baris item ditulis "Item 1 .... Rp 5.000" dengan titik pengisi.

## Pemetaan tombol

| Tombol | Aksi |
| --- | --- |
| 0–9 | Ketik harga (maks 9.999.999 rupiah) |
| A | Tambah item dengan harga yang diketik |
| * | Hapus digit terakhir |
| # | Cetak struk |
| D | Reset semua (total kembali 0) |
| B, C | Tidak dipakai |

## Konfigurasi

Buka `StrukBelanjaMiniThermalPrinter/StrukBelanjaMiniThermalPrinter.ino`
dan ubah bila perlu:

- `NAMA_WARUNG` dan `ALAMAT_WARUNG`: nama dan alamat yang tercetak di
  kepala struk (maks 32 karakter per baris).
- `MAKS_ITEM`: item terbanyak dalam satu struk (default 20).
- `HARGA_MAKS`: harga tertinggi per item (default 9.999.999 rupiah).
- `USE_TELEGRAM`: ubah ke 1 bila ringkasan struk ingin dikirim ke chat
  Telegram (isi `WIFI_SSID`, `WIFI_PASSWORD`, `BOT_TOKEN`,
  `CHAT_ID_TUJUAN` dulu). Default 0 — struk bekerja penuh tanpa internet.

## Library

- Keypad by Mark Stanley, v3.1.1
- LiquidCrystal I2C by Frank de Brabander, v1.1.2
- UniversalTelegramBot v1.3.0 + ArduinoJson v6.21.5 (hanya bila
  `USE_TELEGRAM` diaktifkan)

File ZIP library ada di folder `libraries/`.

## Hasil compile terverifikasi

- Board: ESP32 DevKit (esp32:esp32:esp32), Arduino ESP32 core 4.0.0
- Flash: 322.441 byte (24% dari 1.310.720 byte)
- RAM: 25.000 byte (7% dari 327.680 byte)
- Tanggal verifikasi: 2 Desember 2026

## Lisensi

MIT — lihat `LICENSE`.
