/*
  Music Informatics - Dr. Hideki Isoda

  Raspberry Pi Pico W - Receiver (single-file main.cpp)
  WiFi AP + UDP -> USB MIDI device (Adafruit TinyUSB + FortySevenEffects MIDI)

  - Creates WiFi Access Point:
      SSID: PICO_W_MIDI
      PASS: picowmidi
      IP:   192.168.4.1
  - Receives UDP packets on port 5005 containing raw 3-byte MIDI channel messages
  - Emits them as USB MIDI to the host computer (DAW)

  PlatformIO libs expected:
    - Adafruit TinyUSB Library
    - MIDI Library (FortySevenEffects)

  PlatformIO build flag expected:
    -DUSE_TINYUSB
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#include <Adafruit_TinyUSB.h>
#include <MIDI.h>

// -------------------- USB MIDI (Adafruit TinyUSB) --------------------
Adafruit_USBD_MIDI usb_midi;
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usb_midi, MIDI);

// -------------------- WiFi AP config --------------------
static const char *AP_SSID = "PICO_W_MIDI";
static const char *AP_PASS = "picowmidi"; // >= 8 chars

static const IPAddress AP_IP(192, 168, 4, 1);
static const IPAddress AP_GW(192, 168, 4, 1);
static const IPAddress AP_MASK(255, 255, 255, 0);

// -------------------- UDP config --------------------
static const uint16_t UDP_PORT = 5005;
static WiFiUDP udp;

// ---- Send one 3-byte channel message out over USB-MIDI via MIDI Library ----
// We intentionally support the common 3-byte channel voice message set.
// (Program Change / Channel Pressure are 2-byte; not used by your current sender.)
static void handleMidi3(uint8_t status, uint8_t d1, uint8_t d2)
{
  // Data bytes must be 0..127
  d1 &= 0x7F;
  d2 &= 0x7F;

  const uint8_t ch = (status & 0x0F) + 1; // MIDI lib expects 1..16
  const uint8_t type = status & 0xF0;

  switch (type)
  {
  case 0x80: // Note Off
    MIDI.sendNoteOff(d1, d2, ch);
    break;

  case 0x90: // Note On (vel=0 => Note Off)
    if (d2 == 0)
      MIDI.sendNoteOff(d1, 0, ch);
    else
      MIDI.sendNoteOn(d1, d2, ch);
    break;

  case 0xA0: // Poly Aftertouch
    MIDI.sendAfterTouch(d1, d2, ch);
    break;

  case 0xB0: // Control Change
    MIDI.sendControlChange(d1, d2, ch);
    break;

  case 0xE0:
  {                                        // Pitch Bend (LSB, MSB)
    int bend14 = (int)d1 | ((int)d2 << 7); // 0..16383
    int bendSigned = bend14 - 8192;        // -8192..+8191
    MIDI.sendPitchBend(bendSigned, ch);
  }
  break;

  default:
    // Ignore other statuses in this strict 3-byte bridge
    break;
  }
}

static void startAP()
{
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_IP, AP_GW, AP_MASK);

  bool ok = WiFi.softAP(AP_SSID, AP_PASS);

  Serial.print("AP start: ");
  Serial.println(ok ? "OK" : "FAILED (may still come up)");

  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
}

void setup()
{
  // Keep Serial.begin when using TinyUSB stack under arduino-pico
  Serial.begin(115200);
  delay(200);

  // Initialize TinyUSB device stack (safe if already initialized)
  if (!TinyUSBDevice.isInitialized())
  {
    TinyUSBDevice.begin(0);
  }

  // Optional: device string shown in USB descriptors
  usb_midi.setStringDescriptor("Pico W WiFi MIDI");

  // Bind FortySevenEffects MIDI to the Adafruit USBD MIDI transport
  MIDI.begin(MIDI_CHANNEL_OMNI);

  // If the host already mounted, reattach to ensure a clean USB-MIDI enumeration
  if (TinyUSBDevice.mounted())
  {
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
  }

  Serial.println("\nPico W Receiver: AP + UDP -> USB MIDI");

  startAP();

  udp.begin(UDP_PORT);
  Serial.print("UDP listening on port ");
  Serial.println(UDP_PORT);
}

void loop()
{
#ifdef TINYUSB_NEED_POLLING_TASK
  TinyUSBDevice.task();
#endif

  // Don’t emit MIDI until USB is enumerated by the host
  if (!TinyUSBDevice.mounted())
    return;

  int packetSize = udp.parsePacket();
  if (packetSize <= 0)
    return;

  uint8_t buf[256];
  int n = udp.read(buf, (packetSize > (int)sizeof(buf)) ? (int)sizeof(buf) : packetSize);
  if (n <= 0)
    return;

  // Strict framing: process only full 3-byte chunks
  int usable = (n / 3) * 3;
  for (int i = 0; i < usable; i += 3)
  {
    uint8_t s = buf[i + 0];
    uint8_t d1 = buf[i + 1];
    uint8_t d2 = buf[i + 2];

    // Must be a channel voice status 0x8n..0xEn
    if ((s & 0x80) == 0)
      continue;
    uint8_t hi = s & 0xF0;
    if (hi < 0x80 || hi > 0xE0)
      continue;

    handleMidi3(s, d1, d2);
  }

  // Not required for TX-only, but safe
  MIDI.read();
}