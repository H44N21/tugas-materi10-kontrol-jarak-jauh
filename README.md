# Pertemuan 10 - Kontrol Jarak Jauh (Web/Mobile)

Penugasan Individu Materi 10 - NIM 2210010403

Dashboard Node-RED untuk memantau suhu dan mengontrol relay serta PWM lewat MQTT.

![Dashboard desktop](docs/dashboard.png)

Tampilan layar ponsel (responsive):

<img src="docs/dashboard-mobile.png" alt="Dashboard mobile" width="260">

## Arsitektur

```
 ESP32 / Python  --(iot/2210010403/sensor/suhu)-->  Mosquitto  -->  Node-RED  -->  Gauge
 ESP32 / Python  <--(.../aktuator/relay, /pwm)-----  Mosquitto  <--  Node-RED  <--  Switch, Slider
 ESP32 / Python  --(.../status/relay, /pwm)-------->  Mosquitto  -->  Node-RED  -->  Switch, Slider, Teks (feedback)
```

## Sesuai soal

| Kebutuhan soal | Pada flow |
|---|---|
| `mqtt in` suhu `iot/[NIM]/sensor/suhu` | `Suhu dari ESP32` -> `Parse Float` |
| `ui_gauge` untuk suhu | `ui-gauge` "Suhu", rentang 0-50 °C |
| `ui_switch` relay `iot/[NIM]/aktuator/relay` | `ui-switch` "Relay", On = `ON`, Off = `OFF` |
| `ui_slider` PWM 0-255 `iot/[NIM]/aktuator/pwm` | `ui-slider` "PWM", 0-255, kirim saat dilepas |
| ESP32: suhu DHT22 tiap 3 detik | `esp32_kontrol.ino`, `INTERVAL_MS = 3000` |
| ESP32: relay `ON`/`OFF` di GPIO 26 | `handleRelay()` |
| ESP32: PWM di GPIO 2 | `handlePwm()`, LEDC 8 bit |
| Feedback status (materi bagian 5) | `iot/[NIM]/status/relay` dan `.../status/pwm` (retained) |

Soal menyebut `ui_gauge`, `ui_switch`, `ui_slider` (dashboard klasik). Flow ini memakai **Dashboard 2.0** (`@flowfuse/node-red-dashboard`). Namanya `ui-gauge`, `ui-switch`, `ui-slider`, fungsinya sama.

NIM pada topik: `2210010403`.

## Isi folder

```
flow-kontrol-jarak-jauh.json     flow Node-RED (hasil ekspor)
esp32_kontrol/esp32_kontrol.ino  kode ESP32
iot_device.py                    simulator Python (pengganti ESP32)
docs/                            screenshot + skrip video
```

## Prasyarat

- Mosquitto berjalan di `localhost:1883`
- Node-RED dengan palet **@flowfuse/node-red-dashboard** (Menu, Manage palette, Install)
- Python 3 dengan paho-mqtt 2.x: `py -m pip install paho-mqtt`

## Cara menjalankan (Windows)

1. Jalankan Node-RED: `node-red`
2. Buka `http://localhost:1880`, menu, **Import**, pilih `flow-kontrol-jarak-jauh.json`, **Deploy**.
3. Jalankan simulator: `py iot_device.py`
4. Buka dashboard: **http://localhost:1880/kontrol**

### Jika Node-RED sudah punya dashboard lain

Dashboard 2.0 **hanya mendukung satu `ui-base`**. Kalau di Node-RED sudah ada dashboard (misalnya "My Dashboard" dari Flow 1), halaman akan menampilkan *"We currently do not support multiple ui-base nodes"*. Solusi tanpa menghapus dashboard lama:

1. Double-click widget **Relay**, klik ikon pensil di samping *Group*, lalu pensil di samping *Page*.
2. Ubah **UI** menjadi dashboard yang sudah ada ("My Dashboard"). Ubah **Path** menjadi `/kontrol`. Klik Update.
3. Menu, **Configuration nodes**, hapus `ui-base` bernama "Kontrol Jarak Jauh". Deploy.

Alamat dashboard menjadi **http://localhost:1880/dashboard/kontrol**.

## Cara memverifikasi

Setelah flow di-Deploy dan `py iot_device.py` berjalan:

| Aksi | Hasil yang diharapkan |
|---|---|
| Lihat gauge | Suhu berubah tiap 3 detik (24-32 °C) |
| Klik switch **Relay** | Terminal: `Relay GPIO 26 -> HIGH (relay ON)`. Status Relay menjadi ON |
| Geser slider **PWM**, lalu lepas | Terminal: `PWM GPIO 2 -> n/255 (xx%)`. Status PWM menjadi n |
| `mosquitto_pub -t "iot/2210010403/aktuator/relay" -m "OFF"` | Switch bergeser sendiri ke OFF (sinkronisasi dari perangkat) |
| Perintah tidak valid (`BLAH`, atau PWM `999`) | Ditolak di terminal, status tidak berubah |

Video demo (maks. 60 detik): `docs/video-demo.mp4`

**Catatan:** `esp32_kontrol.ino` belum dijalankan di papan ESP32. Kode ini hanya dicek kompilasinya (0 error, 0 warning) terhadap header asli `PubSubClient` dan `DHT sensor library` untuk ESP32 core 2.x dan 3.x. Logikanya sama dengan `iot_device.py`, yang dipakai untuk demo.

## ESP32 asli

Pengkabelan:

| Komponen | Pin ESP32 |
|---|---|
| DHT22 (data) | GPIO 4 (pull-up 10k ke 3V3 jika tanpa modul) |
| Relay, atau LED + resistor 220 ohm | GPIO 26 |
| LED PWM + resistor 220 ohm | GPIO 2 |

Library (Library Manager): **PubSubClient**, **DHT sensor library**, **Adafruit Unified Sensor**.

Di `esp32_kontrol.ino` ubah `WIFI_SSID`, `WIFI_PASS`, dan `MQTT_HOST`. `MQTT_HOST` adalah **IP komputer** (lihat dengan `ipconfig`), bukan `localhost`. Modul relay yang aktif LOW: ubah `RELAY_ACTIVE_HIGH` menjadi `false`.

Mosquitto 2.x secara bawaan hanya menerima koneksi dari komputer itu sendiri. Agar ESP32 bisa tersambung, tambahkan di `C:\Program Files\mosquitto\mosquitto.conf`:

```
listener 1883
allow_anonymous true
```

Restart service (CMD Administrator): `net stop mosquitto` lalu `net start mosquitto`. Izinkan port 1883 di Windows Firewall. `allow_anonymous true` hanya untuk praktikum, aktifkan autentikasi untuk penggunaan nyata.

## Troubleshooting

| Gejala | Penyebab | Solusi |
|---|---|---|
| Dashboard menampilkan pesan *multiple ui-base* | Sudah ada dashboard lain | Ikuti bagian "Jika Node-RED sudah punya dashboard lain" |
| Gauge tidak bergerak | Simulator belum jalan, atau topik berbeda | Cek `py iot_device.py` dan topik `mqtt in` |
| Switch tidak mengontrol | `ON`/`OFF` tidak cocok | Cek On/Off value pada `ui-switch` |
| Node `mqtt` selalu reconnect | `clientid` ganda | Tiap klien harus punya `clientid` unik |
| `Connection refused` dari ESP32 | Mosquitto hanya lokal | Tambah `listener 1883` lalu restart service |
