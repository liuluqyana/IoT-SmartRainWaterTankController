#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <math.h>

// =====================================================
// SMART RAIN WATER TANK CONTROLLER
// ESP32 + 2 HC-SR04 + DOUBLE RELAY + 2 SOLENOID
// Flask + Blynk (melalui Flask)
// =====================================================


// =====================================================
// 1. WIFI DAN FLASK
// =====================================================

const char* WIFI_SSID = "liuuu";
const char* WIFI_PASS = "luqyana12";

const char* SERVER_URL =
  "http://192.168.1.29:5000/api/data";


// =====================================================
// 2. PIN SENSOR
// =====================================================

// Tangki 1
#define TRIG1 18
#define ECHO1 32

// Tangki 2
#define TRIG2 19
#define ECHO2 33


// =====================================================
// 3. PIN RELAY DOUBLE 5V
// =====================================================

// Sesuai kode asli kamu
#define RELAY1 25
#define RELAY2 23

// Relay aktif LOW
const bool RELAY1_ACTIVE_LOW = true;
const bool RELAY2_ACTIVE_LOW = true;


// =====================================================
// 4. UKURAN TANGKI
// =====================================================

const float TANK_HEIGHT_CM = 13.0f;
const float TANK_DIAMETER_CM = 9.0f;

// Sensor 3 cm di atas bibir tangki
const float SENSOR_OFFSET_CM = 3.0f;

const float SENSOR_BOTTOM_CM =
  TANK_HEIGHT_CM + SENSOR_OFFSET_CM;

// Batas penuh
const float WARNING_PERCENT = 80.0f;
const float FULL_PERCENT = 90.0f;


// =====================================================
// 5. SENSOR DAN INTERVAL
// =====================================================

const float MIN_DISTANCE_CM = 2.5f;
const float MAX_DISTANCE_CM = 30.0f;

const unsigned long READ_INTERVAL_MS = 1000UL;
const unsigned long WIFI_RETRY_MS = 8000UL;

const unsigned long HTTP_TIMEOUT_MS = 5000UL;
const unsigned long ECHO_TIMEOUT_US = 30000UL;

const unsigned long SENSOR_GAP_MS = 70UL;

const int SAMPLE_COUNT = 5;
const int MIN_VALID_SAMPLES = 3;


// =====================================================
// 6. MODE SISTEM
// =====================================================

enum SystemMode {
  MODE_AUTO,
  MODE_FLASK,
  MODE_TEST,
  MODE_OFF
};

SystemMode currentMode = MODE_AUTO;

// 0 = kedua relay OFF
// 1 = Relay 1 ON
// 2 = Relay 2 ON

int testRelay = 0;


// =====================================================
// 7. VARIABEL SENSOR
// =====================================================

float distance1 = -1.0f;
float distance2 = -1.0f;

float height1 = -1.0f;
float height2 = -1.0f;

float percent1 = -1.0f;
float percent2 = -1.0f;

bool sensor1Valid = false;
bool sensor2Valid = false;


// =====================================================
// 8. STATUS SISTEM
// =====================================================

bool valve1Open = false;
bool valve2Open = false;

bool flaskConnected = false;

int httpStatus = 0;

unsigned long lastRead = 0;
unsigned long lastWiFiTry = 0;


// =====================================================
// 9. KONTROL RELAY
// =====================================================

void writeRelay(
  int pin,
  bool activeLow,
  bool on
) {

  if (activeLow) {
    digitalWrite(pin, on ? LOW : HIGH);
  }
  else {
    digitalWrite(pin, on ? HIGH : LOW);
  }
}


// =====================================================
// RELAY VALVE 1
// =====================================================

void valve1(bool on) {

  writeRelay(
    RELAY1,
    RELAY1_ACTIVE_LOW,
    on
  );

  valve1Open = on;
}


// =====================================================
// RELAY VALVE 2
// =====================================================

void valve2(bool on) {

  writeRelay(
    RELAY2,
    RELAY2_ACTIVE_LOW,
    on
  );

  valve2Open = on;
}


// =====================================================
// MATIKAN SEMUA RELAY
// =====================================================

