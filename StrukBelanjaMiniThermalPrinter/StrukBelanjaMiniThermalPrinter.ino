// ============================================================
//  Struk Belanja Mini — Thermal Printer 58mm + ESP32 + Keypad 4x4
// ------------------------------------------------------------
//  Mesin struk mini untuk warung: ketik harga di keypad 4x4,
//  tekan A untuk menambah item, tekan # untuk mencetak struk
//  di printer termal 58mm. Total belanja tampil di LCD 16x2.
//
//  Pemetaan tombol keypad 4x4 (tata letak standar):
//    1  2  3  A(tambah item)   A = tambah item ke daftar
//    4  5  6  B(tidak dipakai) B = tidak dipakai
//    7  8  9  C(tidak dipakai) C = tidak dipakai
//    *  0  #  D(reset)         * = hapus digit terakhir
//                             # = cetak struk
//                             D = reset semua (total 0)
//
//  Printer termal 58mm (modul TTL, mis. CSN-A2):
//    - Komunikasi serial TTL 9600 baud lewat Serial2 ESP32.
//    - Perintah ESC/POS standar, TANPA library tambahan:
//      ESC @ = reset printer, ESC a n = rata teks,
//      GS ! n = ukuran huruf, GS V 0 = potong kertas.
//    - Lebar kertas 58mm = 32 karakter per baris (font normal).
//    - Printer butuh catu 5V 1,5A sendiri dari adaptor —
//      JANGAN ambil dari pin 5V ESP32 (arus puncak printer
//      bisa membuat ESP32 restart).
//
//  Library yang dibutuhkan (Arduino Library Manager):
//    - Keypad by Mark Stanley, v3.1.1
//    - LiquidCrystal I2C by Frank de Brabander, v1.1.2
//    - UniversalTelegramBot v1.3.0 + ArduinoJson v6.21.5
//      (hanya bila USE_TELEGRAM diaktifkan di bawah)
// ============================================================

#include <Keypad.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// ---------------- KONFIGURASI ----------------

// Keypad 4x4: 4 pin baris + 4 pin kolom ke ESP32.
// Keypad bersifat pasif (matriks saklar) — tidak butuh catu daya.
const uint8_t JUMLAH_BARIS = 4;
const uint8_t JUMLAH_KOLOM = 4;
const uint8_t PIN_BARIS[JUMLAH_BARIS] = {13, 14, 27, 26};  // R1..R4
const uint8_t PIN_KOLOM[JUMLAH_KOLOM] = {25, 33, 32, 4};   // C1..C4

// Tata letak tombol keypad (baris x kolom).
const char PETA_TOMBOL[JUMLAH_BARIS][JUMLAH_KOLOM] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

// Tombol fungsi khusus.
const char TOMBOL_TAMBAH_ITEM = 'A';  // simpan harga jadi satu item
const char TOMBOL_HAPUS_DIGIT = '*';  // hapus digit terakhir yang diketik
const char TOMBOL_CETAK = '#';        // cetak struk
const char TOMBOL_RESET = 'D';        // reset semua (total kembali 0)

// LCD I2C 16x2: SDA -> GPIO21, SCL -> GPIO22 (pin I2C bawaan ESP32).
const uint8_t ALAMAT_LCD = 0x27;
const uint8_t LEBAR_LCD = 16;
const uint8_t TINGGI_LCD = 2;
const uint8_t PIN_SDA_LCD = 21;
const uint8_t PIN_SCL_LCD = 22;

// Printer termal TTL 58mm di Serial2 ESP32 (baud default modul 9600).
// TX printer -> RX2 ESP32 (GPIO16), RX printer -> TX2 ESP32 (GPIO17).
const uint8_t PIN_RX_PRINTER = 16;
const uint8_t PIN_TX_PRINTER = 17;
const unsigned long BAUD_PRINTER = 9600;

