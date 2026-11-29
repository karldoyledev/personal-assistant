#include <Arduino.h>
#include <TFT_eSPI.h>

// =================================================================
//  L3 BUTTONS LAB  (Track A - learning)
//
//  One key on this board: GPIO0 (BOOT button), INPUT_PULLUP,
//  press = LOW. Two detection styles (Freenove Tutorial_No_Touch):
//    Ch.3 (Sketch_03.1) : polling + software debounce + press count
//    Ch.4 (Sketch_04.1) : attachInterrupt + ISR debounce + counter
//  Plus press/hold classification: short CLICK vs long HOLD (>= 1 s).
//  The TFT (from L2) shows live state and counters.
// =================================================================

TFT_eSPI tft = TFT_eSPI();

const uint8_t BTN_PIN       = 0;    // BOOT button (INPUT_PULLUP, press = LOW)
const uint8_t HOME_ROTATION = 1;    // landscape 320x240

const uint32_t DEBOUNCE_MS  = 30;   // bounce filter window
const uint32_t HOLD_MS      = 1000; // press >= this long counts as HOLD

// --- poll mode (Ch.3) state ---
uint32_t pressCount = 0;            // total presses (counted on release)
bool     btnWasDown = false;        // edge tracker
uint32_t downSince  = 0;            // millis() when the press started

// --- interrupt mode (Ch.4) state ---
volatile uint32_t irqCount   = 0;   // raw ISR counter (debounced in ISR)
volatile uint32_t irqLastUs  = 0;   // us timestamp of last accepted edge
volatile bool     irqPending = false; // edge seen -> handled in loop()

enum Mode { MODE_POLL, MODE_INTR };
Mode mode = MODE_POLL;

// --- TFT feedback strings ---
String lastEvent = "-";             // e.g. "CLICK #3 (120 ms)"

// ------------------------------------------------------------------
// serial helpers (reused from L1/L2)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L3 buttons lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash      : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Button     : GPIO%d, INPUT_PULLUP, press=LOW\n", BTN_PIN);
  Serial.printf("Mode       : %s\n", mode == MODE_POLL ? "poll" : "interrupt");
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

// ------------------------------------------------------------------
// TFT status screen
// ------------------------------------------------------------------

void drawStatus(const char* stateLabel) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextFont(4);
  tft.drawString("L3 buttons", 10, 6, 4);

  tft.setTextFont(2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString(mode == MODE_POLL ? "mode: POLL (Ch.3)" : "mode: INTERRUPT (Ch.4)", 10, 46, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("state: ", 10, 70, 2);
  tft.setTextColor(stateLabel[0] == 'P' ? TFT_RED : TFT_GREEN, TFT_BLACK);
  tft.drawString(stateLabel, 78, 70, 2);

  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.setTextFont(7);                       // big 7-seg digits
  tft.drawString(String(pressCount), 10, 100, 7);
  tft.setTextFont(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("presses", 130, 122, 2);

  tft.drawString("last: " + lastEvent, 10, 170, 2);
  tft.drawString(String("irq(raw): ") + irqCount, 10, 194, 2);
}


// ------------------------------------------------------------------
// event handling
// ------------------------------------------------------------------

void reportEvent(uint32_t heldMs) {
  const char* kind = (heldMs >= HOLD_MS) ? "HOLD" : "CLICK";
  char msg[40];
  snprintf(msg, sizeof(msg), "%s #%u (%u ms)", kind, pressCount, heldMs);
  logLine("BTN", msg);
  lastEvent = String(kind) + " #" + String(pressCount) + " (" + heldMs + " ms)";
  drawStatus("RELEASED");
}

// ------------------------------------------------------------------
// poll mode (Ch.3): read + re-check after the bounce window,
// count one press per press-release cycle
// ------------------------------------------------------------------

void pollButtons() {
  bool down = (digitalRead(BTN_PIN) == LOW);
  if (down && !btnWasDown) {
    delay(DEBOUNCE_MS);                       // bounce window
    if (digitalRead(BTN_PIN) == LOW) {        // still down => real press
      btnWasDown = true;
      downSince = millis();
      drawStatus("PRESSED");
    }
  } else if (!down && btnWasDown) {
    btnWasDown = false;
    pressCount++;
    reportEvent(millis() - downSince);
  }
}

// ------------------------------------------------------------------
// interrupt mode (Ch.4): FALLING edge + ISR-side debounce + counter
// ------------------------------------------------------------------

void IRAM_ATTR btnIsr() {
  uint32_t nowUs = micros();
  if (nowUs - irqLastUs < (uint32_t)DEBOUNCE_MS * 1000) return;  // too soon
  irqLastUs = nowUs;
  irqCount++;
  irqPending = true;
}

void intrButtons() {
  if (!irqPending) return;
  irqPending = false;
  drawStatus("PRESSED");
  uint32_t t0 = millis();
  while (digitalRead(BTN_PIN) == LOW && millis() - t0 < 3000) delay(1); // wait for release
  pressCount++;
  reportEvent(millis() - t0);
}

// ------------------------------------------------------------------
// serial console
// ------------------------------------------------------------------

void setMode(Mode m) {
  mode = m;
  irqPending = false;   // drop any stale edge when switching
  logLine("TRACE", mode == MODE_POLL ? "mode = poll (Ch.3)" : "mode = interrupt (Ch.4)");
  drawStatus("RELEASED");
}

void printHelp() {
  Serial.println("L3 buttons lab commands:");
  Serial.println("  poll  - polling + software debounce (Ch.3)");
  Serial.println("  intr  - attachInterrupt + ISR debounce (Ch.4)");
  Serial.println("  info  - boot info + current mode/counters");
  Serial.println("  home  - redraw status screen");
  Serial.println("  help  - this list");
  Serial.println("Try: press the BOOT button (GPIO0) and watch the screen.");
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "info")      printBootInfo();
        else if (line == "poll") setMode(MODE_POLL);
        else if (line == "intr") setMode(MODE_INTR);
        else if (line == "home") drawStatus("RELEASED");
        else if (line == "help") printHelp();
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
  attachInterrupt(digitalPinToInterrupt(BTN_PIN), btnIsr, FALLING);

  tft.init();
  tft.setRotation(HOME_ROTATION);
  drawStatus("RELEASED");

  printBootInfo();
  printHelp();
  logLine("TRACE", "ready - press the BOOT button and watch the TFT");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  handleSerial();
  if (mode == MODE_POLL) pollButtons();
  else intrButtons();
}
