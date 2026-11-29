#include <Arduino.h>
#include <TFT_eSPI.h>
#include <lvgl.h>
#include "Freenove_WS2812_Lib_for_ESP32.h"

// =================================================================
//  L9 BATTERY GAUGE LAB  (Track A - learning)
//
//  Extends the L8 LVGL shell with a third screen - PWR - that reads
//  the battery voltage and shows a charge gauge on the TFT.
//    - ADC pin   : GPIO9 (board feeds Vbatt/2 into the ADC)
//    - voltage   : analogReadMilliVolts * 2 / 1000
//    - gauge     : simple linear 3.0 V (0%) .. 4.2 V (100%) Li-ion map
//    - screens   : HOME (timer counter + NEXT) -> ABOUT (version + PWR)
//                  -> PWR (battery gauge + HOME) -> HOME (BOOT advances)
//    - LED       : green HOME, blue ABOUT, amber PWR (L4 WS2812)
//  Reference: Tutorial_No_Touch Ch.5 (Sketch_05.1_Battery_Voltage).
// =================================================================

TFT_eSPI tft = TFT_eSPI();

#define HOME_ROTATION 1
#define TFT_W 320
#define TFT_H 240

#define BTN_PIN   0     // BOOT button, INPUT_PULLUP, press = LOW (L3)
#define LED_PIN   42    // WS2812 (L4)
#define LED_COUNT 1
#define CHANNEL   0
#define BAT_ADC_PIN 9   // battery ADC (Ch.5): Vbatt/2 into this pin

Freenove_ESP32_WS2812 strip(LED_COUNT, LED_PIN, CHANNEL, TYPE_GRB);

// --- LVGL display driver state ---
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[TFT_W * 40];

// --- UI objects / state ---
static lv_obj_t* homeScr   = NULL;
static lv_obj_t* aboutScr  = NULL;
static lv_obj_t* pwrScr    = NULL;
static lv_obj_t* tickLabel = NULL;
static lv_obj_t* battPct   = NULL;   // "batt: N %"
static lv_obj_t* battVolt  = NULL;   // "V: x.xxx V | ADC: n"
static lv_obj_t* btnNext   = NULL;
static lv_obj_t* btnAbout  = NULL;
static lv_obj_t* btnHome   = NULL;
static lv_group_t* inpGroup = NULL;
static uint32_t seconds     = 0;
static uint32_t lastAdc     = 0;
static float    lastVolt    = 0.0f;
static int      lastPct     = 0;

static lv_indev_t* btnIndev = NULL;
static lv_point_t  btnPoint[1];

// ------------------------------------------------------------------
// serial helper (reused from L1-L8)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

// ------------------------------------------------------------------
// LVGL -> TFT flush (L8, Tutorial Ch.11/12)
// ------------------------------------------------------------------

#if LV_USE_LOG != 0
void my_print(const char* buf) {
  Serial.printf("%s", buf);
  Serial.flush();
}
#endif

void my_disp_flush(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;

  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors((uint16_t*)&color_p->full, w * h, true);
  tft.endWrite();

  lv_disp_flush_ready(disp);
}

// ------------------------------------------------------------------
// battery reading (Ch.5): ADC mV * 2 -> volts -> linear charge %
// ------------------------------------------------------------------

int batteryPercent(float volt) {
  if (volt <= 3.0f) return 0;
  if (volt >= 4.2f) return 100;
  return (int)((volt - 3.0f) / (4.2f - 3.0f) * 100.0f + 0.5f);
}

void readBattery(void) {
  lastAdc   = (uint32_t)analogRead(BAT_ADC_PIN);
  lastVolt  = analogReadMilliVolts(BAT_ADC_PIN) * 2.0f / 1000.0f;
  lastPct   = batteryPercent(lastVolt);
}

void printBattery(void) {
  Serial.printf("ADC %u | V = %.3f V (x2) | battery %d %%\n",
                lastAdc, lastVolt, lastPct);
  logLine("BATT", "read done");
}

// ------------------------------------------------------------------
// WS2812 status LED (L4) - mirrors the active screen
//   green = HOME, blue = ABOUT, amber = PWR
// ------------------------------------------------------------------

void setScreenLed(bool about, bool pwr) {
  uint8_t r = pwr ? 255 : 0;
  uint8_t g = pwr ? 180 : (about ? 0 : 255);
  uint8_t b = pwr ? 0 : (about ? 255 : 0);
  strip.setLedColorData(0, r, g, b);
  strip.show();
}

// ------------------------------------------------------------------
// screen switching (one button per screen, BOOT taps the focused one)
// ------------------------------------------------------------------

void showScreen(lv_obj_t* scr, lv_obj_t* focusBtn, bool about, bool pwr) {
  lv_scr_load(scr);
  lv_group_remove_all_objs(inpGroup);
  lv_group_add_obj(inpGroup, focusBtn);
  lv_group_focus_obj(focusBtn);
  setScreenLed(about, pwr);
}

