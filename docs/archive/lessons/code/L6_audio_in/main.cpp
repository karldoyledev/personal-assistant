#include <Arduino.h>
#include <ESP_I2S.h>
#include <TFT_eSPI.h>
#include "driver/i2c.h"     // legacy I2C driver used by the es8311 driver
#include "driver/gpio.h"
#include "es8311.h"

// =================================================================
//  L6 AUDIO IN LAB  (Track A - learning)
//
//  Microphone (I2S DIN 6) -> ES8311 ADC -> record -> play back
//  (echo). Port of Freenove Tutorial_No_Touch Ch.7.2
//  (Sketch_07.2_Echo) with the L5 fixes applied:
//    - legacy IDF I2C driver (Wire.begin() conflicts -> boot abort)
//    - no oversized stack buffers
//
//  I2S: STD, 16 kHz, 16-bit, MONO (LEFT slot) - matches the codec.
//  `echo [secs]`  record N s then play it back
//  `vu`           show mic level (peak/RMS) for 1 s
// =================================================================

TFT_eSPI tft = TFT_eSPI();
I2SClass audioI2S;

// --- pins (FNK0104AB) ---
#define PIN_AP_ENABLE 1
#define PIN_I2S_MCK   4
#define PIN_I2S_BCK   5
#define PIN_I2S_DIN   6   // microphone data
#define PIN_I2S_DOUT  8   // speaker data
#define PIN_I2S_WS    7
#define PIN_I2C_SDA   16
#define PIN_I2C_SCL   15
#define I2C_SPEED     400000UL

const uint8_t HOME_ROTATION = 1;
const uint32_t SAMPLE_RATE = 16000;

void drawStatus(const char* line1, const char* line2);   // fwd decl (defined below)

// ------------------------------------------------------------------
// serial helpers (reused from L1/L2)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L6 audio in lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash      : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Codec      : ES8311 @ 0x%02X (I2C SDA %d / SCL %d)\n", ES8311_ADDRRES_0, PIN_I2C_SDA, PIN_I2C_SCL);
  Serial.printf("I2S        : MCK %d, BCK %d, WS %d, DIN %d (mic) @ %u Hz mono\n",
                PIN_I2S_MCK, PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DIN, SAMPLE_RATE);
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

// ------------------------------------------------------------------
// ES8311 + I2S bring-up (L5 style: legacy I2C driver)
// ------------------------------------------------------------------

bool audioInit() {
  pinMode(PIN_AP_ENABLE, OUTPUT);
  digitalWrite(PIN_AP_ENABLE, LOW);   // amp enable

  // es8311 driver uses the *legacy* IDF I2C API on I2C_NUM_0 - install it
  // directly (Wire.begin() would install the new driver -> conflict/abort).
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
                      I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    logLine("AUDIO", "I2S begin FAILED");
    return false;
  }
  if (es8311_codec_init() != ESP_OK) {
    logLine("AUDIO", "ES8311 codec init FAILED");
    return false;
  }
  // Boost the mic: the driver's codec_init enables the analog mic but leaves
  // the extra gain stage off (commented in Freenove's copy) - the onboard
  // MEMS mic needs it (+24 dB) or levels sit near zero.
  es8311_handle_t mic = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
  if (mic) {
    es8311_microphone_config(mic, false);        // analog mic + PGA
    es8311_microphone_gain_set(mic, ES8311_MIC_GAIN_24DB);
    es8311_voice_volume_set(mic, 90, NULL);
    es8311_delete(mic);
    logLine("AUDIO", "mic gain = +24 dB, output volume = 90");
  }
  logLine("AUDIO", "ES8311 + I2S ready (16 kHz mono, mic DIN6, speaker DOUT8)");
  return true;
}

// ------------------------------------------------------------------
// echo: record N seconds of mic -> play it back (Ch.7.2)
// ------------------------------------------------------------------

void runEcho(uint32_t secs) {
  char msg[48];
  snprintf(msg, sizeof(msg), "recording %u s - speak now...", secs);
  logLine("AUDIO", msg);
  drawStatus("RECORDING", "speak near the mic");

  size_t sz = 0;
  uint8_t* wav = audioI2S.recordWAV(secs, &sz);   // heap buf with WAV header
  if (!wav) {
    logLine("AUDIO", "recordWAV FAILED");
    drawStatus("ERROR", "record failed");
    return;
  }
  snprintf(msg, sizeof(msg), "record done - %u bytes", (unsigned)sz);
  logLine("AUDIO", msg);

  drawStatus("PLAYING", "echo playback");
  audioI2S.playWAV(wav, sz);
  logLine("AUDIO", "playback done");
  free(wav);
  drawStatus("idle", "type 'help'");
}

// ------------------------------------------------------------------
// vu: mic level meter (peak + RMS over ~1 s)
// ------------------------------------------------------------------

void runVU() {
  logLine("AUDIO", "vu: sampling mic 1 s (speak near the mic)");
  drawStatus("VU METER", "speak near the mic");
  int32_t peak = 0;
  int64_t sumSq = 0;
  int64_t sumAbs = 0;
  uint32_t n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 1000) {
    int v = audioI2S.read();
    if (v >= -32768 && v <= 32767) {
      int64_t av = v < 0 ? -v : v;
      if (av > peak) peak = av;
      sumSq += av * av;
      sumAbs += av;
      n++;
    }
  }
  double rms = (n > 0) ? sqrt((double)sumSq / n) : 0.0;
  double avg = (n > 0) ? (double)sumAbs / n : 0.0;
  char msg[64];
  snprintf(msg, sizeof(msg), "vu: %u samples, peak %d, rms %.0f, avg %.0f", n, peak, rms, avg);
  logLine("AUDIO", msg);
  drawStatus("idle", "type 'help'");
}

// ------------------------------------------------------------------
// TFT status screen
// ------------------------------------------------------------------

void drawStatus(const char* line1, const char* line2) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextFont(4);
  tft.drawString("L6 audio in", 10, 6, 4);

  tft.setTextFont(2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("mic -> ES8311 ADC -> record/echo", 10, 46, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(line1, 10, 80, 2);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString(line2, 10, 110, 2);
}

// ------------------------------------------------------------------
// serial console
// ------------------------------------------------------------------

void printHelp() {
  Serial.println("L6 audio in lab commands:");
  Serial.println("  echo [3..5] - record N s then play it back (echo)");
  Serial.println("  vu          - mic level meter for 1 s");
  Serial.println("  info        - boot info");
  Serial.println("  home        - redraw status screen");
  Serial.println("  help        - this list");
  Serial.println("Try: 'echo 3', then speak near the mic.");
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "echo") { runEcho(3); }
        else if (line.startsWith("echo")) {
          String rest = line.substring(4);
          rest.trim();
          int s = rest.toInt();
          if (s < 1 || s > 6) s = 3;
          runEcho(s);
        }
        else if (line == "vu")    runVU();
        else if (line == "info")  printBootInfo();
        else if (line == "home")  drawStatus("idle", "type 'help'");
        else if (line == "help")  printHelp();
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
  logLine("TRACE", "ready - try 'vu' then 'echo 3'");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  handleSerial();
}