void allOff() {

  valve1(false);
  valve2(false);
}


// =====================================================
// AKTIFKAN VALVE
// =====================================================

void applyValves(bool v1, bool v2) {

  // Proteksi kedua valve ON bersamaan
  if (v1 && v2) {

    allOff();

    Serial.println(
      "SAFETY: KEDUA VALVE TIDAK BOLEH ON"
    );

    return;
  }

  // Matikan relay terlebih dahulu
  allOff();

  delay(100);

  // Aktifkan sesuai perintah
  valve1(v1);
  valve2(v2);
}


// =====================================================
// 10. BACA SENSOR ULTRASONIK
// =====================================================

float readSingleDistance(
  int trigPin,
  int echoPin
) {

  digitalWrite(trigPin, LOW);
  delayMicroseconds(5);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);

  digitalWrite(trigPin, LOW);

  unsigned long duration = pulseIn(
    echoPin,
    HIGH,
    ECHO_TIMEOUT_US
  );

  if (duration == 0) {
    return -1.0f;
  }

  float distance =
    duration * 0.0343f / 2.0f;

  if (!isfinite(distance)) {
    return -1.0f;
  }

  if (
    distance < MIN_DISTANCE_CM ||
    distance > MAX_DISTANCE_CM
  ) {
    return -1.0f;
  }

  return distance;
}


// =====================================================
// 11. FILTER MEDIAN SENSOR
// =====================================================

float readFilteredDistance(
  int trigPin,
  int echoPin
) {

  float samples[SAMPLE_COUNT];

  int count = 0;

  for (int i = 0; i < SAMPLE_COUNT; i++) {

    float value = readSingleDistance(
      trigPin,
      echoPin
    );

    if (value >= 0.0f) {

      samples[count] = value;
      count++;
    }

    delay(60);
  }

  if (count < MIN_VALID_SAMPLES) {
    return -1.0f;
  }

  // Sorting nilai
  for (int i = 0; i < count - 1; i++) {

    for (int j = i + 1; j < count; j++) {

      if (samples[j] < samples[i]) {

        float temp = samples[i];

        samples[i] = samples[j];
        samples[j] = temp;
      }
    }
  }

  // Ambil nilai median
  return samples[count / 2];
}


// =====================================================
// 12. HITUNG TINGGI AIR
// =====================================================

float calculateHeight(float distance) {

  if (distance < 0.0f) {
    return -1.0f;
  }

  float height =
    SENSOR_BOTTOM_CM - distance;

  return constrain(
    height,
    0.0f,
    TANK_HEIGHT_CM
  );
}


// =====================================================
// 13. HITUNG PERSENTASE AIR
// =====================================================

float calculatePercent(float height) {

  if (height < 0.0f) {
    return -1.0f;
  }

  return (
    height / TANK_HEIGHT_CM
  ) * 100.0f;
}


// =====================================================
// 14. BACA KEDUA SENSOR
// =====================================================

void readSensors() {

  // Sensor Tangki 1
  distance1 = readFilteredDistance(
    TRIG1,
    ECHO1
  );

  // Jeda antar sensor
  delay(SENSOR_GAP_MS);

  // Sensor Tangki 2
  distance2 = readFilteredDistance(
    TRIG2,
    ECHO2
  );

  // Konversi jarak ke tinggi air
  height1 = calculateHeight(distance1);
  height2 = calculateHeight(distance2);

  // Konversi ke persen
  percent1 = calculatePercent(height1);
  percent2 = calculatePercent(height2);

  // Status validitas sensor
  sensor1Valid = percent1 >= 0.0f;
  sensor2Valid = percent2 >= 0.0f;
}


// =====================================================
// 15. MODE OTOMATIS
// =====================================================