void focusForIndev(lv_obj_t* obj) {
  if (!obj || !btnIndev) return;
  btnPoint[0].x = lv_obj_get_x(obj) + lv_obj_get_width(obj) / 2;
  btnPoint[0].y = lv_obj_get_y(obj) + lv_obj_get_height(obj) / 2;
  lv_indev_set_button_points(btnIndev, btnPoint);
}

void onNextClicked(lv_event_t* e) {
  logLine("LV", "button clicked: NEXT PAGE -> ABOUT");
  showScreen(aboutScr, btnAbout, true, false);
  focusForIndev(btnAbout);
}

void onAboutClicked(lv_event_t* e) {
  logLine("LV", "button clicked: PWR PAGE -> battery gauge");
  showScreen(pwrScr, btnHome, false, true);
  focusForIndev(btnHome);
}

void onHomeClicked(lv_event_t* e) {
  logLine("LV", "button clicked: HOME -> back");
  showScreen(homeScr, btnNext, false, false);
  focusForIndev(btnNext);
}

// ------------------------------------------------------------------
// lv_timer (1 s): runtime counter + battery gauge labels
// ------------------------------------------------------------------

void tickCb(lv_timer_t* t) {
  seconds++;
  if (tickLabel) lv_label_set_text_fmt(tickLabel, "runtime: %u s", seconds);

  readBattery();
  if (battPct)  lv_label_set_text_fmt(battPct, "batt: %d %%", lastPct);
  if (battVolt) lv_label_set_text_fmt(battVolt, "%.3f V  |  ADC %u", lastVolt, lastAdc);
}

// ------------------------------------------------------------------
// HOME screen: labels + timer counter + NEXT button
// ------------------------------------------------------------------

void createHome(void) {
  homeScr = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(homeScr, lv_color_black(), 0);

  lv_obj_t* title = lv_label_create(homeScr);
  lv_label_set_text(title, "L9 - battery gauge");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(title, lv_color_white(), 0);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 14);

  lv_obj_t* sub = lv_label_create(homeScr);
  lv_label_set_text(sub, "ADC GPIO9  |  x2  |  Li-ion 3.0-4.2 V");
  lv_obj_set_style_text_font(sub, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(sub, lv_color_make(255, 255, 0), 0);
  lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 60);

  tickLabel = lv_label_create(homeScr);
  lv_label_set_text(tickLabel, "runtime: 0 s");
  lv_obj_set_style_text_font(tickLabel, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(tickLabel, lv_color_white(), 0);
  lv_obj_align(tickLabel, LV_ALIGN_TOP_MID, 0, 120);

  lv_obj_t* hint = lv_label_create(homeScr);
  lv_label_set_text(hint, "BOOT = next screen  |  'pwr' via serial");
  lv_obj_set_style_text_font(hint, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(hint, lv_color_make(128, 128, 128), 0);
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);

  btnNext = lv_btn_create(homeScr);
  lv_obj_set_size(btnNext, 150, 46);
  lv_obj_align(btnNext, LV_ALIGN_BOTTOM_MID, 0, -52);
  lv_obj_t* bTxt = lv_label_create(btnNext);
  lv_label_set_text(bTxt, "NEXT PAGE ->");
  lv_obj_set_style_text_font(bTxt, &lv_font_montserrat_20, 0);
  lv_obj_center(bTxt);
  lv_obj_add_event_cb(btnNext, onNextClicked, LV_EVENT_CLICKED, NULL);
}

// ------------------------------------------------------------------
// ABOUT screen: version + PWR button (goes to the gauge)
// ------------------------------------------------------------------

void createAbout(void) {
  aboutScr = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(aboutScr, lv_color_make(10, 10, 40), 0);

  lv_obj_t* title = lv_label_create(aboutScr);
  lv_label_set_text_fmt(title, "LVGL v%d.%d.%d",
                        lv_version_major(), lv_version_minor(), lv_version_patch());
  lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(title, lv_color_white(), 0);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 14);

  lv_obj_t* body = lv_label_create(aboutScr);
  lv_label_set_text(body,
                     "ILI9341 320x240 @ rotation 1\n"
                     "BOOT button = LVGL indev\n"
                     "1 s lv_timer counter + battery");
  lv_obj_set_style_text_font(body, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(body, lv_color_white(), 0);
  lv_obj_align(body, LV_ALIGN_TOP_LEFT, 12, 70);

  btnAbout = lv_btn_create(aboutScr);
  lv_obj_set_size(btnAbout, 140, 46);
  lv_obj_align(btnAbout, LV_ALIGN_BOTTOM_MID, 0, -52);
  lv_obj_t* bTxt = lv_label_create(btnAbout);
  lv_label_set_text(bTxt, "PWR PAGE ->");
  lv_obj_set_style_text_font(bTxt, &lv_font_montserrat_20, 0);
  lv_obj_center(bTxt);
  lv_obj_add_event_cb(btnAbout, onAboutClicked, LV_EVENT_CLICKED, NULL);
}

// ------------------------------------------------------------------
// PWR screen: the battery gauge (labels refreshed by the lv_timer)
// ------------------------------------------------------------------

