
"""
SMART RAIN WATER TANK CONTROLLER

ESP32 -> Flask -> Blynk Cloud

Install:
    pip install flask requests

Jalankan:
    python app.py

Blynk:
V0 = Persentase Tangki 1
V1 = Persentase Tangki 2
V2 = Mode (0 AUTO, 1 MANUAL)
V3 = Tombol manual Valve 1
V4 = Tombol manual Valve 2
V5 = Status Valve 1
V6 = Status Valve 2
V7 = Status sistem
V8 = Volume Tangki 1
V9 = Volume Tangki 2
"""

import math
import threading
import time

import requests
from flask import Flask, jsonify, render_template, request


# ============================================
# 1. KONFIGURASI BLYNK
# ============================================

BLYNK_TEMPLATE_ID = "TMPL6Ilc0gbBY"
BLYNK_TEMPLATE_NAME = "trialTank"

BLYNK_TOKEN = "bFYVCAmsY4p7auryjtJhTxuGMKP5Q5-K"
BLYNK_HOST = "blynk.cloud"

BLYNK_EVENT_T1 = "tank1_warning"
BLYNK_EVENT_T2 = "tank2_warning"

# ============================================
# 2. KONFIGURASI TANGKI
# ============================================

TANK_HEIGHT = 13.0
TANK_DIAMETER = 9.0
SENSOR_OFFSET = 3.0

SENSOR_BOTTOM = TANK_HEIGHT + SENSOR_OFFSET

WARN_PCT = 80.0
FULL_PCT = 90.0

MIN_DISTANCE = 2.5
MAX_DISTANCE = 18.0

STALE_SECONDS = 10.0
BLYNK_POLL_SECONDS = 4.0


# ============================================
# 3. MAPPING DATASTREAM BLYNK
# ============================================

PIN = {
    "L1": "v0",
    "L2": "v1",
    "MODE": "v2",
    "M1": "v3",
    "M2": "v4",
    "V1": "v5",
    "V2": "v6",
    "STATUS": "v7",
    "VOL1": "v8",
    "VOL2": "v9",
}


# ============================================
# 4. FLASK
# ============================================

app = Flask(__name__)

lock = threading.Lock()


# ============================================
# 5. STATUS SISTEM
# ============================================

state = {
    # 0 = AUTO
    # 1 = MANUAL
    "mode": 0,

    # Tombol manual
    "m1": 0,
    "m2": 0,

    # Status tangki
    "full1": False,
    "full2": False,

    # Peringatan
    "warn1": False,
    "warn2": False,

    # Data monitoring
    "data": {},

    # Waktu data terakhir diterima
    "updated": 0.0,

    # Proteksi agar kontrol Flask
    # tidak langsung ditimpa Blynk
    "local_control_until": 0.0,
}


# ============================================
# 6. FUNGSI BLYNK
# ============================================

def blynk_url(endpoint):
    return (
        f"https://{BLYNK_HOST}"
        f"/external/api/{endpoint}"
    )


def blynk_update(values):
    """Kirim beberapa datastream sekaligus."""

    if not BLYNK_TOKEN or not values:
        return False

    try:
        response = requests.get(
            blynk_url("batch/update"),
            params={
                "token": BLYNK_TOKEN,
                **values
            },
            timeout=3
        )

        response.raise_for_status()
        return True

    except requests.RequestException as exc:
        print(
            "[BLYNK] Gagal mengirim:",
            exc,
            flush=True
        )
        return False


def blynk_read_controls():
    """Baca V2, V3, V4 dari Blynk Cloud."""

    if not BLYNK_TOKEN:
        return None

    try:
        # getAll menghasilkan JSON dengan
        # nilai datastream yang tersimpan.
        response = requests.get(
            blynk_url("getAll"),
            params={
                "token": BLYNK_TOKEN
            },
            timeout=3
        )

        response.raise_for_status()

        raw = response.json()

        if not isinstance(raw, dict):
            return None

        controls = {}

        mapping = {
            "mode": PIN["MODE"],
            "m1": PIN["M1"],
            "m2": PIN["M2"],
        }

        for key, pin in mapping.items():

            # Jika salah satu kontrol belum
            # memiliki nilai, jangan menimpa
            # kontrol lokal Flask.
            if pin not in raw:
                return None

            value = int(float(raw[pin]))

            if value not in (0, 1):
                return None

            controls[key] = value

        return controls

    except (
        requests.RequestException,
        TypeError,
        ValueError,
        OverflowError
    ) as exc:

        print(
            "[BLYNK] Gagal membaca kontrol:",
            exc,
            flush=True
        )

        return None