void automaticControl() {

  // Sensor error
  if (!sensor1Valid || !sensor2Valid) {

    allOff();

    Serial.println(
      "AUTO: SENSOR ERROR - VALVE OFF"
    );

    return;
  }

  // Prioritas Tangki 1
  if (percent1 < FULL_PERCENT) {

    applyValves(true, false);

    Serial.println(
      "AUTO: MENGISI TANGKI 1"
    );
  }

  // Tangki 1 penuh, pindah ke Tangki 2
  else if (percent2 < FULL_PERCENT) {

    applyValves(false, true);

    Serial.println(
      "AUTO: MENGISI TANGKI 2"
    );
  }

  // Kedua tangki penuh
  else {

    allOff();

    Serial.println(
      "AUTO: KEDUA TANGKI PENUH"
    );
  }
}


// =====================================================
// 16. MODE TEST RELAY
// =====================================================

void relayTestControl() {

  // TEST RELAY 1
  if (testRelay == 1) {

    applyValves(true, false);

    Serial.println(
      "TEST: RELAY 1 ON"
    );
  }

  // TEST RELAY 2
  else if (testRelay == 2) {

    applyValves(false, true);

    Serial.println(
      "TEST: RELAY 2 ON"
    );
  }

  // OFF
  else {

    allOff();

    Serial.println(
      "TEST: SEMUA RELAY OFF"
    );
  }
}


// =====================================================
// 17. MODE OFF
// =====================================================

void offControl() {

  allOff();
}


// =====================================================
// 18. MEMBACA BOOLEAN JSON
// =====================================================

bool readJsonBool(
  const String &json,
  const char* keyName,
  bool &result
) {

  String key =
    String("\"") + keyName + "\"";

  int position = json.indexOf(key);

  if (position < 0) {
    return false;
  }

  int colon = json.indexOf(
    ':',
    position + key.length()
  );

  if (colon < 0) {
    return false;
  }

  int start = colon + 1;

  // Lewati whitespace
  while (
    start < (int)json.length() &&
    (
      json[start] == ' ' ||
      json[start] == '\n' ||
      json[start] == '\r' ||
      json[start] == '\t'
    )
  ) {
    start++;
  }

  if (start >= (int)json.length()) {
    return false;
  }

  int end = start;

  while (
    end < (int)json.length() &&
    json[end] != ',' &&
    json[end] != '}'
  ) {
    end++;
  }

  String value = json.substring(
    start,
    end
  );

  value.trim();

  if (
    value == "1" ||
    value == "true"
  ) {

    result = true;
    return true;
  }

  if (
    value == "0" ||
    value == "false"
  ) {

    result = false;
    return true;
  }

  return false;
}


// =====================================================
// 19. VALIDASI RESPONS FLASK
// =====================================================

bool parseFlaskResponse(
  const String &response,
  bool &command1,
  bool &command2
) {

  String json = response;

  json.trim();

  if (
    !json.startsWith("{") ||
    !json.endsWith("}")
  ) {
    return false;
  }

  bool ok1 = readJsonBool(
    json,
    "valve1",
    command1
  );

  bool ok2 = readJsonBool(
    json,
    "valve2",
    command2
  );

  return ok1 && ok2;
}


// =====================================================
// 20. KOMUNIKASI FLASK
// =====================================================

void sendToFlask() {

  flaskConnected = false;

  // WiFi putus
  if (WiFi.status() != WL_CONNECTED) {

    allOff();

    httpStatus = 0;

    Serial.println(
      "FLASK: WIFI DISCONNECTED"
    );

    return;
  }

  // Sensor error
  if (!sensor1Valid || !sensor2Valid) {

    allOff();

    Serial.println(
      "FLASK: SENSOR ERROR"
    );

    return;
  }

  // Buat JSON
  String body = "{\"d1\":";

  body += String(distance1, 2);

  body += ",\"d2\":";

  body += String(distance2, 2);

  body += "}";

  // HTTP
  HTTPClient http;

  http.setConnectTimeout(HTTP_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);

  if (!http.begin(SERVER_URL)) {

    allOff();

    httpStatus = 0;

    Serial.println(
      "FLASK: HTTP BEGIN ERROR"
    );

    return;
  }

  http.addHeader(
    "Content-Type",
    "application/json"
  );

  httpStatus = http.POST(body);

  // HTTP gagal
  if (httpStatus != 200) {

    allOff();

    Serial.print(
      "FLASK HTTP ERROR: "
    );

    Serial.println(httpStatus);

    http.end();

    return;
  }

  // Ambil respons
  String response = http.getString();

  http.end();

  Serial.print(
    "FLASK RESPONSE: "
  );

  Serial.println(response);

  // Parsing perintah
  bool command1 = false;
  bool command2 = false;

  if (
    !parseFlaskResponse(
      response,
      command1,
      command2
    )
  ) {

    allOff();

    Serial.println(
      "FLASK: JSON RESPONSE INVALID"
    );

    return;
  }

  flaskConnected = true;

  // Proteksi Tangki 1
  if (percent1 >= FULL_PERCENT) {
    command1 = false;
  }

  // Proteksi Tangki 2
  if (percent2 >= FULL_PERCENT) {
    command2 = false;
  }

  // Proteksi kedua valve
  if (command1 && command2) {

    allOff();

    Serial.println(
      "SAFETY: DUA VALVE ON DITOLAK"
    );

    return;
  }

  // Jalankan relay
  applyValves(
    command1,
    command2
  );
}


