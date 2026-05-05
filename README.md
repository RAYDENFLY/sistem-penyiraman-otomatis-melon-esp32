# Sistem Penyiraman Otomatis Tanaman Melon — ESP32

Perancangan sistem penyiraman otomatis tanaman melon berbasis ESP32 dengan sensor kelembaban tanah dan dashboard web real-time.

Ringkasan
- Firmware ESP32 menyediakan SoftAP dengan dashboard web untuk memantau nilai analog sensor tanah dan mengendalikan pompa melalui relay.
- Web UI realtime menggunakan WebSocket; nilai ambang (threshold) dan pin disetel di `Code.ino`.

Fitur utama
- Web dashboard responsif (WebSocket) menampilkan nilai sensor, status tanah, dan status pompa.
- ESP32 menjalankan access point (SoftAP) — akses via `http://192.168.4.1/` atau `http://<ssid-derived>.local` (mDNS).
- Nilai ambang kering/basah default: `dryThreshold = 2600`, `wetThreshold = 2000`.

Hardware
- ESP32 (Board apa saja yang kompatibel)
- Sensor kelembaban tanah (output analog)
- Relay module (diaktifkan lewat digital pin)
- Kabel dan sumber daya terpisah untuk pompa bila perlu

Wiring (konfigurasi default di `Code.ino`)
- Sensor analog -> `SOIL_PIN` (default GPIO 34)
- Relay IN -> `RELAY_PIN` (default GPIO 26)
- Sambungkan semua ground bersama

Konfigurasi cepat
- Edit `Code.ino` jika ingin mengubah SSID/password AP, pin, atau ambang. Contoh:

```cpp
const char* ssid = "ESP32-AzisM"; // nama WiFi AP
const char* password = "12345678"; // password AP
int dryThreshold = 2600;
int wetThreshold = 2000;
```

Dependensi (Arduino IDE / PlatformIO)
- WiFi (bawaan ESP32 core)
- AsyncTCP
- ESPAsyncWebServer
- ESPmDNS (opsional, sudah digunakan untuk `*.local`)

Instalasi & Upload
1. Buka Arduino IDE atau PlatformIO.
2. Pastikan board ESP32 sudah terpasang (board manager) dan pilih port yang benar.
3. Install library: `AsyncTCP`, `ESPAsyncWebServer` (bisa lewat Library Manager atau PlatformIO ini di `platformio.ini`).
4. Upload sketch `Code.ino` ke ESP32.

Akses Dashboard
1. Sambung ke WiFi AP ESP32 (SSID yang ada di `Code.ino`).
2. Buka browser ke `http://192.168.4.1/` atau jika DNS lokal bekerja buka `http://<nama>.local/` (nama diturunkan dari SSID dan dicetak di Serial Monitor saat boot).

Troubleshooting singkat
- Dashboard tetap menampilkan "Menghubungkan...": buka DevTools → Console, cari log `WS open` / `WS close` / `WS error`.
- Jika ada ekstensi browser yang menginjeksi skrip (wallet, dll), coba buka halaman di Incognito atau nonaktifkan ekstensi.
- Jika `.local` tidak resolve pada Windows, pastikan Bonjour/resolver mDNS tersedia; jika tidak, gunakan `192.168.4.1`.
- Jika backup (`Code.ino.backup`) tidak ingin dipublikasikan, `.gitignore` sudah berisi `Code.ino.backup` — jika file sudah ter-commit sebelumnya jalankan `git rm --cached Code.ino.backup` lalu commit.

Catatan pengembang
- Server mengirimkan data via WebSocket setiap detik; ketika client baru terhubung, server mengisi label SSID pada halaman agar tampil nama AP yang benar.


![Dashboard Screenshot](Screenshot.png)

Screenshot

- Gambar di atas menampilkan tampilan dashboard saat terhubung ke ESP32 (contoh data).

Penulis
- Azis Maulana Suhada (RAYDENFLY)
