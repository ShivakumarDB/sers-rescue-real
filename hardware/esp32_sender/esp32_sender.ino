#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

#include <SPI.h>
#include <LoRa.h>

#include <TinyGPSPlus.h>

// =====================================================
// WIFI
// =====================================================
// Copy secrets at compile time. Do not commit real values.
#ifndef WIFI_SSID_VALUE
#define WIFI_SSID_VALUE "YOUR_WIFI_SSID"
#endif
#ifndef WIFI_PASSWORD_VALUE
#define WIFI_PASSWORD_VALUE "YOUR_WIFI_PASSWORD"
#endif
#ifndef TELEGRAM_BOT_TOKEN_VALUE
#define TELEGRAM_BOT_TOKEN_VALUE ""
#endif
#ifndef TELEGRAM_CHAT_ID_VALUE
#define TELEGRAM_CHAT_ID_VALUE ""
#endif

const char* WIFI_SSID = WIFI_SSID_VALUE;
const char* WIFI_PASSWORD = WIFI_PASSWORD_VALUE;
const char* BOT_TOKEN = TELEGRAM_BOT_TOKEN_VALUE;
const char* CHAT_ID = TELEGRAM_CHAT_ID_VALUE;

// =====================================================
// DEVICE IDENTITY
// Shown on the admin dashboard as who raised the SOS,
// instead of a random "Guest-XXXX" label. Change these
// two if this board is ever reassigned to someone else.
// =====================================================
const char* DEVICE_USER_NAME = "VISHWAS";
const char* DEVICE_USER_ID   = "1236";

// =====================================================
// LORA - RA-02
// ESP32 VSPI CONNECTION
// =====================================================

#define LORA_SCK   18
#define LORA_MISO  19
#define LORA_MOSI  23
#define LORA_SS     5
#define LORA_RST   14
#define LORA_DIO0   2

// =====================================================
// PHYSICAL SOS BUTTON
// =====================================================

#define SOS_BUTTON 27

// =====================================================
// GPS NEO-6M
// =====================================================

#define GPS_RX 16
#define GPS_TX 17

TinyGPSPlus gps;
HardwareSerial GPSserial(1);

// =====================================================
// VARIABLES
// =====================================================

bool lastButtonState = HIGH;
bool sosSent = false;

// GPS: a background cache of the most recent valid fix, kept updated
// continuously in loop() (not just during the few seconds after the
// button is pressed). This means if the module got a good fix any
// time in the last few minutes, a button press can still use it even
// if the live signal has a momentary dropout right at that instant —
// important for a device that's meant to work outdoors on the move.
bool hasLastFix = false;
double lastFixLat = 0.0;
double lastFixLon = 0.0;
unsigned long lastFixMillis = 0;

#define GPS_FIX_TIMEOUT_MS 15000        // how long to wait for a LIVE fix when the button is pressed (was 5000 — too short for a GPS cold start, which commonly takes 30s-2min)
#define LAST_FIX_MAX_AGE_MS 300000      // fall back to a cached fix if it's no older than this (5 min)

// =====================================================
// FUNCTION PROTOTYPES
// =====================================================

void sendSOS();

void sendLoRaSOS(double latitude, double longitude);
void sendLoRaNoGPS();

void sendTelegramSOS(double latitude, double longitude);
void sendTelegramNoGPS();

String urlEncode(String str);

// =====================================================
// SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  // ---------------------------------------------------
  // SOS BUTTON
  // ---------------------------------------------------

  pinMode(SOS_BUTTON, INPUT_PULLUP);

  // ---------------------------------------------------
  // GPS
  // ---------------------------------------------------

  GPSserial.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);

  // ---------------------------------------------------
  // STARTUP
  // ---------------------------------------------------

  Serial.println();
  Serial.println("================================");
  Serial.println("       ESP32 SOS SYSTEM");
  Serial.println("================================");

  // ---------------------------------------------------
  // LORA SPI
  // ---------------------------------------------------

  SPI.begin(
    LORA_SCK,
    LORA_MISO,
    LORA_MOSI,
    LORA_SS
  );

  LoRa.setPins(
    LORA_SS,
    LORA_RST,
    LORA_DIO0
  );

  Serial.println("Starting LoRa...");

  if (!LoRa.begin(433E6)) {

    Serial.println("LoRa initialization FAILED!");

    while (1) {
      delay(1000);
    }
  }

  Serial.println("LoRa initialization SUCCESS!");

  // ---------------------------------------------------
  // LORA SETTINGS
  // MUST MATCH NANO
  // ---------------------------------------------------

  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
  LoRa.setTxPower(17);

  // ---------------------------------------------------
  // WIFI
  // ---------------------------------------------------

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  Serial.print("Connecting to WiFi");

  unsigned long wifiStart = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - wifiStart < 10000
  ) {

    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("WiFi CONNECTED");

    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

  } else {

    Serial.println("WiFi NOT CONNECTED");
    Serial.println("LoRa backup mode available");
  }

  Serial.println();
  Serial.println("SYSTEM READY");
  Serial.println();
}

