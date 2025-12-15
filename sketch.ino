#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h> 
#include "HX711.h"
#include <WiFiManager.h> 

// --- TELEGRAM CONFIG ---
#define BOT_TOKEN "7575965793:AAHsOo5j_Y4LRMMoSLeYSXMkahWRpsjxg4E"
#define CHAT_ID "1101104639" 

WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

// --- PIN DEFINITION (ESP32) ---
#define SERVO_PIN 18
#define PIR_PIN 14
#define TRIG_PIN 26
#define ECHO_PIN 25
#define DOUT_PIN 4
#define SCK_PIN 5

// --- KONFIGURASI ---
const float BERAT_MINIMUM = 0.20; 
const int JARAK_KRITIS = 13;      
const int MAX_OPEN_TIME = 5000;   
float calibration_factor = 40131.0; 

Servo myServo;
HX711 scale;
unsigned long lastCheckTime = 0;
unsigned long lastNotifTime = 0;

// --- DEKLARASI FUNGSI ---
void checkStock();
void bukaServo(int durasiDetik, bool cekBerat);
void handleNewMessages(int numNewMessages);

void setup() {
  Serial.begin(115200);
  
  // 1. Setup Komponen Hardware
  myServo.attach(SERVO_PIN);
  myServo.write(0); 
  
  pinMode(PIR_PIN, INPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  scale.begin(DOUT_PIN, SCK_PIN);
  scale.set_scale(calibration_factor);
  scale.tare();

  // 2. Setup WiFiManager
  WiFiManager wm;
  // wm.resetSettings(); // Uncomment jika ingin reset wifi

  Serial.println("Menghubungkan WiFi...");
  bool res = wm.autoConnect("PetFeeder_Setup"); 

  if(!res) {
      Serial.println("Gagal connect atau timeout.");
  } else {
      Serial.println("WiFi Terhubung!");
  }
  
  // 3. Setup Telegram
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT); 
  bot.sendMessage(CHAT_ID, "Pet Feeder Online via WiFiManager!", "");
  
  Serial.println("Sistem Siap...");
  checkStock(); 
}

void loop() {
  // Cek pesan Telegram setiap 1 detik
  if (millis() - lastCheckTime > 1000) {
    int numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    while (numNewMessages) {
      handleNewMessages(numNewMessages);
      numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }
    lastCheckTime = millis();
  }

  // Logika Otomatis (PIR & Load Cell)
  float weight = scale.get_units(5);
  int motion = digitalRead(PIR_PIN);

  if (motion == HIGH && weight < BERAT_MINIMUM) {
    Serial.println("Gerakan! Mengisi pakan...");
    bot.sendMessage(CHAT_ID, "Ada gerakan! Mengisi pakan...", "");
    bukaServo(MAX_OPEN_TIME, true);
  }

  // Logika Notifikasi Habis
  if (millis() - lastNotifTime > 15000) {
    checkStock();
    lastNotifTime = millis();
  }
}

void bukaServo(int durasiDetik, bool cekBerat) {
  myServo.write(90); 
  unsigned long startTime = millis();
  while (millis() - startTime < durasiDetik) {
    // Jika cekBerat true, dia akan memantau terus menerus saat servo terbuka
    if (cekBerat && scale.get_units() >= BERAT_MINIMUM) {
      Serial.println("Berat tercapai.");
      break; 
    }
    delay(100);
  }
  myServo.write(0); 
}

void checkStock() {
  digitalWrite(TRIG_PIN, LOW); delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  
  long duration = pulseIn(ECHO_PIN, HIGH);
  int distance = duration * 0.034 / 2;

  Serial.print("Cek Ultrasonic: "); Serial.print(distance); Serial.println(" cm");

  if (distance > 0 && distance > JARAK_KRITIS) {
    Serial.println("STOK KRITIS!");
    bot.sendMessage(CHAT_ID, "PERINGATAN: Pakan Hampir Habis!", "");
  }
}

void handleNewMessages(int numNewMessages) {
  for (int i = 0; i < numNewMessages; i++) {
    String chat_id = String(bot.messages[i].chat_id);
    String text = bot.messages[i].text;

    if (text == "/status") {
      float w = scale.get_units(5);
      bot.sendMessage(chat_id, "Berat: " + String(w) + "g", "");
    } 
    else if (text.startsWith("/manual ")) {
      // CEK BERAT SEBELUM MEMBUKA
      float currentWeight = scale.get_units(5);

      if (currentWeight >= BERAT_MINIMUM) {
         // Jika sudah penuh, kirim pesan error dan JANGAN buka servo
         bot.sendMessage(chat_id, "Mangkuk sudah penuh (" + String(currentWeight) + "g). Perintah dibatalkan.", "");
      } else {
         // Jika belum penuh, lanjutkan
         String durationStr = text.substring(8); 
         int duration = durationStr.toInt() * 1000; 
         bot.sendMessage(chat_id, "Buka manual " + durationStr + "s", "");
         
         // Set ke 'true' agar saat manual pun dia stop kalau tiba-tiba penuh
         bukaServo(duration, true); 
      }
    }
    else {
      bot.sendMessage(chat_id, "Menu:\n/status\n/manual 3", "");
    }
  }
}