// Batas struk.
const uint8_t MAKS_DIGIT_HARGA = 7;   // harga maks 9.999.999 rupiah
const uint8_t MAKS_ITEM = 20;         // item terbanyak dalam satu struk
const uint8_t LEBAR_KERTAS = 32;      // karakter per baris kertas 58mm
const unsigned long HARGA_MAKS = 9999999UL;

// Nama warung yang tercetak di kepala struk (maks 32 karakter).
const char* NAMA_WARUNG = "WARUNG SAGALANA";
const char* ALAMAT_WARUNG = "Jl. Contoh No. 12, Bandung";

// Telegram (OPSIONAL, default MATI): struk ini bekerja penuh tanpa
// internet. Aktifkan hanya bila ringkasan struk ingin dikirim ke chat
// Telegram — isi WIFI_SSID, WIFI_PASSWORD, dan BOT_TOKEN di bawah.
#define USE_TELEGRAM 0
#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
const char* WIFI_SSID = "NAMA_WIFI_ANDA";
const char* WIFI_PASSWORD = "PASSWORD_WIFI_ANDA";
const char* BOT_TOKEN = "TOKEN_BOT_ANDA";
const char* CHAT_ID_TUJUAN = "CHAT_ID_TUJUAN_ANDA";
WiFiClientSecure klienTelegram;
UniversalTelegramBot botTelegram(BOT_TOKEN, klienTelegram);
#endif

// ---------------- OBJEK PERANGKAT ----------------

Keypad keypad = Keypad(makeKeymap(PETA_TOMBOL), (uint8_t*)PIN_BARIS,
                       (uint8_t*)PIN_KOLOM, JUMLAH_BARIS, JUMLAH_KOLOM);
LiquidCrystal_I2C lcd(ALAMAT_LCD, LEBAR_LCD, TINGGI_LCD);

// ---------------- STATE STRUK ----------------

// Harga yang sedang diketik (teks, supaya angka 0 di depan tidak hilang).
String hargaMasuk = "";
// Daftar harga tiap item yang sudah ditambah (maks MAKS_ITEM).
unsigned long daftarHarga[MAKS_ITEM];
uint8_t jumlahItem = 0;
// Total semua item (selalu sama dengan jumlah daftarHarga).
unsigned long totalBelanja = 0;
// Benar selama printer sedang mencetak (tombol diabaikan sementara).
bool sedangMencetak = false;

// ---------------- FUNGSI BANTU ----------------

// Memformat angka rupiah dengan pemisah ribuan titik: 15000 -> "15.000".
// Dipakai di LCD dan di struk (tanpa awalan "Rp" — awalan ditambah pemanggil).
String formatAngka(unsigned long nilai) {
  String teks = String(nilai);
  String hasil = "";
  uint8_t hitung = 0;
  for (int i = teks.length() - 1; i >= 0; i--) {
    hasil = String(teks.charAt(i)) + hasil;
    hitung++;
    if (hitung == 3 && i > 0) {
      hasil = "." + hasil;
      hitung = 0;
    }
  }
  return hasil;
}

// Menghitung ulang total dari daftar harga (satu sumber kebenaran).
void hitungUlangTotal() {
  totalBelanja = 0;
  for (uint8_t i = 0; i < jumlahItem; i++) {
    totalBelanja += daftarHarga[i];
  }
}

// Menulis ulang kedua baris LCD dari state saat ini.
// Baris 0: harga yang sedang diketik ("Harga: 5.000").
// Baris 1: jumlah item dan total ("Itm:2 Tot:8.000").
void tampilkanLayar() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Harga: ");
  if (hargaMasuk.length() > 0) {
    lcd.print(formatAngka(hargaMasuk.toInt()));
  } else {
    lcd.print("0");
  }
  lcd.setCursor(0, 1);
  String barisBawah = "Itm:" + String(jumlahItem);
  barisBawah += " Tot:" + formatAngka(totalBelanja);
  lcd.print(barisBawah.substring(0, LEBAR_LCD));
}

