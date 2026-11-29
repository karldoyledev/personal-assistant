#include <Arduino.h>
#include <TFT_eSPI.h>
#include "Freenove_WS2812_Lib_for_ESP32.h"

// =================================================================
//  L4 RGB LED LAB  (Track A - learning)
//
//  WS2812 status LED on GPIO42 (1 LED, TYPE_GRB, RMT channel 0).
//  Maps LED colours to assistant-style state meanings:
//    IDLE green -> LISTEN blue -> THINK amber -> SPEAK red -> OFF
//  The BOOT button (GPIO0, from L3) advances the state; the TFT
//  (from L2) shows the current state/colour.
//  Reference: Tutorial_No_Touch Ch.2 (Sketch_02.1_LedPixel).
// =================================================================

TFT_eSPI tft = TFT_eSPI();

#define LED_PIN   42
#define LED_COUNT 1
#define CHANNEL   0
Freenove_ESP32_WS2812 strip(LED_COUNT, LED_PIN, CHANNEL, TYPE_GRB);

const uint8_t BTN_PIN       = 0;    // BOOT button (INPUT_PULLUP, press = LOW)
const uint8_t HOME_ROTATION = 1;    // landscape 320x240
const uint32_t DEBOUNCE_MS  = 30;

// --- assistant-style state machine (colour = meaning) ---
enum State { ST_IDLE, ST_LISTEN, ST_THINK, ST_SPEAK, ST_OFF, ST_COUNT };
const char* stateNames[ST_COUNT] = { "IDLE", "LISTEN", "THINK", "SPEAK", "OFF" };
const uint8_t stateRGB[ST_COUNT][3] = {
  { 0, 255, 0 },     // IDLE   = green
  { 0, 0, 255 },     // LISTEN = blue
  { 255, 180, 0 },   // THINK  = amber
  { 255, 0, 0 },     // SPEAK  = red
  { 0, 0, 0 },       // OFF    = black (LED off)
};
State  state = ST_IDLE;
bool   cycleMode = false;   // auto-advance through states every 1 s
uint32_t cycleAt = 0;

// button edge tracking (poll + debounce from L3)
bool     btnWasDown = false;
uint32_t pressCount = 0;

void drawStatus();   // forward decl (drawStatus is defined below setState)

// ------------------------------------------------------------------
// serial helpers (reused from L1/L2)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L4 RGB LED lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash      : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("LED        : WS2812 x1 on GPIO%d (TYPE_GRB, RMT ch%d)\n", LED_PIN, CHANNEL);
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

// ------------------------------------------------------------------
// state machine -> LED colour
// ------------------------------------------------------------------

void setState(State s, const char* why) {
  state = s;
  strip.setLedColorData(0, stateRGB[state][0], stateRGB[state][1], stateRGB[state][2]);
  strip.show();
  char msg[40];
  snprintf(msg, sizeof(msg), "state = %s (%s)", stateNames[state], why);
  logLine("LED", msg);
  drawStatus();
}

void nextState() {
  setState((State)((state + 1) % ST_COUNT), "button/cycle");
}

// ------------------------------------------------------------------
// TFT status screen
// ------------------------------------------------------------------

void drawStatus() {
  uint16_t rgb = tft.color565(stateRGB[state][0], stateRGB[state][1], stateRGB[state][2]);
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextFont(4);
  tft.drawString("L4 RGB LED", 10, 6, 4);

  tft.setTextFont(2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("assistant states -> LED colour", 10, 46, 2);

  tft.drawString("state: ", 10, 72, 2);
  tft.setTextColor(rgb, TFT_BLACK);
  tft.drawString(stateNames[state], 78, 72, 2);

  tft.fillRoundRect(10, 104, 140, 66, 10, rgb);
  tft.drawRect(10, 104, 140, 66, TFT_WHITE);
  tft.setTextColor(TFT_WHITE, rgb);
  tft.drawString(stateNames[state], 20, 122, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("presses (BOOT): " + String(pressCount), 10, 184, 2);
  tft.drawString(cycleMode ? "cycle: ON (1s)" : "cycle: OFF", 10, 208, 2);
}

// ------------------------------------------------------------------
// button (poll + debounce from L3): advance state on release
// ------------------------------------------------------------------

void pollButton() {
  bool down = (digitalRead(BTN_PIN) == LOW);
  if (down && !btnWasDown) {
    delay(DEBOUNCE_MS);
    if (digitalRead(BTN_PIN) == LOW) {
      btnWasDown = true;
    }
  } else if (!down && btnWasDown) {
    btnWasDown = false;
    pressCount++;
    logLine("BTN", "advance state");
    nextState();
  }
}

// ------------------------------------------------------------------
// serial console
// ------------------------------------------------------------------

void printHelp() {
  Serial.println("L4 RGB LED lab commands:");
  Serial.println("  idle | listen | think | speak | off - set state (LED colour)");
  Serial.println("  cycle   - auto-advance states every 1 s");
  Serial.println("  stop    - stop auto-advance");
  Serial.println("  info    - boot info");
  Serial.println("  home    - redraw status screen");
  Serial.println("  help    - this list");
  Serial.println("Also: press BOOT to advance the state (L3 integration).");
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "idle")        setState(ST_IDLE, "cmd");
        else if (line == "listen") setState(ST_LISTEN, "cmd");
        else if (line == "think")  setState(ST_THINK, "cmd");
        else if (line == "speak")  setState(ST_SPEAK, "cmd");
        else if (line == "off")    setState(ST_OFF, "cmd");
        else if (line == "cycle")  { cycleMode = true;  cycleAt = millis(); logLine("TRACE", "cycle ON"); drawStatus(); }
        else if (line == "stop")   { cycleMode = false; logLine("TRACE", "cycle OFF"); drawStatus(); }
        else if (line == "info")   printBootInfo();
        else if (line == "home")   drawStatus();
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

  pinMode(BTN_PIN, INPUT_PULLUP);

  strip.begin();
  strip.setBrightness(20);

  tft.init();
  tft.setRotation(HOME_ROTATION);

  setState(ST_IDLE, "boot");
  printBootInfo();
  printHelp();
  logLine("TRACE", "ready - press BOOT to advance the state / LED colour");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  handleSerial();
  pollButton();
  if (cycleMode && millis() - cycleAt >= 1000) {
    cycleAt = millis();
    nextState();
  }
}