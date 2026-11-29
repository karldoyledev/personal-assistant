#include <Arduino.h>
#include <ESP_I2S.h>
#include <TFT_eSPI.h>
#include "driver/i2c.h"     // legacy I2C driver used by the es8311 driver
#include "driver/gpio.h"
#include "es8311.h"

// =================================================================
//  L5 AUDIO OUT LAB  (Track A - learning)
//
//  ES8311 codec + I2S + speaker. Exact port of the Freenove Ch.7.1
//  init sequence (Sketch_07.1_Music): amp-enable GPIO1, I2C bus for
//  the codec, I2S STD 16-bit stereo, es8311_codec_init(). Then we
//  generate tones (sine waves) straight into I2S - no SD card needed.
//
//  Pins: I2S MCK 4, BCK 5, DIN 6 (mic), DOUT 8 (spk), WS 7
//        I2C SDA 16, SCL 15 @ 400 kHz; amp enable GPIO1 (LOW = on)
// =================================================================

TFT_eSPI tft = TFT_eSPI();
I2SClass audioI2S;

// --- pins (FNK0104AB) ---
#define PIN_AP_ENABLE 1
#define PIN_I2S_MCK   4
#define PIN_I2S_BCK   5
#define PIN_I2S_DIN   6   // microphone data (unused for output)
#define PIN_I2S_DOUT  8   // speaker data
#define PIN_I2S_WS    7
#define PIN_I2C_SDA   16
#define PIN_I2C_SCL   15
#define I2C_SPEED     400000UL

const uint8_t HOME_ROTATION = 1;

const uint32_t SAMPLE_RATE = 44100;

// ------------------------------------------------------------------
// serial helpers (reused from L1/L2)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L5 audio out lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash      : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Codec      : ES8311 @ 0x%02X (I2C SDA %d / SCL %d)\n", ES8311_ADDRRES_0, PIN_I2C_SDA, PIN_I2C_SCL);
  Serial.printf("I2S        : MCK %d, BCK %d, WS %d, DOUT %d @ %u Hz\n",
                PIN_I2S_MCK, PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT, SAMPLE_RATE);
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

// ------------------------------------------------------------------
// ES8311 + I2S bring-up (mirrors Tutorial_No_Touch Ch.7.1)
// ------------------------------------------------------------------

bool audioInit() {
  pinMode(PIN_AP_ENABLE, OUTPUT);
  digitalWrite(PIN_AP_ENABLE, LOW);   // amp enable

  // I2C bus for the ES8311 codec. The es8311 driver uses the *legacy* IDF I2C
  // API on I2C_NUM_0, so install that driver directly - Wire.begin() would
  // install the new I2C driver and the two conflict at boot (abort).
  i2c_config_t conf;
  conf.mode = I2C_MODE_MASTER;
  conf.sda_io_num = PIN_I2C_SDA;
  conf.scl_io_num = PIN_I2C_SCL;
  conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
  conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
  conf.clk_flags = 0;
  conf.master.clk_speed = I2C_SPEED;
  i2c_param_config(I2C_NUM_0, &conf);
  i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0);

  audioI2S.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN, PIN_I2S_MCK);
  if (!audioI2S.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                      I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_LEFT)) {
    logLine("AUDIO", "I2S begin FAILED");
    return false;
  }
  if (es8311_codec_init() != ESP_OK) {
    logLine("AUDIO", "ES8311 codec init FAILED");
    return false;
  }
  logLine("AUDIO", "ES8311 + I2S ready (44.1 kHz, 16-bit, speaker GPIO8)");
  return true;
}

// ------------------------------------------------------------------
// tone engine: phase-continuous sine chunks written to I2S
// (stereo frames; ES8311 outputs the LEFT slot)
// ------------------------------------------------------------------

void playTone(float freqHz, uint32_t durMs) {
  const int   frames = 4410;              // 100 ms chunk
  static int16_t chunk[4410 * 2];         // L/R interleaved (static: too big for the task stack)
  const float twoPi = 6.28318530718f;
  float       phase = 0.0f;
  uint32_t    chunks = (durMs + 99) / 100;

  char msg[48];
  snprintf(msg, sizeof(msg), "tone %.0f Hz for %u ms", freqHz, durMs);
  logLine("AUDIO", msg);

  for (uint32_t c = 0; c < chunks; c++) {
    for (int i = 0; i < frames; i++) {
      int16_t v = (int16_t)(sinf(phase) * 12000.0f);
      chunk[i * 2] = v;
      chunk[i * 2 + 1] = v;               // same into both slots
      phase += twoPi * freqHz / SAMPLE_RATE;
      if (phase > twoPi) phase -= twoPi;
    }
    size_t off = 0;
    while (off < sizeof(chunk)) {
      size_t w = audioI2S.write((uint8_t*)chunk + off, sizeof(chunk) - off);
      if (w == 0) break;
      off += w;
    }
  }
  logLine("AUDIO", "tone done");
}

void playMelody() {
  logLine("AUDIO", "melody: C4 D4 E4 F4 G4 A4 B4 C5");
  const float notes[] = { 261.63f, 293.66f, 329.63f, 349.23f,
                          392.00f, 440.00f, 493.88f, 523.25f };
  for (int i = 0; i < 8; i++) playTone(notes[i], 350);
}

// ------------------------------------------------------------------
// TFT status screen
// ------------------------------------------------------------------

void drawStatus(const char* line1, const char* line2) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextFont(4);
  tft.drawString("L5 audio out", 10, 6, 4);

  tft.setTextFont(2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("ES8311 + I2S + speaker", 10, 46, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(line1, 10, 80, 2);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString(line2, 10, 110, 2);
}

// ------------------------------------------------------------------
// serial console
// ------------------------------------------------------------------

void printHelp() {
  Serial.println("L5 audio out lab commands:");
  Serial.println("  tone    - 440 Hz for 2 s");
  Serial.println("  beep    - 880 Hz for 0.3 s");
  Serial.println("  melody  - C-major scale (8 notes)");
  Serial.println("  info    - boot info");
  Serial.println("  home    - redraw status screen");
  Serial.println("  help    - this list");
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "tone")        { drawStatus("playing", "tone 440 Hz 2 s"); playTone(440.0f, 2000); drawStatus("idle", "type 'help'"); }
        else if (line == "beep")   { drawStatus("playing", "beep 880 Hz");     playTone(880.0f, 300);  drawStatus("idle", "type 'help'"); }
        else if (line == "melody") { drawStatus("playing", "C-major scale");   playMelody();           drawStatus("idle", "type 'help'"); }
        else if (line == "info")   printBootInfo();
        else if (line == "home")   drawStatus("idle", "type 'help'");
        else if (line == "help")   printHelp();
        else Serial.printf("> unknown: %s (try 'help')\n", line.c_str());
        line = "";
      }
    } else {
      line += c;
    }
  }
}

// ------------------------------------------------------------------
// setup / loop
// ------------------------------------------------------------------

void setup() {
  Serial.begin(921600);
  for (int i = 0; i < 20 && !Serial; i++) delay(50);

  tft.init();
  tft.setRotation(HOME_ROTATION);
  drawStatus("init...", "ES8311 + I2S");

  printBootInfo();
  if (audioInit()) {
    drawStatus("idle", "type 'help'");
  } else {
    drawStatus("ERROR", "audio init failed");
  }
  printHelp();
  logLine("TRACE", "ready - try 'tone' or 'melody' (speaker should sound)");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  handleSerial();
}