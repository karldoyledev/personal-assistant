#include <Arduino.h>
#include <TFT_eSPI.h>

// =================================================================
//  L2 DISPLAY FUNDAMENTALS LAB  (Track A - learning)
//
//  Proves the TFT (ILI9341, 240x320, via Freenove FNK0104AB setup):
//    init / rotation / fills / shapes / text / fonts
//
//  Serial console (USB CDC) is kept from L1 so we can trigger and
//  log each demo from the PC (tools/serial_capture.py).
//
//  Reference: Freenove Tutorial_No_Touch Chapter 10.1 (TFT).
// =================================================================

TFT_eSPI tft = TFT_eSPI();  // config from lib/TFT_eSPI_Setups/FNK0104AB_2.8_240x320_ILI9341.h

// Rotation we leave the screen in after each demo.
const uint8_t HOME_ROTATION = 1;  // landscape 320x240

// ------------------------------------------------------------------
// Serial helpers (kept from L1)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L2 display lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash      : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("TFT size   : %d x %d @ rotation %u\n", tft.width(), tft.height(), tft.getRotation());
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

// ------------------------------------------------------------------
// L2 demos
// ------------------------------------------------------------------

// Full-screen colour flash: proves init, fillScreen, colour order.
void demoFlash() {
  logLine("DEMO", "flash: red -> green -> blue -> black -> white");
  tft.setRotation(HOME_ROTATION);
  const uint16_t colors[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_BLACK, TFT_WHITE};
  const char*    names[]  = {"RED", "GREEN", "BLUE", "BLACK", "WHITE"};
  for (int i = 0; i < 5; i++) {
    tft.fillScreen(colors[i]);
    tft.setTextFont(4);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_BLACK, colors[i]);
    if (colors[i] == TFT_BLACK) tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(names[i], tft.width() / 2, tft.height() / 2, 4);
    delay(400);
  }
  tft.setTextDatum(TL_DATUM);
  logLine("DEMO", "flash done");
}

// Rectangles, rounded rects, circles, triangles, lines, pixels.
void demoShapes() {
  logLine("DEMO", "shapes: rects / roundrects / circles / triangles / lines / pixels");
  tft.setRotation(HOME_ROTATION);
  tft.fillScreen(TFT_DARKGREY);

  tft.setTextFont(2);
  tft.setTextColor(TFT_WHITE, TFT_DARKGREY);

  // Outlined + filled rectangle
  tft.drawRect(10, 10, 90, 60, TFT_WHITE);
  tft.fillRect(15, 15, 80, 50, TFT_RED);
  tft.drawString("fillRect", 15, 75, 2);

  // Outlined + filled round rectangle
  tft.drawRoundRect(220, 10, 90, 60, 10, TFT_WHITE);
  tft.fillRoundRect(225, 15, 80, 50, 8, TFT_GREEN);
  tft.drawString("fillRound", 235, 75, 2);

  // Outlined + filled circle
  tft.drawCircle(55, 130, 30, TFT_WHITE);
  tft.fillCircle(55, 130, 25, TFT_BLUE);
  tft.drawString("fillCircle", 20, 165, 2);

  // Outlined + filled triangle
  tft.drawTriangle(275, 100, 235, 165, 315, 165, TFT_WHITE);
  tft.fillTriangle(275, 106, 241, 158, 309, 158, TFT_YELLOW);
  tft.drawString("fillTri", 250, 170, 2);

  // Lines + a pixel grid (bottom strip)
  for (int x = 0; x < 320; x += 10) tft.drawLine(x, 195, x, 235, TFT_NAVY);
  for (int y = 195; y <= 235; y += 10) tft.drawLine(0, y, 319, y, TFT_NAVY);
  for (int x = 4; x < 320; x += 10)
    for (int y = 199; y <= 235; y += 10) tft.drawPixel(x, y, TFT_CYAN);

  logLine("DEMO", "shapes done");
}

