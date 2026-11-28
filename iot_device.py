"""
Simulator ESP32 - Pertemuan 10 (Kontrol Jarak Jauh Web/Mobile).

Fungsi (sama dengan firmware esp32_kontrol.ino):
1. Publish suhu setiap 3 detik            -> iot/<NIM>/sensor/suhu
2. Subscribe perintah relay (ON/OFF)      -> iot/<NIM>/aktuator/relay   (GPIO 26)
3. Subscribe perintah PWM (0-255)         -> iot/<NIM>/aktuator/pwm     (GPIO 2)
4. Publish status nyata sebagai feedback  -> iot/<NIM>/status/relay, iot/<NIM>/status/pwm

Jalankan:  py iot_device.py
Butuh:     py -m pip install paho-mqtt   (versi 2.x)
"""
import random
import threading
import time

import paho.mqtt.client as mqtt

# ================= KONFIGURASI =================
NIM = "2210010403"
MQTT_BROKER = "localhost"      # Mosquitto lokal
MQTT_PORT = 1883
MQTT_CLIENT_ID = f"PythonDevice-{NIM}"
INTERVAL_PUBLISH = 3           # detik

TOPIC_SUHU = f"iot/{NIM}/sensor/suhu"
TOPIC_RELAY = f"iot/{NIM}/aktuator/relay"
TOPIC_PWM = f"iot/{NIM}/aktuator/pwm"
TOPIC_STATUS_RELAY = f"iot/{NIM}/status/relay"
TOPIC_STATUS_PWM = f"iot/{NIM}/status/pwm"

RELAY_PIN = 26
PWM_PIN = 2

# ================= STATE PERANGKAT =================
state_lock = threading.Lock()
relay_state = "OFF"
pwm_value = 0
suhu_sekarang = 27.0


def publish_status(client):
    """Kirim status nyata (retained) supaya dashboard selalu sinkron, termasuk setelah restart."""
    with state_lock:
        r, p = relay_state, pwm_value
    client.publish(TOPIC_STATUS_RELAY, r, qos=0, retain=True)
    client.publish(TOPIC_STATUS_PWM, str(p), qos=0, retain=True)
    print(f"[MQTT] Status -> relay={r}, pwm={p}")


# ================= CALLBACK MQTT =================
def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code.is_failure:
        print(f"[MQTT] Gagal terhubung: {reason_code}")
        return
    print("[MQTT] Terhubung ke broker")
    # subscribe di on_connect supaya otomatis diulang setiap reconnect
    client.subscribe([(TOPIC_RELAY, 0), (TOPIC_PWM, 0)])
    print(f"[MQTT] Subscribe: {TOPIC_RELAY}")
    print(f"[MQTT] Subscribe: {TOPIC_PWM}")
    publish_status(client)


def on_disconnect(client, userdata, flags, reason_code, properties):
    print(f"[MQTT] Terputus ({reason_code}). Mencoba reconnect...")


def handle_relay(client, payload):
    global relay_state
    if payload in ("ON", "1"):
        new = "ON"
    elif payload in ("OFF", "0"):
        new = "OFF"
    else:
        print(f"[AKTUATOR] Perintah relay tidak dikenal: {payload!r}")
        return
    with state_lock:
        relay_state = new
    level = "HIGH" if new == "ON" else "LOW"
    print(f"[AKTUATOR] Relay GPIO {RELAY_PIN} -> {level} (relay {new})")
    publish_status(client)


def handle_pwm(client, payload):
    global pwm_value
    try:
        value = int(float(payload))
    except ValueError:
        print(f"[AKTUATOR] Nilai PWM bukan angka: {payload!r}")
        return
    if not 0 <= value <= 255:
        print(f"[AKTUATOR] Nilai PWM di luar 0-255: {value}")
        return
    with state_lock:
        pwm_value = value
    persen = round(value / 255 * 100)
    bar = "#" * (persen // 5)
    print(f"[AKTUATOR] PWM GPIO {PWM_PIN} -> {value}/255 ({persen}%) [{bar:<20}]")
    publish_status(client)


def on_message(client, userdata, msg):
    payload = msg.payload.decode("utf-8", errors="replace").strip()
    print(f"[MQTT] Pesan masuk [{msg.topic}]: {payload}")
    if msg.topic == TOPIC_RELAY:
        handle_relay(client, payload)
    elif msg.topic == TOPIC_PWM:
        handle_pwm(client, payload)


# ================= SENSOR (SIMULASI DHT22) =================
def baca_suhu():
    """Simulasi DHT22: suhu bergeser pelan di kisaran 24-32 derajat C."""
    global suhu_sekarang
    suhu_sekarang += random.uniform(-0.5, 0.5)
    suhu_sekarang = min(32.0, max(24.0, suhu_sekarang))
    return round(suhu_sekarang, 1)


def publish_loop(client):
    """Thread terpisah supaya publish sensor tidak memblokir penerimaan perintah."""
    while True:
        try:
            if client.is_connected():
                suhu = baca_suhu()
                client.publish(TOPIC_SUHU, str(suhu), qos=0)
                print(f"[SENSOR] Publish suhu: {TOPIC_SUHU} -> {suhu} C")
        except Exception as exc:  # thread tidak boleh mati diam-diam
            print(f"[SENSOR] Error: {exc}")
        time.sleep(INTERVAL_PUBLISH)


# ================= MAIN =================
def main():
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=MQTT_CLIENT_ID)
    client.on_connect = on_connect
    client.on_message = on_message
    client.on_disconnect = on_disconnect
    client.reconnect_delay_set(min_delay=1, max_delay=30)

    print(f"[MQTT] Menghubungkan ke {MQTT_BROKER}:{MQTT_PORT} ...")
    # connect_async: tetap mencoba terus walau broker belum menyala saat skrip dimulai
    client.connect_async(MQTT_BROKER, MQTT_PORT, keepalive=60)
    client.loop_start()

    threading.Thread(target=publish_loop, args=(client,), daemon=True).start()

    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        print("\n[MAIN] Menghentikan program...")
    finally:
        client.loop_stop()
        client.disconnect()


if __name__ == "__main__":
    main()
