#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_ADXL345_U.h>
#include <WiFi.h>
#include <FirebaseESP32.h>
#include "secret.h"

// Makro Konfigurasi Mode
#define DEBUG_MODE 1

// Definisi Perangkat Keras
#define BUZZER_1_PIN 25
// #define BUZZER_2_PIN 26
#define ONBOARD_LED 2

// Alokasi Objek
Adafruit_ADXL345_Unified accel = Adafruit_ADXL345_Unified(12345);
FirebaseData firebaseData;
FirebaseAuth firebaseAuth;
FirebaseConfig firebaseConfig;

const float THRESHOLD_ACCEL = 15.0;
bool status_gempa_terakhir = false;

// Fungsi Utilitas: Cetak Log Serial Terkondisi
void debugLog(String prefix, String message) {
  #if DEBUG_MODE
  Serial.print("[");
  Serial.print(prefix);
  Serial.print("] ");
  Serial.println(message);
  #endif
}

void setup() {
  #if DEBUG_MODE
  Serial.begin(115200);
  delay(1000); // Waktu stabilisasi Serial Monitor
  #endif

  debugLog("SYS", "Memulai Inisialisasi Perangkat Keras...");

  pinMode(BUZZER_1_PIN, OUTPUT);
  // pinMode(BUZZER_2_PIN, OUTPUT);
  pinMode(ONBOARD_LED, OUTPUT);

  digitalWrite(BUZZER_1_PIN, LOW);
  // digitalWrite(BUZZER_2_PIN, LOW);
  digitalWrite(ONBOARD_LED, HIGH); // Indikator Proses Setup

  // Inisialisasi Sensor
  if (!accel.begin()) {
    debugLog("ERR", "ADXL345 Tidak Terdeteksi. Periksa pengkabelan I2C.");
    while (1) {
      // Loop kegagalan kritis: LED berkedip cepat
      digitalWrite(ONBOARD_LED, !digitalRead(ONBOARD_LED));
      delay(100);
    }
  }
  accel.setRange(ADXL345_RANGE_16_G);
  debugLog("I2C", "ADXL345 Terhubung. Rentang disetel ke 16G.");

  // Inisialisasi WiFi
  debugLog("NET", "Menyambungkan ke WiFi: " + String(WIFI_SSID));
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(ONBOARD_LED, !digitalRead(ONBOARD_LED)); // Indikator proses penyambungan
    delay(500);
    #if DEBUG_MODE
    Serial.print(".");
    #endif
  }
  #if DEBUG_MODE
  Serial.println();
  debugLog("NET", "WiFi Terhubung. IP: " + WiFi.localIP().toString());
  #endif

  // Inisialisasi Firebase
  firebaseConfig.database_url = FIREBASE_HOST;
  firebaseConfig.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&firebaseConfig, &firebaseAuth);
  Firebase.reconnectWiFi(true);
  debugLog("CLOUD", "Sesi Firebase Diinisialisasi.");

  digitalWrite(ONBOARD_LED, LOW); // Setup Selesai
}

void loop() {
  sensors_event_t event;
  accel.getEvent(&event);

  float total_accel = sqrt(pow(event.acceleration.x, 2) +
                           pow(event.acceleration.y, 2) +
                           pow(event.acceleration.z, 2));

  #if DEBUG_MODE
  Serial.print("X:"); Serial.print(event.acceleration.x); Serial.print("\t");
  Serial.print("Y:"); Serial.print(event.acceleration.y); Serial.print("\t");
  Serial.print("Z:"); Serial.print(event.acceleration.z); Serial.print("\t");
  Serial.print("Total:"); Serial.println(total_accel);
  #endif

  // Logika Evaluasi dengan State Change
  if (total_accel > THRESHOLD_ACCEL) {
    digitalWrite(BUZZER_1_PIN, HIGH);
    // digitalWrite(BUZZER_2_PIN, HIGH);
    digitalWrite(ONBOARD_LED, HIGH);

    // Blok Transmisi: Hanya dieksekusi satu kali saat transisi dari Aman -> Bahaya
    if (status_gempa_terakhir == false) {
      debugLog("ALERT", "Ambang batas terlampaui: " + String(total_accel) + " m/s2");

      if (Firebase.setFloat(firebaseData, "/sensor/adxl345/total", total_accel)) {
        debugLog("DB_OK", "Data percepatan ditulis ke cloud.");
      } else {
        debugLog("DB_ERR", firebaseData.errorReason());
      }
      Firebase.setBool(firebaseData, "/status/gempa", true);

      status_gempa_terakhir = true; // Perbarui memori status
    }
    delay(1000);
  } else {
    digitalWrite(BUZZER_1_PIN, LOW);
    // digitalWrite(BUZZER_2_PIN, LOW);
    digitalWrite(ONBOARD_LED, LOW);

    // Blok Transmisi: Hanya dieksekusi satu kali saat transisi dari Bahaya -> Aman
    if (status_gempa_terakhir == true) {
      Firebase.setBool(firebaseData, "/status/gempa", false);
      debugLog("SYS", "Status dikembalikan ke kondisi normal.");

      status_gempa_terakhir = false; // Perbarui memori status
    }
  }

  delay(100);
}