def blynk_event(code, description):
    """Kirim event peringatan ke Blynk."""

    if not BLYNK_TOKEN:
        return False

    try:
        response = requests.get(
            blynk_url("logEvent"),
            params={
                "token": BLYNK_TOKEN,
                "code": code,
                "description": description
            },
            timeout=3
        )

        response.raise_for_status()
        return True

    except requests.RequestException as exc:
        print(
            "[BLYNK] Event gagal:",
            exc,
            flush=True
        )
        return False


# ============================================
# 7. PERHITUNGAN LEVEL AIR
# ============================================

def calc_level(distance):
    """
    Menghitung:
      Tinggi air (cm)
      Persentase air (%)
      Volume air (mL)

    Return None ketika sensor invalid.
    """

    try:
        distance = float(distance)

    except (TypeError, ValueError):
        return None

    if not math.isfinite(distance):
        return None

    if not (
        MIN_DISTANCE <= distance <= MAX_DISTANCE
    ):
        return None

    # Tinggi air dari dasar tangki
    height = SENSOR_BOTTOM - distance

    height = max(
        0.0,
        min(TANK_HEIGHT, height)
    )

    # Persentase ketinggian
    pct = (
        height / TANK_HEIGHT
    ) * 100.0

    # Volume tabung
    # cm3 sama dengan mL
    radius = TANK_DIAMETER / 2.0

    volume = (
        math.pi * radius * radius * height
    )

    return height, pct, volume


# ============================================
# 8. LOGIKA AUTO DAN MANUAL
# ============================================

def decide_valves(mode, m1, m2, pct1, pct2):

    # ========================================
    # MODE AUTO
    # ========================================

    if mode == 0:

        # Sensor 1 error:
        # prioritas pengisian tidak diketahui
        # sehingga semua valve ditutup.
        if pct1 is None:
            return 0, 0

        # Prioritas Tangki 1.
        # Sensor 2 error tidak menghalangi
        # pengisian Tangki 1.
        if pct1 < FULL_PCT:
            return 1, 0

        # Tangki 1 sudah 90%.
        # Selanjutnya isi Tangki 2 jika valid
        # dan belum mencapai 90%.
        if (
            pct2 is not None
            and pct2 < FULL_PCT
        ):
            return 0, 1

        # Kedua tangki penuh atau
        # T1 penuh tetapi T2 error.
        return 0, 0

    # ========================================
    # MODE MANUAL
    # ========================================

    # Dilarang membuka dua valve bersama.
    if m1 and m2:
        return 0, 0

    # Valve 1 hanya boleh ON jika
    # Sensor 1 valid dan T1 <90%.
    v1 = int(
        bool(m1)
        and pct1 is not None
        and pct1 < FULL_PCT
    )

    # Valve 2 hanya boleh ON jika
    # kedua sensor valid dan T2 <90%.
    v2 = int(
        bool(m2)
        and pct1 is not None
        and pct2 is not None
        and pct2 < FULL_PCT
    )

    return v1, v2


# ============================================
# 9. API SENSOR ESP32
# ============================================

