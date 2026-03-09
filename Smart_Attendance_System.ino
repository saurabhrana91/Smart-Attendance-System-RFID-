#include <ESP8266WiFi.h>
#include <SPI.h>
#include <MFRC522.h>
#include <WiFiClientSecure.h>
#include <time.h>

#define SS_PIN D4       // RFID SDA
#define RST_PIN D3      // RFID RST
#define BUZZER D2      // Passive Buzzer

MFRC522 rfid(SS_PIN, RST_PIN);

const char* ssid = "RFID";
const char* pass = "12345678";

String GOOGLE_URL = "https://script.google.com/macros/s/AKfycbyNssRNHLIK-swvVzZAgzLnoBJKSJNiEJgooBdTA2g1AYJezqr5MsM9H_Poq1tBhG0y/exec";

byte card1[4] = {0xB6, 0xE6, 0xDB, 0x05};
byte card2[4] = {0xDC, 0x62, 0x94, 0x04};
byte card3[4] = {0xAA, 0x7B, 0x03, 0x04};
byte card4[4] = {0xCA, 0xD7, 0x08, 0x04};

String names[4] = {"PIYUSH", "PRABHAT", "SAURABH", "SAKSHAM"};
bool hasEntered[4] = {false, false, false, false};

WiFiClientSecure client;


// ------------------- BUZZER -------------------
void beep(int d) {
  tone(BUZZER, 2000);
  delay(d);
  noTone(BUZZER);
}

void successBeep() {
  beep(150);
  delay(150);
  beep(150);
}

void errorBeep() {
  tone(BUZZER, 900);
  delay(600);
  noTone(BUZZER);
}


// ------------------- UID Compare -------------------
bool compareUID(byte *a, byte *b) {
  for (int i = 0; i < 4; i++)
    if (a[i] != b[i]) return false;
  return true;
}


// ------------------- GET IST TIME (waits for NTP sync) -------------------
time_t getISTTime() {
  // Wait until NTP gives a valid time
  time_t now = time(nullptr);
  unsigned long start = millis();
  while (now < 100000) {               // before epoch becomes valid
    if (millis() - start > 10000) {    // after 10s print a warning but keep trying
      Serial.println("Still waiting for NTP time...");
      start = millis();
    }
    delay(500);
    now = time(nullptr);
  }

  // Convert UTC time to IST by adding 5h30m = 19800 seconds
  return now + 19800;
}


// ------------------- SEND TO GOOGLE (DATE + TIME) -------------------
void sendToGoogle(String name, String type) {

  if (!client.connect("script.google.com", 443)) {
    Serial.println("❌ Google Connection Failed");
    return;
  }

  time_t ist = getISTTime();
  struct tm* p = gmtime(&ist); // use gmtime because we've already added offset

  char dateStr[12];
  sprintf(dateStr, "%02d-%02d-%04d", p->tm_mday, p->tm_mon + 1, p->tm_year + 1900);

  char timeStr[12];
  sprintf(timeStr, "%02d:%02d:%02d", p->tm_hour, p->tm_min, p->tm_sec);

  // Create JSON Data
  String json = "{\"name\":\"" + name +
                "\",\"type\":\"" + type +
                "\",\"date\":\"" + String(dateStr) +
                "\",\"time\":\"" + String(timeStr) + "\"}";

  // Send POST Request
  client.println("POST /macros/s/AKfycbyNssRNHLIK-swvVzZAgzLnoBJKSJNiEJgooBdTA2g1AYJezqr5MsM9H_Poq1tBhG0y/exec HTTP/1.1");
  client.println("Host: script.google.com");
  client.println("Content-Type: application/json");
  client.println("Content-Length: " + String(json.length()));
  client.println();
  client.println(json);

  Serial.println("✔ Sent: " + json);

  client.stop();
}


// ------------------- SETUP -------------------
void setup() {
  Serial.begin(115200);
  delay(10);

  SPI.begin();
  rfid.PCD_Init();

  pinMode(BUZZER, OUTPUT);

  // Your request: D3 HIGH (Gives RFID 3.3V through pin)
  pinMode(D3, OUTPUT);
  digitalWrite(D3, HIGH);

  // Extra stable pin
  pinMode(D0, OUTPUT);
  digitalWrite(D0, HIGH);

  // WiFi Connect
  WiFi.begin(ssid, pass);
  Serial.print("Connecting WiFi");
  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
    if (millis() - wifiStart > 20000) {
      Serial.println();
      Serial.println("WiFi still not connected - check credentials or signal");
      wifiStart = millis();
    }
  }
  Serial.println("\n✔ WiFi Connected: " + WiFi.localIP().toString());

  client.setInsecure();  // Disable certificate verification

  // Sync Time from NTP (use UTC here; will convert to IST later)
  configTime(0, 0, "pool.ntp.org", "time.google.com"); // set UTC
  Serial.println("⏳ Requesting NTP time...");

  // Wait for NTP sync (getISTTime() will also wait but print here too)
  time_t test = getISTTime();
  struct tm* tp = gmtime(&test);
  char buf[64];
  sprintf(buf, "✔ Time now (IST): %02d-%02d-%04d %02d:%02d:%02d",
          tp->tm_mday, tp->tm_mon + 1, tp->tm_year + 1900,
          tp->tm_hour, tp->tm_min, tp->tm_sec);
  Serial.println(buf);
}


// ------------------- LOOP -------------------
void loop() {

  rfid.PCD_Init();  // Sometimes RFID stops reading, re-init

  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial())
    return;

  byte *id = rfid.uid.uidByte;
  int index = -1;

  // Match UID with stored cards
  if (compareUID(id, card1)) index = 0;
  else if (compareUID(id, card2)) index = 1;
  else if (compareUID(id, card3)) index = 2;
  else if (compareUID(id, card4)) index = 3;

  if (index != -1) {
    String name = names[index];
    Serial.println("AUTHORIZED → " + name);

    successBeep();

    if (!hasEntered[index]) {
      sendToGoogle(name, "entry");
      hasEntered[index] = true;
    } else {
      sendToGoogle(name, "exit");
      hasEntered[index] = false;
    }
  } else {
    Serial.println("❌ UNKNOWN CARD!");
    errorBeep();
  }

  rfid.PICC_HaltA();
  delay(700);
}