// =====================================================
// LOOP
// =====================================================

void loop() {

  // ---------------------------------------------------
  // READ GPS CONTINUOUSLY
  // ---------------------------------------------------

  while (GPSserial.available()) {

    gps.encode(
      GPSserial.read()
    );
  }

  // Cache a fresh fix as soon as we get one, so it's available to a
  // button press moments from now even if the live signal dips.
  if (gps.location.isValid() && gps.location.age() < 2000) {
    hasLastFix = true;
    lastFixLat = gps.location.lat();
    lastFixLon = gps.location.lng();
    lastFixMillis = millis();
  }

  // ---------------------------------------------------
  // WIFI RECONNECTION
  // ---------------------------------------------------

  if (WiFi.status() != WL_CONNECTED) {

    static unsigned long lastWiFiAttempt = 0;

    if (millis() - lastWiFiAttempt > 10000) {

      lastWiFiAttempt = millis();

      Serial.println("Trying WiFi reconnect...");

      WiFi.disconnect();

      WiFi.begin(
        WIFI_SSID,
        WIFI_PASSWORD
      );
    }
  }

  // ===================================================
  // PYTHON SERIAL COMMAND
  // ===================================================

  if (Serial.available()) {

    String command = Serial.readStringUntil('\n');

    command.trim();
    command.toUpperCase();

    Serial.print("Serial command received: ");
    Serial.println(command);

    if (command == "A") {

      Serial.println();
      Serial.println("!!!!!!!!!!!!!!!!!!!!!!!!");
      Serial.println("      A COMMAND");
      Serial.println("     SOS TRIGGERED");
      Serial.println("!!!!!!!!!!!!!!!!!!!!!!!!");
      Serial.println();

      sendSOS();
    }
  }

  // ===================================================
  // PHYSICAL SOS BUTTON
  // ===================================================

  bool buttonState = digitalRead(SOS_BUTTON);

  if (
    lastButtonState == HIGH &&
    buttonState == LOW &&
    !sosSent
  ) {

    Serial.println();
    Serial.println("!!!!!!!!!!!!!!!!!!!!!!!!");
    Serial.println("    SOS BUTTON PRESSED");
    Serial.println("!!!!!!!!!!!!!!!!!!!!!!!!");
    Serial.println();

    sendSOS();

    sosSent = true;
  }

  // ---------------------------------------------------
  // BUTTON RELEASE
  // ---------------------------------------------------

  if (buttonState == HIGH) {
    sosSent = false;
  }

  lastButtonState = buttonState;

  delay(20);
}

// =====================================================
// SEND SOS
// =====================================================