// Built-in numbered fonts + text datum.
void demoText() {
  logLine("DEMO", "text: fonts 1/2/4 + centre datum");
  tft.setRotation(HOME_ROTATION);
  tft.fillScreen(TFT_BLACK);

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Font 1  GLCD 8px", 5, 5, 1);
  tft.drawString("Font 2  16px", 5, 20, 2);
  tft.drawString("Font 4  26px", 5, 42, 4);

  // Centred text (MC_DATUM) with a box around it
  tft.drawRect(10, 90, 300, 45, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("MC_DATUM centred", tft.width() / 2, 112, 2);

  tft.setTextDatum(TL_DATUM);
  logLine("DEMO", "text done");
}

// FreeFonts + the big digit fonts (7-seg + 75px).
void demoFonts() {
  logLine("DEMO", "fonts: FreeSans 9/18pt, 7-seg 48px, digits 75px");
  tft.setRotation(HOME_ROTATION);

  // --- page 1: FreeFonts ---
  // FreeSans headers only declare the extern; LOAD_GFXFF pulls in the data.
  extern const GFXfont FreeSans9pt7b;
  extern const GFXfont FreeSansBold12pt7b;
  extern const GFXfont FreeSans18pt7b;
  tft.fillScreen(TFT_NAVY);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);

  tft.setFreeFont(&FreeSans9pt7b);
  tft.drawString("FreeFont FreeSans 9pt", 5, 5);
  tft.setFreeFont(&FreeSansBold12pt7b);
  tft.drawString("FreeSansBold 12pt", 5, 24);
  tft.setFreeFont(&FreeSans18pt7b);
  tft.drawString("FreeSans 18pt", 5, 52);
  delay(1500);

  // --- page 2: big digit fonts (digits/:-. only) ---
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.setTextFont(7);  // 48px 7-segment
  tft.drawString("12:34:56", 5, 10, 7);
  tft.setTextColor(TFT_RED, TFT_BLACK);
  tft.setTextFont(8);  // 75px digits
  tft.drawString("123", 5, 70, 8);
  tft.setTextFont(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("font7 (48px)  font8 (75px)", 5, 155, 2);
  delay(1500);

  tft.setFreeFont((GFXfont*)nullptr);  // back to built-in font system
  tft.setTextFont(2);
  logLine("DEMO", "fonts done");
}

// Cycle all 4 rotations with a labelled screen (orientation proof).
void demoRotate() {
  logLine("DEMO", "rotate: rotations 0..3");
  for (uint8_t r = 0; r < 4; r++) {
    tft.setRotation(r);
    tft.fillScreen(TFT_BLACK);
    tft.fillRect(0, 0, 18, 18, TFT_MAGENTA);  // corner marker shows orientation
    tft.setTextFont(4);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    char label[32];
    snprintf(label, sizeof(label), "rotation %u  %dx%d", r, tft.width(), tft.height());
    tft.drawString(label, tft.width() / 2, tft.height() / 2, 4);
    delay(1200);
  }
  tft.setRotation(HOME_ROTATION);
  tft.setTextDatum(TL_DATUM);
  logLine("DEMO", "rotate done");
}

// Idle/home screen.
void demoHome() {
  tft.setRotation(HOME_ROTATION);
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextFont(4);
  tft.drawString("ESP32-Display", tft.width() / 2, 60, 4);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setTextFont(2);
  tft.drawString("L2 display lab", tft.width() / 2, 100, 2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("type 'help' on serial console", tft.width() / 2, 140, 2);
  tft.setTextDatum(TL_DATUM);
}

void demoAuto() {
  logLine("DEMO", "auto: flash -> shapes -> text -> fonts -> home");
  demoFlash();
  demoShapes();
  demoText();
  demoFonts();
  demoHome();
  logLine("DEMO", "auto done");
}

void printHelp() {
  Serial.println("L2 display lab commands:");
  Serial.println("  info     - boot + TFT info");
  Serial.println("  flash    - full-screen colour flash");
  Serial.println("  shapes   - rects/circles/triangles/lines/pixels");
  Serial.println("  text     - built-in fonts 1/2/4 + centred datum");
  Serial.println("  fonts    - FreeFonts + 7-seg/big digit fonts");
  Serial.println("  rotate   - cycle rotations 0..3");
  Serial.println("  home     - idle screen");
  Serial.println("  auto     - run all demos in sequence");
  Serial.println("  help     - this list");
}

// ------------------------------------------------------------------
// setup / loop
// ------------------------------------------------------------------

void setup() {
  Serial.begin(921600);
  for (int i = 0; i < 20 && !Serial; i++) delay(50);  // wait for USB host

  printBootInfo();

  logLine("TRACE", "initialising TFT (ILI9341, backlight via GPIO45)");
  tft.init();
  tft.setRotation(HOME_ROTATION);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextFont(2);
  tft.drawString("L2 display lab - booting...", tft.width() / 2, tft.height() / 2, 2);
  tft.setTextDatum(TL_DATUM);
  Serial.printf("TFT ready: %dx%d @ rotation %u\n",
                tft.width(), tft.height(), tft.getRotation());

  // Boot showcase (colour flash was the previous L2 milestone - re-verify it,
  // then prove the rest of the L2 scope).
  demoAuto();

  printHelp();
}

void loop() {
  // Heartbeat every 5 s so we can always tell the link is alive.
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }

  // Command parser (extends the L1 parser).
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "info")        printBootInfo();
        else if (line == "flash")  demoFlash();
        else if (line == "shapes") demoShapes();
        else if (line == "text")   demoText();
        else if (line == "fonts")  demoFonts();
        else if (line == "rotate") demoRotate();
        else if (line == "home")   demoHome();
        else if (line == "auto")   demoAuto();
        else if (line == "help")   printHelp();
        else Serial.printf("> unknown: %s (try 'help')\n", line.c_str());
        line = "";
      }
    } else {
      line += c;
    }
  }
}