// =====================================================
// 21. WIFI
// =====================================================

void checkWiFi() {

  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  // Jika mode Flask, WiFi terputus
  // maka valve dimatikan.
  if (currentMode == MODE_FLASK) {
    allOff();
  }

  unsigned long now = millis();

  if (
    now - lastWiFiTry >= WIFI_RETRY_MS
  ) {

    lastWiFiTry = now;

    Serial.println(
      "WI-FI: MENCoba reconnect..."
    );

    WiFi.disconnect();

    WiFi.begin(
      WIFI_SSID,
      WIFI_PASS
    );
  }
}


// =====================================================
// 22. SERIAL COMMAND
// =====================================================

void handleSerial() {

  if (!Serial.available()) {
    return;
  }

  String command =
    Serial.readStringUntil('\n');

  command.trim();
  command.toUpperCase();

  // TEST RELAY 1
  if (command == "TEST1") {

    currentMode = MODE_TEST;
    testRelay = 1;

    Serial.println(
      "MODE TEST RELAY 1"
    );
  }

  // TEST RELAY 2
  else if (command == "TEST2") {

    currentMode = MODE_TEST;
    testRelay = 2;

    Serial.println(
      "MODE TEST RELAY 2"
    );
  }

  // OFF
  else if (command == "OFF") {

    currentMode = MODE_OFF;
    testRelay = 0;

    allOff();

    Serial.println(
      "SEMUA RELAY OFF"
    );
  }

  // AUTO
  else if (command == "AUTO") {

    currentMode = MODE_AUTO;

    Serial.println(
      "MODE AUTO LOKAL"
    );
  }

  // FLASK
  else if (command == "FLASK") {

    currentMode = MODE_FLASK;

    Serial.println(
      "MODE FLASK"
    );
  }

  else {

    Serial.println(
      "COMMAND TIDAK DIKENAL"
    );

    Serial.println(
      "TEST1 | TEST2 | OFF | AUTO | FLASK"
    );
  }
}


// =====================================================
// 23. SERIAL STATUS
// =====================================================