@app.post("/api/data")
def api_data():

    body = request.get_json(silent=True)

    if (
        not isinstance(body, dict)
        or "d1" not in body
        or "d2" not in body
    ):
        return jsonify(
            valve1=0,
            valve2=0,
            error="d1 dan d2 wajib dikirim"
        ), 400

    # Pembacaan sensor
    t1 = calc_level(body["d1"])
    t2 = calc_level(body["d2"])

    pct1 = t1[1] if t1 else None
    pct2 = t2[1] if t2 else None

    with lock:

        # ====================================
        # STATUS PENUH
        # ====================================

        state["full1"] = (
            pct1 is not None
            and pct1 >= FULL_PCT
        )

        state["full2"] = (
            pct2 is not None
            and pct2 >= FULL_PCT
        )

        # ====================================
        # KEPUTUSAN VALVE
        # ====================================

        valve1, valve2 = decide_valves(
            state["mode"],
            state["m1"],
            state["m2"],
            pct1,
            pct2
        )

        # ====================================
        # PERINGATAN 80%
        # ====================================

        warn1 = (
            pct1 is not None
            and pct1 >= WARN_PCT
        )

        warn2 = (
            pct2 is not None
            and pct2 >= WARN_PCT
        )

        state["warn1"] = warn1
        state["warn2"] = warn2

        # ====================================
        # STATUS SISTEM
        # ====================================

        mode_text = (
            "AUTO"
            if state["mode"] == 0
            else "MANUAL"
        )

        if pct1 is None:
            note = (
                "Sensor 1 ERROR - "
                "Semua valve TUTUP"
            )

        elif (
            state["mode"] == 1
            and state["m1"]
            and state["m2"]
        ):
            note = (
                "Dua valve manual ON ditolak"
            )

        elif valve1:
            note = (
                "Mengisi Tangki 1 - "
                "Valve 1 BUKA"
            )

        elif valve2:
            note = (
                "Mengisi Tangki 2 - "
                "Valve 2 BUKA"
            )

        elif (
            state["full1"]
            and state["full2"]
        ):
            note = (
                "Kedua tangki penuh - "
                "Semua valve TUTUP"
            )

        elif pct2 is None:
            note = (
                "Sensor 2 ERROR - "
                "Valve 2 TUTUP"
            )

        else:
            note = (
                "Pengisian berhenti - "
                "Semua valve TUTUP"
            )

        status_text = f"{mode_text} | {note}"

        if warn1:
            status_text += " | Tangki 1 >=80%"

        if warn2:
            status_text += " | Tangki 2 >=80%"

        if pct2 is None:
            status_text += " | Sensor 2 ERROR"

        # ====================================
        # DATA DASHBOARD
        # ====================================

        data = {
            "l1": (
                round(pct1, 1)
                if pct1 is not None
                else None
            ),

            "l2": (
                round(pct2, 1)
                if pct2 is not None
                else None
            ),

            "h1": (
                round(t1[0], 2)
                if t1
                else None
            ),

            "h2": (
                round(t2[0], 2)
                if t2
                else None
            ),

            "vol1": (
                round(t1[2])
                if t1
                else None
            ),

            "vol2": (
                round(t2[2])
                if t2
                else None
            ),

            # Status perintah yang akan
            # dikirim Flask ke ESP32.
            "valve1": valve1,
            "valve2": valve2,

            "mode": state["mode"],
            "m1": state["m1"],
            "m2": state["m2"],

            "status": status_text
        }

        state["data"] = data
        state["updated"] = time.time()

    # Output terminal Flask
    print(
        f"[ESP32] "
        f"T1={data['l1']}% "
        f"T2={data['l2']}% "
        f"V1={'BUKA' if valve1 else 'TUTUP'} "
        f"V2={'BUKA' if valve2 else 'TUTUP'} "
        f"| {mode_text}",
        flush=True
    )

    # Respons langsung ke ESP32.
    # Tidak menunggu Blynk Cloud.
    return jsonify(
        valve1=valve1,
        valve2=valve2
    )


# ============================================
# 10. API STATUS DASHBOARD
# ============================================

@app.get("/api/status")
def api_status():

    with lock:

        data = dict(state["data"])

        age = (
            round(
                time.time() - state["updated"],
                1
            )
            if state["updated"]
            else None
        )

        if not data:
            data = {
                "l1": None,
                "l2": None,
                "h1": None,
                "h2": None,
                "vol1": None,
                "vol2": None,
                "valve1": 0,
                "valve2": 0,
                "status": "Menunggu data ESP32"
            }

        # Selalu tampilkan mode/tombol terbaru.
        data["mode"] = state["mode"]
        data["m1"] = state["m1"]
        data["m2"] = state["m2"]

        data["age"] = age

        # Jika ESP32 tidak mengirim data.
        if (
            age is None
            or age > STALE_SECONDS
        ):
            data["status"] = (
                "DATA ESP32 TIDAK TERBARU"
            )

            # Status aman untuk dashboard.
            # Bukan pembacaan fisik katup.
            data["valve1"] = 0
            data["valve2"] = 0

    return jsonify(data)


# ============================================
# 11. API KONTROL DASHBOARD FLASK
# ============================================

