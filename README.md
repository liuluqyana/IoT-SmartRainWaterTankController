# Smart Rainwater Tank Controller

## Struktur proyek

```text
Smart_Rainwater_Tank_Controller/
├── app.py                         # Backend Flask: API dan logika AUTO/MANUAL
├── templates/
│   └── index.html                 # Struktur dashboard 2 tangki
├── static/
│   ├── style.css                  # Warna, ilustrasi, gelombang, gelembung
│   └── script.js                  # Polling status dan tombol kontrol
├── esp32/
│   └── smart_tank_esp32.ino       # Firmware dari file .ino pengguna
├── tests/
│   └── test_logic.py              # Uji logika dan endpoint
└── requirements.txt
```

## Menjalankan (Windows PowerShell)

1. Ekstrak ZIP, buka terminal di folder yang berisi `app.py`.
2. Jalankan `python -m pip install -r requirements.txt`.
3. Set token Blynk (jika ingin cloud):
   ```powershell
   $env:BLYNK_AUTH_TOKEN="ISI_TOKEN_PERANGKAT_BLYNK"
   $env:BLYNK_HOST="blynk.cloud"
   ```
4. Jalankan `python app.py`.
5. Buka `http://127.0.0.1:5000/`.

## ESP32

- Kode `.ino` berada di `esp32/smart_tank_esp32.ino`.
- Isi `WIFI_PASS` dengan sandi WiFi sendiri (disengaja tidak disertakan di ZIP).
- SSID disalin dari file sumber yang diberikan; ganti jika berubah.
- Cocokkan `SERVER_URL` dengan IPv4 laptop terkini (cek `ipconfig`).
- Firmware terlampir adalah *salinan sketch pengguna*; bukan firmware baru yang disinkron ulang dengan backend.
- USB masih dipakai untuk upload, daya, dan Serial Monitor; komunikasi Flask pada sketch ini menggunakan WiFi HTTP.

## Dashboard

- `templates/index.html`: ilustrasi 2 tangki dan informasi status.
- `static/style.css`: animasi gelombang, gelembung ketika valve mengisi, kenaikan air halus, warna normal/80%/90%.
- `static/script.js`: membaca `/api/status` setiap 2 detik; tombol mengirim ke `/api/control`.
- Semua perubahan layout bisa dilakukan tanpa menyentuh fungsi pengendalian dalam `app.py`.

## Endpoint (tidak diganti)

- `POST /api/data`: menerima `{"d1":10,"d2":10}` dan mengembalikan `{"valve1":1,"valve2":0}` pada mode AUTO dengan sensor valid.
- `GET /api/status`: menyediakan data dashboard.
- `POST /api/control`: menerima nilai `mode`, `m1`, atau `m2` (0/1).

## Blynk datastream (sesuai backend)

V0 persen T1; V1 persen T2; V2 mode; V3/V4 manual; V5/V6 status valve; V7 teks status; V8/V9 volume.

## Tes

`python -m unittest discover -s tests -v`

**Keselamatan:** Untuk pengujian logic/relay awal, lepaskan adaptor solenoid. Jangan mengandalkan firmware saja sebagai perlindungan luapan; gunakan pengaman fisik dan kalibrasi jarak sensor ke dasar.