void sendSOS() {

  Serial.println("Checking GPS...");

  // ---------------------------------------------------
  // WAIT FOR GPS FIX
  // ---------------------------------------------------

  unsigned long start = millis();

  while (
    !gps.location.isValid() &&
    millis() - start < GPS_FIX_TIMEOUT_MS
  ) {

    while (GPSserial.available()) {

      gps.encode(
        GPSserial.read()
      );
    }

    delay(10);
  }

  // ---------------------------------------------------
  // RESOLVE A FIX: live if we got one just now, otherwise fall
  // back to the most recent cached fix if it's still fresh enough.
  // ---------------------------------------------------

  bool haveFix = false;
  double latitude = 0.0;
  double longitude = 0.0;

  if (gps.location.isValid()) {

    latitude = gps.location.lat();
    longitude = gps.location.lng();
    haveFix = true;

    hasLastFix = true;
    lastFixLat = latitude;
    lastFixLon = longitude;
    lastFixMillis = millis();

  } else if (hasLastFix && (millis() - lastFixMillis) < LAST_FIX_MAX_AGE_MS) {

    latitude = lastFixLat;
    longitude = lastFixLon;
    haveFix = true;

    Serial.print("No live GPS fix right now — using last known fix from ");
    Serial.print((millis() - lastFixMillis) / 1000);
    Serial.println("s ago.");
  }

  // ---------------------------------------------------
  // GPS AVAILABLE
  // ---------------------------------------------------

  if (haveFix) {

    Serial.println("GPS LOCATION FOUND");

    Serial.print("Latitude: ");
    Serial.println(latitude, 6);

    Serial.print("Longitude: ");
    Serial.println(longitude, 6);

    // -------------------------------------------------
    // LORA
    // -------------------------------------------------

    sendLoRaSOS(
      latitude,
      longitude
    );

    // -------------------------------------------------
    // TELEGRAM
    // -------------------------------------------------

    if (WiFi.status() == WL_CONNECTED) {

      Serial.println("WiFi available.");
      Serial.println("Sending SOS to Telegram...");

      sendTelegramSOS(
        latitude,
        longitude
      );

    } else {

      Serial.println("WiFi unavailable.");
      Serial.println("SOS sent through LoRa.");
    }

  }

  // ---------------------------------------------------
  // NO GPS
  // ---------------------------------------------------

  else {

    Serial.println("GPS LOCATION NOT AVAILABLE");

    // Diagnostics: tells you WHY, instead of just that it failed.
    Serial.print("  GPS bytes received: ");
    Serial.println(gps.charsProcessed());
    Serial.print("  Satellites in view: ");
    Serial.println(gps.satellites.isValid() ? gps.satellites.value() : 0);

    if (gps.charsProcessed() < 10) {
      Serial.println("  -> The module has sent almost no data at all.");
      Serial.println("     This points to WIRING/POWER, not \"no signal\":");
      Serial.println("     check GPS module TX -> ESP32 pin 16 (GPS_RX),");
      Serial.println("     GPS module RX -> ESP32 pin 17 (GPS_TX), and a");
      Serial.println("     shared GND. Also confirm the module's baud (9600).");
    } else {
      Serial.println("  -> The module IS sending data, just no satellite fix yet.");
      Serial.println("     Move it outdoors with a clear view of the sky and");
      Serial.println("     give it 30s-2min for a cold-start fix (first fix");
      Serial.println("     after power-on, or after moving somewhere new).");
    }

    sendLoRaNoGPS();

    if (WiFi.status() == WL_CONNECTED) {

      sendTelegramNoGPS();

    } else {

      Serial.println("No WiFi and no GPS.");
      Serial.println("Warning sent to LoRa receiver.");
    }
  }
}

// =====================================================
// LORA - COMPLETE A PACKET WITH GPS
// =====================================================

void sendLoRaSOS(
  double latitude,
  double longitude
) {

  Serial.println();
  Serial.println("Sending COMPLETE A packet through LoRa...");

  LoRa.beginPacket();

  // ---------------------------------------------------
  // FIRST LINE = COMMAND
  // ---------------------------------------------------

  LoRa.println("A");

  // ---------------------------------------------------
  // WHO PRESSED IT
  // Sent right after the command line and BEFORE the GPS
  // line so the dashboard's receiver has already learned
  // the identity by the time it reads the coordinates and
  // files the alert. Format: "USER: <name>,<id>" — parsed
  // on the dashboard side by app.py's LoRaReceiver.
  // ---------------------------------------------------

  LoRa.print("USER: ");
  LoRa.print(DEVICE_USER_NAME);
  LoRa.print(",");
  LoRa.println(DEVICE_USER_ID);

  // ---------------------------------------------------
  // SOS INFORMATION
  // ---------------------------------------------------

  LoRa.println("!!! SOS !!!");

  // ---------------------------------------------------
  // GPS
  // ---------------------------------------------------

  LoRa.print("GPS: ");
  LoRa.print(latitude, 6);
  LoRa.print(",");
  LoRa.println(longitude, 6);

  // ---------------------------------------------------
  // GOOGLE MAP
  // ---------------------------------------------------

  LoRa.print("MAP: https://maps.google.com/?q=");
  LoRa.print(latitude, 6);
  LoRa.print(",");
  LoRa.print(longitude, 6);

  // ---------------------------------------------------
  // SEND PACKET
  // ---------------------------------------------------

  LoRa.endPacket();

  Serial.println("Complete A packet sent!");
  Serial.println();
}

// =====================================================
// LORA - A PACKET WITHOUT GPS
// =====================================================

