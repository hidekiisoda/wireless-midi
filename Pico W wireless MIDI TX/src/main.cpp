/*
  Music Informatics - Dr. Hideki Isoda

  Raspberry Pi Pico W - Sender (single-file main.cpp)
  - Connects to Receiver Pico W AP
  - Sends raw 3-byte MIDI channel messages over UDP (Note On/Off)

  Receiver defaults:
    SSID: PICO_W_MIDI
    PASS: picowmidi
    IP:   192.168.4.1
    PORT: 5005
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>

static const char *AP_SSID = "PICO_W_MIDI";
static const char *AP_PASS = "picowmidi";

static const IPAddress RECEIVER_IP(192, 168, 4, 1);
static const uint16_t UDP_PORT = 5005;

static WiFiUDP udp;

// Simple, compatible reconnect logic for arduino-pico WiFi
static bool ensureWiFi(uint32_t timeoutMs = 8000)
{
  if (WiFi.status() == WL_CONNECTED)
    return true;

  WiFi.mode(WIFI_STA);

  // Optional: clear any stale state
  WiFi.disconnect();

  WiFi.begin(AP_SSID, AP_PASS);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED)
  {
    if (millis() - t0 > timeoutMs)
      return false;
    delay(150);
  }
  return true;
}

static inline void udpSend3(uint8_t status, uint8_t d1, uint8_t d2)
{
  // MIDI data bytes must be 0..127
  uint8_t msg[3] = {status, (uint8_t)(d1 & 0x7F), (uint8_t)(d2 & 0x7F)};

  udp.beginPacket(RECEIVER_IP, UDP_PORT);
  udp.write(msg, sizeof(msg));
  udp.endPacket();
}

static inline void noteOn(uint8_t ch0_15, uint8_t note, uint8_t vel)
{
  udpSend3((uint8_t)(0x90 | (ch0_15 & 0x0F)), note, vel);
}

static inline void noteOff(uint8_t ch0_15, uint8_t note, uint8_t vel)
{
  udpSend3((uint8_t)(0x80 | (ch0_15 & 0x0F)), note, vel);
}

void setup()
{
  Serial.begin(115200);
  delay(200);

  Serial.println("\nPico W Sender: STA -> UDP MIDI");

  while (!ensureWiFi(8000))
  {
    Serial.println("WiFi connect failed, retrying...");
    delay(500);
  }

  Serial.print("Connected. STA IP: ");
  Serial.println(WiFi.localIP());

  // Start UDP with an ephemeral local port
  udp.begin(0);
}

void loop()
{
  // Reconnect if needed
  if (WiFi.status() != WL_CONNECTED)
  {
    if (!ensureWiFi(3000))
    {
      delay(250);
      return;
    }
  }

  // Example: A4 (69) every second on MIDI channel 1 (0)
  const uint8_t ch = 0;
  const uint8_t note = 69;

  noteOn(ch, note, 100);
  delay(200);
  noteOff(ch, note, 0);
  delay(800);
}