void createPwr(void) {
  pwrScr = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(pwrScr, lv_color_make(60, 25, 0), 0);

  lv_obj_t* title = lv_label_create(pwrScr);
  lv_label_set_text(title, "battery gauge");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(title, lv_color_white(), 0);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 14);

  battPct = lv_label_create(pwrScr);
  lv_label_set_text(battPct, "batt: -- %");
  lv_obj_set_style_text_font(battPct, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(battPct, lv_color_make(255, 220, 0), 0);
  lv_obj_align(battPct, LV_ALIGN_TOP_MID, 0, 70);

  battVolt = lv_label_create(pwrScr);
  lv_label_set_text(battVolt, "-- V  |  ADC --");
  lv_obj_set_style_text_font(battVolt, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(battVolt, lv_color_white(), 0);
  lv_obj_align(battVolt, LV_ALIGN_TOP_MID, 0, 128);

  lv_obj_t* scale = lv_label_create(pwrScr);
  lv_label_set_text(scale, "linear map: 3.0 V = 0%  ..  4.2 V = 100%");
  lv_obj_set_style_text_font(scale, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(scale, lv_color_make(150, 150, 150), 0);
  lv_obj_align(scale, LV_ALIGN_BOTTOM_MID, 0, -58);

  btnHome = lv_btn_create(pwrScr);
  lv_obj_set_size(btnHome, 120, 46);
  lv_obj_align(btnHome, LV_ALIGN_BOTTOM_MID, 0, -12);
  lv_obj_t* bTxt = lv_label_create(btnHome);
  lv_label_set_text(bTxt, "HOME");
  lv_obj_set_style_text_font(bTxt, &lv_font_montserrat_20, 0);
  lv_obj_center(bTxt);
  lv_obj_add_event_cb(btnHome, onHomeClicked, LV_EVENT_CLICKED, NULL);
}

// ------------------------------------------------------------------
// LVGL display + button-indev input registration (L8 pattern)
// ------------------------------------------------------------------

void buttonRead(lv_indev_drv_t* drv, lv_indev_data_t* data) {
  bool pressed = (digitalRead(BTN_PIN) == LOW);
  static bool last = false;
  if (pressed != last) {
    last = pressed;
    logLine("LV-IN", pressed ? "BOOT pressed (GPIO0)" : "BOOT released");
  }
  data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void lvglInit(void) {
#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print);
#endif
  lv_init();
  lv_disp_draw_buf_init(&draw_buf, buf, NULL, TFT_W * 40);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = TFT_W;
  disp_drv.ver_res = TFT_H;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  // BOOT button (GPIO0) = LV_INDEV_TYPE_BUTTON (L8 findings: it taps a
  // screen point; focusForIndev() keeps that point on the focused button).
  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_BUTTON;
  indev_drv.read_cb = buttonRead;
  btnIndev = lv_indev_drv_register(&indev_drv);
  btnPoint[0].x = 0;
  btnPoint[0].y = 0;
  lv_indev_set_button_points(btnIndev, btnPoint);

  inpGroup = lv_group_create();
  lv_group_set_default(inpGroup);

  createHome();
  createAbout();
  createPwr();

  lv_timer_create(tickCb, 1000, NULL);   // 1 s: runtime + battery gauge
  lv_scr_load(homeScr);
  lv_group_add_obj(inpGroup, btnNext);
  lv_group_focus_obj(btnNext);
  focusForIndev(btnNext);
}

// ------------------------------------------------------------------
// serial console (established L1-L8 pattern)
// ------------------------------------------------------------------

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L9 battery gauge lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Battery    : ADC GPIO%d, Vbatt = ADC-mV x2\n", BAT_ADC_PIN);
  Serial.printf("Gauge      : linear 3.0..4.2 V -> 0..100 %%\n");
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

void printHelp() {
  Serial.println("L9 battery gauge lab commands:");
  Serial.println("  batt  - read battery ADC/voltage/percent once");
  Serial.println("  home  - HOME screen");
  Serial.println("  about - ABOUT screen");
  Serial.println("  pwr   - PWR (battery gauge) screen");
  Serial.println("  info  - boot info");
  Serial.println("  help  - this list");
  Serial.println("Also: BOOT button advances to the next screen.");
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "home")  { onHomeClicked(NULL); }
        else if (line == "about") { onNextClicked(NULL); }
        else if (line == "pwr") { onAboutClicked(NULL); }
        else if (line == "batt") { readBattery(); printBattery(); }
        else if (line == "info") printBootInfo();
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
  pinMode(BAT_ADC_PIN, INPUT);

  strip.begin();
  strip.setBrightness(40);

  tft.init();
  tft.setRotation(HOME_ROTATION);

  readBattery();               // first reading before the UI starts
  lvglInit();

  printBootInfo();
  printHelp();
  logLine("TRACE", "ready - try 'batt', or BOOT through HOME/ABOUT/PWR");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  lv_timer_handler();       /* let the GUI do its work */
  handleSerial();
  delay(5);
}