// Menampilkan pesan sementara di LCD selama 1,5 detik, lalu kembali
// ke tampilan normal.
void tampilkanPesan(const char* barisAtas, const char* barisBawah) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(barisAtas);
  lcd.setCursor(0, 1);
  lcd.print(barisBawah);
  delay(1500);
  tampilkanLayar();
}

// Menghapus semua state dan kembali ke layar awal.
void resetSemua() {
  hargaMasuk = "";
  jumlahItem = 0;
  totalBelanja = 0;
  tampilkanLayar();
}

// ---------------- PERINTAH ESC/POS PRINTER ----------------

// Perintah ESC/POS dikirim mentah lewat Serial2 — printer termal
// memahami byte-byte ini langsung, tanpa library tambahan.
void printerReset() {
  Serial2.write(0x1B);  // ESC
  Serial2.write('@');   // @ = reset printer ke setelan awal
}

void printerRataTengah() {
  Serial2.write(0x1B);  // ESC a 1 = rata tengah
  Serial2.write('a');
  Serial2.write(1);
}

void printerRataKiri() {
  Serial2.write(0x1B);  // ESC a 0 = rata kiri
  Serial2.write('a');
  Serial2.write(0);
}

void printerHurufBesar() {
  Serial2.write(0x1D);  // GS ! 0x11 = lebar 2x + tinggi 2x
  Serial2.write('!');
  Serial2.write(0x11);
}

void printerHurufNormal() {
  Serial2.write(0x1D);  // GS ! 0x00 = ukuran normal
  Serial2.write('!');
  Serial2.write(0x00);
}

void printerPotongKertas() {
  Serial2.write(0x1D);  // GS V 0 = potong kertas penuh
  Serial2.write('V');
  Serial2.write(0);
}

void printerBaris(const String& teks) {
  Serial2.println(teks);
}

// Satu baris item struk: "Item 1" di kiri, "Rp 5.000" di kanan,
// titik-titik pengisi di tengah (lebar kertas 32 karakter).
String barisItem(uint8_t nomor, unsigned long harga) {
  String kiri = "Item " + String(nomor);
  String kanan = "Rp " + formatAngka(harga);
  int jumlahTitik = LEBAR_KERTAS - kiri.length() - kanan.length();
  String baris = kiri;
  for (int i = 0; i < jumlahTitik; i++) {
    baris += ".";
  }
  baris += kanan;
  return baris;
}

// ---------------- CETAK STRUK ----------------

void cetakStruk() {
  if (jumlahItem == 0) {
    tampilkanPesan("Belum ada item", "Tekan A dulu");
    return;
  }
  sedangMencetak = true;
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Mencetak struk");
  lcd.setCursor(0, 1);
  lcd.print("Mohon tunggu...");

  printerReset();
  printerRataTengah();
  printerHurufBesar();
  printerBaris(NAMA_WARUNG);
  printerHurufNormal();
  printerBaris(ALAMAT_WARUNG);
  printerBaris("--------------------------------");
  printerRataKiri();
  for (uint8_t i = 0; i < jumlahItem; i++) {
    printerBaris(barisItem(i + 1, daftarHarga[i]));
  }
  printerBaris("--------------------------------");
  printerHurufBesar();
  printerRataTengah();
  printerBaris("TOTAL Rp " + formatAngka(totalBelanja));
  printerHurufNormal();
  printerRataTengah();
  printerBaris("Terima kasih!");
  printerBaris("Barang yang sudah dibeli");
  printerBaris("tidak dapat ditukar.");
  Serial2.println();
  Serial2.println();
  printerPotongKertas();

  Serial.print("Struk dicetak: ");
  Serial.print(jumlahItem);
  Serial.print(" item, total Rp ");
  Serial.println(formatAngka(totalBelanja));

#if USE_TELEGRAM
  kirimRingkasanTelegram();
#endif

  delay(1000);  // beri waktu printer selesai memotong kertas
  sedangMencetak = false;
  resetSemua();
}

