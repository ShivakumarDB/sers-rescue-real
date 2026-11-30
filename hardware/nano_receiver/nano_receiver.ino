#include <SPI.h>
#include <LoRa.h>

// =====================================================
// ARDUINO NANO + RA-02 CONNECTIONS
// =====================================================

// Arduino Nano SPI:
// D11 = MOSI
// D12 = MISO
// D13 = SCK

#define LORA_SS    10
#define LORA_RST   9
#define LORA_DIO0  2

// =====================================================
// SETUP
// =====================================================

void setup() {

  // Serial Monitor baud rate
  Serial.begin(115200);

  delay(1000);

  Serial.println();
  Serial.println("======================================");
  Serial.println("     ARDUINO NANO LORA RECEIVER");
  Serial.println("======================================");

  // Configure LoRa pins
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  Serial.println("Starting LoRa...");

  // ===================================================
  // LoRa frequency
  // MUST MATCH ESP32 TRANSMITTER
  // ===================================================

  if (!LoRa.begin(433E6)) {

    Serial.println("LoRa initialization FAILED!");

    while (1) {
      delay(1000);
    }
  }

  Serial.println("LoRa initialization SUCCESS!");
  Serial.println("RECEIVER READY");
  Serial.println("Waiting for emergency messages...");
  Serial.println();
}

// =====================================================
// LOOP
// =====================================================

void loop() {

  // Check whether a LoRa packet has arrived
  int packetSize = LoRa.parsePacket();

  if (packetSize) {

    // Read the complete LoRa message into a String first (instead of
    // printing char-by-char as it arrives) so we can also parse it and
    // emit a clean, single-line machine-readable message afterward —
    // that's what lora_bridge.py (running on whichever computer this
    // Nano is plugged into over USB) watches for and forwards to the
    // rescue dashboard's /api/sos endpoint.
    String message = "";
    while (LoRa.available()) {
      message += (char)LoRa.read();
    }

    int rssi = LoRa.packetRssi();

    Serial.println();
    Serial.println("======================================");
    Serial.println("       MESSAGE RECEIVED");
    Serial.println("======================================");
    Serial.print("Message: ");
    Serial.println(message);
    Serial.print("RSSI: ");
    Serial.print(rssi);
    Serial.println(" dBm");
    Serial.println("======================================");
    Serial.println();

    // ===================================================
    // MACHINE-READABLE LINE FOR lora_bridge.py
    // Format:  $SOS,<lat>,<lon>,<rssi>      (GPS fix)
    //          $SOS,NOGPS,NOGPS,<rssi>      (no GPS fix)
    // Printed on its own line so the bridge script can find it
    // with a simple "starts with $SOS," check regardless of
    // whatever else is on the serial monitor.
    // ===================================================

    if (message.indexOf("SOS") >= 0) {

      int gpsIdx = message.indexOf("GPS:");

      if (gpsIdx >= 0) {

        // Text after "GPS:" looks like " 12.912345,74.855678"
        int lineEnd = message.indexOf('\n', gpsIdx);
        String gpsLine = (lineEnd >= 0)
          ? message.substring(gpsIdx + 4, lineEnd)
          : message.substring(gpsIdx + 4);
        gpsLine.trim();

        int commaIdx = gpsLine.indexOf(',');

        if (commaIdx > 0) {

          String latStr = gpsLine.substring(0, commaIdx);
          String lonStr = gpsLine.substring(commaIdx + 1);
          latStr.trim();
          lonStr.trim();

          Serial.print("$SOS,");
          Serial.print(latStr);
          Serial.print(",");
          Serial.print(lonStr);
          Serial.print(",");
          Serial.println(rssi);

        } else {

          // Had a "GPS:" line but couldn't parse it — still flag it.
          Serial.print("$SOS,NOGPS,NOGPS,");
          Serial.println(rssi);
        }

      } else {

        // No "GPS:" field at all -> the ESP32's "no fix" packet.
        Serial.print("$SOS,NOGPS,NOGPS,");
        Serial.println(rssi);
      }
    }
  }
}