@app.post("/api/control")
def api_control():

    body = request.get_json(silent=True)

    keys = ("mode", "m1", "m2")

    if (
        not isinstance(body, dict)
        or not any(k in body for k in keys)
    ):
        return jsonify(
            ok=False,
            error="Perintah mode/m1/m2 diperlukan"
        ), 400

    changes = {}

    for key in keys:

        if key in body:
            value = body[key]

            if (
                type(value) is not int
                or value not in (0, 1)
            ):
                return jsonify(
                    ok=False,
                    error=f"{key} harus 0 atau 1"
                ), 400

            changes[key] = value

    # ====================================
    # SIMPAN KONTROL
    # ====================================

    with lock:

        state.update(changes)

        state["local_control_until"] = (
            time.monotonic() + 10.0
        )

        # Update mode/tombol.
        # Valve baru berubah pada siklus
        # komunikasi ESP32 berikutnya.
        if state["data"]:
            for key in changes:
                state["data"][key] = (
                    state[key]
                )

    # ====================================
    # SINKRON KONTROL KE BLYNK
    # ====================================

    if BLYNK_TOKEN:

        mapping = {
            "mode": "MODE",
            "m1": "M1",
            "m2": "M2"
        }

        values = {
            PIN[mapping[key]]: value
            for key, value in changes.items()
        }

        threading.Thread(
            target=blynk_update,
            args=(values,),
            daemon=True
        ).start()

    return jsonify(
        ok=True,
        **changes
    )


# ============================================
# 12. SINKRONISASI BLYNK CLOUD
# ============================================

def cloud_worker():

    last_warn1 = False
    last_warn2 = False

    while True:

        try:

            if BLYNK_TOKEN:

                # =================================
                # BACA TOMBOL DARI BLYNK
                # =================================

                controls = blynk_read_controls()

                if controls is not None:

                    with lock:

                        if (
                            time.monotonic()
                            >= state["local_control_until"]
                        ):
                            state["mode"] = (
                                controls["mode"]
                            )

                            state["m1"] = (
                                controls["m1"]
                            )

                            state["m2"] = (
                                controls["m2"]
                            )

                # =================================
                # AMBIL SNAPSHOT DATA ESP32
                # =================================

                with lock:

                    snapshot = dict(
                        state["data"]
                    )

                    updated = state["updated"]

                    warn1 = state["warn1"]
                    warn2 = state["warn2"]

                fresh = (
                    updated > 0
                    and time.time() - updated
                    <= STALE_SECONDS
                )

                # =================================
                # ESP32 ONLINE
                # =================================

                if fresh:

                    values = {
                        PIN["V1"]: (
                            snapshot["valve1"]
                        ),

                        PIN["V2"]: (
                            snapshot["valve2"]
                        ),

                        PIN["STATUS"]: (
                            snapshot["status"]
                        )
                    }

                    # Data level dan volume.
                    for n in (1, 2):

                        if (
                            snapshot.get(f"l{n}")
                            is not None
                        ):

                            values[
                                PIN[f"L{n}"]
                            ] = snapshot[f"l{n}"]

                            values[
                                PIN[f"VOL{n}"]
                            ] = snapshot[f"vol{n}"]

                    blynk_update(values)

                    # =================================
                    # NOTIFIKASI 80%
                    # =================================

                    # Kirim event hanya ketika
                    # baru melewati batas 80%.
                    if warn1 and not last_warn1:

                        blynk_event(
                            BLYNK_EVENT_T1,
                            "Tangki 1 mencapai 80%"
                        )

                    if warn2 and not last_warn2:

                        blynk_event(
                            BLYNK_EVENT_T2,
                            "Tangki 2 mencapai 80%"
                        )

                    last_warn1 = warn1
                    last_warn2 = warn2

                # =================================
                # ESP32 OFFLINE
                # =================================

                else:

                    blynk_update({
                        PIN["V1"]: 0,
                        PIN["V2"]: 0,
                        PIN["STATUS"]: (
                            "ESP32 offline"
                        )
                    })

                    last_warn1 = False
                    last_warn2 = False

        except Exception as exc:

            print(
                "[BLYNK WORKER] Error:",
                exc,
                flush=True
            )

        time.sleep(BLYNK_POLL_SECONDS)


# ============================================
# 13. HALAMAN DASHBOARD
# ============================================

@app.get("/")
def index():

    return render_template(
        "index.html"
    )


# ============================================
# 14. MENJALANKAN SERVER
# ============================================

if __name__ == "__main__":

    # Jalankan sinkronisasi Blynk
    # tanpa menghambat ESP32.
    threading.Thread(
        target=cloud_worker,
        daemon=True
    ).start()

    print()
    print("===================================")
    print(" SMART RAIN WATER TANK CONTROLLER")
    print("===================================")
    print("Flask          : STARTING")
    print("Blynk Worker   : STARTING")
    print("Mode Awal      : AUTO")
    print("Prioritas      : Tangki 1 -> 2")
    print("Peringatan     : 80%")
    print("Batas Penuh    : 90%")
    print("Port           : 5000")
    print("===================================")
    print()

    app.run(
        host="0.0.0.0",
        port=5000,
        debug=False,
        threaded=True
    )