void sendLoRaNoGPS() {

  Serial.println();
  Serial.println("Sending A packet without GPS...");

  LoRa.beginPacket();

  // ---------------------------------------------------
  // COMMAND
  // ---------------------------------------------------

  LoRa.println("A");

  // ---------------------------------------------------
  // WHO PRESSED IT (kept consistent with sendLoRaSOS)
  // ---------------------------------------------------

  LoRa.print("USER: ");
  LoRa.print(DEVICE_USER_NAME);
  LoRa.print(",");
  LoRa.println(DEVICE_USER_ID);

  // ---------------------------------------------------
  // SOS
  // ---------------------------------------------------

  LoRa.println("!!! SOS !!!");

  // ---------------------------------------------------
  // GPS STATUS
  // ---------------------------------------------------

  LoRa.println("GPS LOCATION NOT AVAILABLE");

  LoRa.endPacket();

  Serial.println("A warning packet sent!");
  Serial.println();
}

// =====================================================
// TELEGRAM - WITH GPS
// =====================================================

void sendTelegramSOS(
  double latitude,
  double longitude
) {

  WiFiClientSecure client;

  client.setInsecure();

  HTTPClient https;

  String message;

  message += "SOS WARNING\n\n";

  message +=
    "SOS button has been pressed.\n\n";

  message += "Reported by: ";
  message += DEVICE_USER_NAME;
  message += " (ID ";
  message += DEVICE_USER_ID;
  message += ")\n\n";

  message += "Latitude: ";
  message += String(latitude, 6);

  message += "\n";

  message += "Longitude: ";
  message += String(longitude, 6);

  message += "\n\n";

  message += "Location:\n";

  message +=
    "https://maps.google.com/?q=";

  message += String(latitude, 6);

  message += ",";

  message += String(longitude, 6);

  String url =
    "https://api.telegram.org/bot" +
    String(BOT_TOKEN) +
    "/sendMessage";

  if (!https.begin(client, url)) {

    Serial.println(
      "Telegram HTTPS connection failed!"
    );

    return;
  }

  https.addHeader(
    "Content-Type",
    "application/x-www-form-urlencoded"
  );

  String postData =
    "chat_id=" +
    String(CHAT_ID) +
    "&text=" +
    urlEncode(message);

  int httpCode =
    https.POST(postData);

  Serial.print(
    "Telegram HTTP code: "
  );

  Serial.println(httpCode);

  if (httpCode > 0) {

    String response =
      https.getString();

    Serial.println("Telegram response:");
    Serial.println(response);

  } else {

    Serial.println(
      "Telegram request failed."
    );
  }

  https.end();
}

// =====================================================
// TELEGRAM - WITHOUT GPS
// =====================================================

void sendTelegramNoGPS() {

  WiFiClientSecure client;

  client.setInsecure();

  HTTPClient https;

  String message =
    "SOS WARNING\n\n"
    "SOS button has been pressed.\n"
    "GPS location is currently unavailable.\n\n"
    "Reported by: ";
  message += DEVICE_USER_NAME;
  message += " (ID ";
  message += DEVICE_USER_ID;
  message += ")";

  String url =
    "https://api.telegram.org/bot" +
    String(BOT_TOKEN) +
    "/sendMessage";

  if (!https.begin(client, url)) {

    Serial.println(
      "Telegram HTTPS connection failed!"
    );

    return;
  }

  https.addHeader(
    "Content-Type",
    "application/x-www-form-urlencoded"
  );

  String postData =
    "chat_id=" +
    String(CHAT_ID) +
    "&text=" +
    urlEncode(message);

  int httpCode =
    https.POST(postData);

  Serial.print(
    "Telegram HTTP code: "
  );

  Serial.println(httpCode);

  if (httpCode > 0) {

    Serial.println(
      https.getString()
    );
  }

  https.end();
}

// =====================================================
// URL ENCODE
// =====================================================

String urlEncode(String str) {

  String encoded = "";

  for (
    int i = 0;
    i < str.length();
    i++
  ) {

    char c =
      str.charAt(i);

    if (
      (c >= 'a' && c <= 'z') ||
      (c >= 'A' && c <= 'Z') ||
      (c >= '0' && c <= '9') ||
      c == '-' ||
      c == '_' ||
      c == '.' ||
      c == '~'
    ) {

      encoded += c;
    }

    else if (c == ' ') {

      encoded += '+';
    }

    else {

      char hex[4];

      sprintf(
        hex,
        "%%%02X",
        (unsigned char)c
      );

      encoded += hex;
    }
  }

  return encoded;
}
