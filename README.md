# Smart Rain Water Tank Controller

### Sistem Monitoring dan Pengendalian Penampungan Air Hujan Berbasis IoT

Smart Rain Water Tank Controller merupakan proyek Internet of Things (IoT) yang dirancang untuk memantau ketinggian air dan mengontrol distribusi air pada dua tangki penampungan secara otomatis maupun manual.

Sistem ini mengintegrasikan mikrokontroler **ESP32**, sensor ultrasonik **HC-SR04**, relay, dan solenoid valve dengan **Flask Web Server** serta **Blynk Cloud** untuk monitoring secara real-time.

## Fitur Utama

- Monitoring ketinggian, persentase, dan estimasi volume air pada dua tangki.
- Pengendalian dua solenoid valve menggunakan relay.
- Mode pengoperasian otomatis dan manual.
- Peringatan ketika ketinggian air mencapai 80%.
- Pengalihan atau penghentian aliran ketika mencapai batas 90%.
- Dashboard monitoring berbasis web menggunakan Flask.
- Integrasi Blynk Cloud untuk monitoring dan kontrol.
- Komunikasi ESP32 dan Flask menggunakan REST API.

## Teknologi dan Komponen

### Hardware

- ESP32
- 2 sensor ultrasonik HC-SR04
- Relay 2 channel
- 2 solenoid valve
- 2 tangki penampungan
- Selang dan T-connector

### Software

- Arduino IDE (C++)
- Python Flask
- HTML, CSS, JavaScript
- Blynk Cloud
- REST API

## Cara Kerja Sistem

1. Sensor ultrasonik membaca ketinggian air pada masing-masing tangki.
2. ESP32 mengirimkan data sensor ke server Flask melalui REST API.
3. Flask memproses data berdasarkan mode pengoperasian dan batas ketinggian air.
4. Pada mode otomatis, sistem memprioritaskan pengisian Tangki 1.
5. Ketika Tangki 1 mencapai 90%, aliran dialihkan menuju Tangki 2 apabila kapasitasnya masih tersedia.
6. Pengisian dihentikan ketika tangki mencapai batas yang ditentukan.
7. Informasi ketinggian air dan status valve ditampilkan melalui dashboard web dan Blynk Cloud.

## Monitoring Sistem

Dashboard menampilkan informasi berikut:

- Persentase air pada kedua tangki.
- Ketinggian air dalam sentimeter.
- Estimasi volume air.
- Status sensor dan solenoid valve.
- Mode pengoperasian otomatis atau manual.

## Anggota Kelompok

| Nama | NIM |
|---|---|
| Anindya Bintarti | 123240197 |
| Alya Choirunnisa | 123240213 |
| Liu Luqyana | 12340223 |

## Informasi Proyek

**Mata Kuliah:** Internet of Things (IoT)  
**Program Studi:** Informatika  
**Universitas:** UPN “Veteran” Yogyakarta