void printStatus() {

  Serial.println(
    "================================"
  );

  // Tangki 1
  Serial.print("T1 Distance: ");

  if (sensor1Valid) {
    Serial.print(distance1, 2);
    Serial.println(" cm");
  }
  else {
    Serial.println("ERROR");
  }

  Serial.print("T1 Level: ");

  if (sensor1Valid) {
    Serial.print(percent1, 1);
    Serial.println("%");
  }
  else {
    Serial.println("ERROR");
  }

  // Tangki 2
  Serial.print("T2 Distance: ");

  if (sensor2Valid) {
    Serial.print(distance2, 2);
    Serial.println(" cm");
  }
  else {
    Serial.println("ERROR");
  }

  Serial.print("T2 Level: ");

  if (sensor2Valid) {
    Serial.print(percent2, 1);
    Serial.println("%");
  }
  else {
    Serial.println("ERROR");
  }

  // Relay
  Serial.print("Valve 1: ");

  Serial.println(
    valve1Open ? "ON" : "OFF"
  );

  Serial.print("Valve 2: ");

  Serial.println(
    valve2Open ? "ON" : "OFF"
  );

  // WiFi
  Serial.print("WiFi: ");

  Serial.println(
    WiFi.status() == WL_CONNECTED
      ? "CONNECTED"
      : "DISCONNECTED"
  );

  // HTTP
  Serial.print("HTTP: ");

  Serial.println(httpStatus);

  // Flask
  Serial.print("Flask: ");

  Serial.println(
    flaskConnected ? "CONNECTED" : "DISCONNECTED"
  );

  // Mode
  Serial.print("Mode: ");

  if (currentMode == MODE_AUTO) {
    Serial.println("AUTO");
  }

  else if (currentMode == MODE_FLASK) {
    Serial.println("FLASK");
  }

  else if (currentMode == MODE_TEST) {
    Serial.println("TEST");
  }

  else {
    Serial.println("OFF");
  }

  // Warning
  if (
    sensor1Valid &&
    percent1 >= WARNING_PERCENT
  ) {
    Serial.println(
      "WARNING: TANGKI 1 >= 80%"
    );
  }

  if (
    sensor2Valid &&
    percent2 >= WARNING_PERCENT
  ) {
    Serial.println(
      "WARNING: TANGKI 2 >= 80%"
    );
  }

  Serial.println(
    "================================"
  );
}


// =====================================================
// 24. SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  // ======================================
  // RELAY AWAL OFF
  // ======================================

  digitalWrite(
    RELAY1,
    RELAY1_ACTIVE_LOW ? HIGH : LOW
  );

  digitalWrite(
    RELAY2,
    RELAY2_ACTIVE_LOW ? HIGH : LOW
  );

  pinMode(RELAY1, OUTPUT);
  pinMode(RELAY2, OUTPUT);

  allOff();

  // ======================================
  // SENSOR
  // ======================================

  pinMode(TRIG1, OUTPUT);
  pinMode(ECHO1, INPUT);

  pinMode(TRIG2, OUTPUT);
  pinMode(ECHO2, INPUT);

  digitalWrite(TRIG1, LOW);
  digitalWrite(TRIG2, LOW);

  // ======================================
  // WIFI
  // ======================================

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASS
  );

  lastWiFiTry = millis();

  // ======================================
  // STATUS AWAL
  // ======================================

  lastRead =
    millis() - READ_INTERVAL_MS;

  Serial.println();

  Serial.println(
    "SMART RAIN WATER TANK CONTROLLER"
  );

  Serial.println(
    "ESP32 + 2 SENSOR + DOUBLE RELAY"
  );

  Serial.println(
    "Pin Relay: GPIO 25 dan GPIO 23"
  );

  Serial.println(
    "Status awal: KEDUA RELAY OFF"
  );

  Serial.println();

  Serial.println(
    "COMMAND SERIAL:"
  );

  Serial.println(
    "TEST1 = Relay 1 ON"
  );

  Serial.println(
    "TEST2 = Relay 2 ON"
  );

  Serial.println(
    "OFF = Kedua relay OFF"
  );

  Serial.println(
    "AUTO = Mode otomatis lokal"
  );

  Serial.println(
    "FLASK = Mode kontrol Flask"
  );

  Serial.println();
}


// =====================================================
// 25. LOOP
// =====================================================

void loop() {

  // Baca perintah Serial
  handleSerial();

  // Cek WiFi
  checkWiFi();

  unsigned long now = millis();

  if (
    now - lastRead >= READ_INTERVAL_MS
  ) {

    lastRead = now;

    // 1. Baca sensor
    readSensors();

    // 2. Jalankan mode
    if (currentMode == MODE_AUTO) {

      automaticControl();
    }

    else if (currentMode == MODE_FLASK) {

      sendToFlask();
    }

    else if (currentMode == MODE_TEST) {

      relayTestControl();
    }

    else if (currentMode == MODE_OFF) {

      offControl();
    }

    // 3. Cetak status
    printStatus();
  }
}