#if USE_TELEGRAM
// Mengirim ringkasan struk ke chat Telegram (hanya bila USE_TELEGRAM = 1).
void kirimRingkasanTelegram() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  String pesan = "Struk " + String(NAMA_WARUNG) + ": " + String(jumlahItem) +
                 " item, total Rp " + formatAngka(totalBelanja);
  botTelegram.sendMessage(CHAT_ID_TUJUAN, pesan, "");
}
#endif

// ---------------- PROSES TOMBOL ----------------

void prosesTombol(char tombol) {
  Serial.print("Tombol: ");
  Serial.println(tombol);

  // Selama mencetak, semua tombol diabaikan.
  if (sedangMencetak) {
    return;
  }

  // Tombol reset: hapus semua, mulai dari nol.
  if (tombol == TOMBOL_RESET) {
    resetSemua();
    return;
  }

  // Tombol hapus digit: buang digit terakhir harga yang diketik.
  if (tombol == TOMBOL_HAPUS_DIGIT) {
    if (hargaMasuk.length() > 0) {
      hargaMasuk.remove(hargaMasuk.length() - 1);
      tampilkanLayar();
    }
    return;
  }

  // Tombol tambah item: simpan harga yang diketik ke daftar.
  if (tombol == TOMBOL_TAMBAH_ITEM) {
    if (hargaMasuk.length() == 0 || hargaMasuk.toInt() == 0) {
      tampilkanPesan("Ketik harga dulu", "lalu tekan A");
      return;
    }
    if (jumlahItem >= MAKS_ITEM) {
      tampilkanPesan("Struk penuh!", "Cetak dulu (#)");
      return;
    }
    daftarHarga[jumlahItem] = hargaMasuk.toInt();
    jumlahItem++;
    hitungUlangTotal();
    hargaMasuk = "";
    tampilkanLayar();
    return;
  }

  // Tombol cetak: kirim struk ke printer termal.
  if (tombol == TOMBOL_CETAK) {
    cetakStruk();
    return;
  }

  // Tombol B dan C tidak dipakai di proyek ini.
  if (tombol == 'B' || tombol == 'C') {
    tampilkanPesan("Tombol B/C", "tidak dipakai");
    return;
  }

  // Tombol angka 0-9: tambah ke harga yang sedang diketik.
  if (tombol >= '0' && tombol <= '9') {
    if (hargaMasuk.length() >= MAKS_DIGIT_HARGA) {
      return;  // digit sudah penuh, abaikan
    }
    // Cegah angka "00", "000" di depan (tetap izinkan "0" tunggal).
    if (hargaMasuk == "0") {
      hargaMasuk = String(tombol);
    } else {
      hargaMasuk += tombol;
    }
    // Cegah harga melebihi batas (maks 9.999.999 rupiah).
    if (hargaMasuk.toInt() > (long)HARGA_MAKS) {
      hargaMasuk.remove(hargaMasuk.length() - 1);
    }
    tampilkanLayar();
    return;
  }
}

// ---------------- SETUP & LOOP ----------------

void setup() {
  Serial.begin(115200);
  Serial.println("Struk Belanja Mini: thermal printer + keypad 4x4 mulai.");

  // Serial2 ke printer termal: RX2 GPIO16, TX2 GPIO17, 9600 baud.
  Serial2.begin(BAUD_PRINTER, SERIAL_8N1, PIN_RX_PRINTER, PIN_TX_PRINTER);
  printerReset();

  Wire.begin(PIN_SDA_LCD, PIN_SCL_LCD);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Struk Belanja");
  lcd.setCursor(0, 1);
  lcd.print("Ketik harga...");
  delay(1500);
  resetSemua();

#if USE_TELEGRAM
  klienTelegram.setInsecure();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Menghubungkan WiFi");
  unsigned long mulai = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - mulai < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " terhubung." : " gagal.");
#endif
}

void loop() {
  char tombol = keypad.getKey();
  if (tombol != NO_KEY) {
    prosesTombol(tombol);
    delay(50);  // jeda antar baca tombol (Keypad sudah debounce internal)
  }
}
