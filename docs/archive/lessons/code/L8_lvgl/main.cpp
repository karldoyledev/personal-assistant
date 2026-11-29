#include <Arduino.h>
#include <TFT_eSPI.h>
#include <lvgl.h>
#include "Freenove_WS2812_Lib_for_ESP32.h"

// =================================================================
//  L8 LVGL GUI LAB  (Track A - learning)
//
//  LVGL v8.4.0 on the ILI9341 (FNK0104A, no touch) via a TFT_eSPI
//  flush callback (Tutorial_No_Touch Ch.11/12 style). Interactive UI:
//    - HOME screen : title/subtitle labels, a 1 s lv_timer seconds
//                    counter, and a "NEXT PAGE ->" button
//    - ABOUT screen: version label and a "HOME" button
//    - input       : the BOOT button (GPIO0, from L3) as an LVGL
//                    button indev (LV_INDEV_TYPE_BUTTON + lv_group)
//                    -> pressing BOOT "clicks" the focused button
//    - status LED  : WS2812 (GPIO42, from L4) - green on HOME,
//                    blue on ABOUT (visual feedback of screen switch)
// =================================================================

TFT_eSPI tft = TFT_eSPI();

#define HOME_ROTATION 1
#define TFT_W 320
#define TFT_H 240

#define BTN_PIN   0     // BOOT button, INPUT_PULLUP, press = LOW (L3)
#define LED_PIN   42    // WS2812 (L4)
#define LED_COUNT 1
#define CHANNEL   0

Freenove_ESP32_WS2812 strip(LED_COUNT, LED_PIN, CHANNEL, TYPE_GRB);

// --- LVGL display driver state ---
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[TFT_W * 40];          // partial flush buffer (320x40 px, 16bpp)

// --- UI objects / state ---
static lv_obj_t* homeScr    = NULL;
static lv_obj_t* aboutScr   = NULL;
static lv_obj_t* tickLabel  = NULL;
static lv_obj_t* btnNext    = NULL;
static lv_obj_t* btnHome    = NULL;
static lv_group_t* inpGroup = NULL;
static uint32_t seconds     = 0;

// LV_INDEV_TYPE_BUTTON maps each button id to a screen coordinate that it
// "taps" (see indev_button_proc in lv_indev.c). We keep this point on the
// center of whichever screen button is focused, so pressing BOOT clicks it.
static lv_indev_t* btnIndev = NULL;
static lv_point_t  btnPoint[1];

// ------------------------------------------------------------------
// serial helper (reused from L1-L7)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

// ------------------------------------------------------------------
// LVGL -> TFT flush (Tutorial Ch.11/12 my_disp_flush)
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
// WS2812 status LED (from L4) - mirrors the active screen
// ------------------------------------------------------------------

void setScreenLed(bool about) {
  uint8_t r = about ? 0 : 0;
  uint8_t g = about ? 0 : 255;
  uint8_t b = about ? 255 : 0;
  strip.setLedColorData(0, r, g, b);
  strip.show();
}

// ------------------------------------------------------------------
// screen switching (keeps one lv_group focused on the new button)
// ------------------------------------------------------------------

void showScreen(lv_obj_t* scr, lv_obj_t* focusBtn, bool about) {
  lv_scr_load(scr);
  lv_group_remove_all_objs(inpGroup);
  lv_group_add_obj(inpGroup, focusBtn);
  lv_group_focus_obj(focusBtn);
  setScreenLed(about);
}

// Aim the physical button's tap point at the center of the focused button.
void focusForIndev(lv_obj_t* obj) {
  if (!obj || !btnIndev) return;
  btnPoint[0].x = lv_obj_get_x(obj) + lv_obj_get_width(obj) / 2;
  btnPoint[0].y = lv_obj_get_y(obj) + lv_obj_get_height(obj) / 2;
  lv_indev_set_button_points(btnIndev, btnPoint);
}

void onNextClicked(lv_event_t* e) {
  logLine("LV", "button clicked: NEXT PAGE -> switching to ABOUT");
  showScreen(aboutScr, btnHome, true);
  focusForIndev(btnHome);
}

void onHomeClicked(lv_event_t* e) {
  logLine("LV", "button clicked: HOME -> switching back");
  showScreen(homeScr, btnNext, false);
  focusForIndev(btnNext);
}

// ------------------------------------------------------------------
// lv_timer: 1 s seconds counter on the HOME screen
// ------------------------------------------------------------------

void tickCb(lv_timer_t* t) {
  seconds++;
  if (tickLabel) lv_label_set_text_fmt(tickLabel, "runtime: %u s", seconds);
}

// ------------------------------------------------------------------
// HOME screen: labels + timer label + NEXT button
// ------------------------------------------------------------------

void createHome(void) {
  homeScr = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(homeScr, lv_color_black(), 0);

  lv_obj_t* title = lv_label_create(homeScr);
  lv_label_set_text(title, "L8 - LVGL GUI");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(title, lv_color_white(), 0);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 14);

  lv_obj_t* sub = lv_label_create(homeScr);
  lv_label_set_text(sub, "labels  |  screens  |  timers  |  input");
  lv_obj_set_style_text_font(sub, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(sub, lv_color_make(255, 255, 0), 0);
  lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 64);

  tickLabel = lv_label_create(homeScr);
  lv_label_set_text(tickLabel, "runtime: 0 s");
  lv_obj_set_style_text_font(tickLabel, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(tickLabel, lv_color_white(), 0);
  lv_obj_align(tickLabel, LV_ALIGN_TOP_MID, 0, 112);

  lv_obj_t* hint = lv_label_create(homeScr);
  lv_label_set_text(hint, "BOOT button = click the focused object");
  lv_obj_set_style_text_font(hint, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(hint, lv_color_make(128, 128, 128), 0);
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);

  btnNext = lv_btn_create(homeScr);
  lv_obj_set_size(btnNext, 150, 46);
  lv_obj_align(btnNext, LV_ALIGN_BOTTOM_MID, 0, -52);
  lv_obj_t* bNextTxt = lv_label_create(btnNext);
  lv_label_set_text(bNextTxt, "NEXT PAGE ->");
  lv_obj_set_style_text_font(bNextTxt, &lv_font_montserrat_20, 0);
  lv_obj_center(bNextTxt);
  lv_obj_add_event_cb(btnNext, onNextClicked, LV_EVENT_CLICKED, NULL);
}

// ------------------------------------------------------------------
// ABOUT screen: version label + HOME button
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
                     "no touch -> BOOT button input\n"
                     "1 s lv_timer counter on HOME");
  lv_obj_set_style_text_font(body, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(body, lv_color_white(), 0);
  lv_obj_align(body, LV_ALIGN_TOP_LEFT, 12, 70);

  btnHome = lv_btn_create(aboutScr);
  lv_obj_set_size(btnHome, 120, 46);
  lv_obj_align(btnHome, LV_ALIGN_BOTTOM_MID, 0, -52);
  lv_obj_t* bHomeTxt = lv_label_create(btnHome);
  lv_label_set_text(bHomeTxt, "HOME");
  lv_obj_set_style_text_font(bHomeTxt, &lv_font_montserrat_20, 0);
  lv_obj_center(bHomeTxt);
  lv_obj_add_event_cb(btnHome, onHomeClicked, LV_EVENT_CLICKED, NULL);
}

// ------------------------------------------------------------------
// LVGL display + button-indev input registration (Ch.11/12 pattern)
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

  // BOOT button (GPIO0) is the only input: LV_INDEV_TYPE_BUTTON.
  // The indev taps the screen at btn_points[btn_id]; we move that point to
  // the focused button's center in focusForIndev() (call after layout/focus).
  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_BUTTON;
  indev_drv.read_cb = buttonRead;
  btnIndev = lv_indev_drv_register(&indev_drv);
  btnPoint[0].x = 0;
  btnPoint[0].y = 0;
  lv_indev_set_button_points(btnIndev, btnPoint);

  // One group toggles focus between the screen buttons.
  inpGroup = lv_group_create();
  lv_group_set_default(inpGroup);

  createHome();
  createAbout();

  lv_timer_create(tickCb, 1000, NULL);   // 1 s runtime counter (timers)
  lv_scr_load(homeScr);             // start on HOME
  lv_group_add_obj(inpGroup, btnNext);
  lv_group_focus_obj(btnNext);
  focusForIndev(btnNext);           // aim BOOT tap at the NEXT button
}

// ------------------------------------------------------------------
// serial console (established L1-L7 pattern)
// ------------------------------------------------------------------

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L8 LVGL GUI lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("LVGL       : v%d.%d.%d, 16bpp, %ux%u, draw buf %ux40\n",
                lv_version_major(), lv_version_minor(), lv_version_patch(), TFT_W, TFT_H, TFT_W);
  Serial.printf("Input      : BOOT button (GPIO%d) as LV_INDEV_TYPE_BUTTON\n", BTN_PIN);
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

void printHelp() {
  Serial.println("L8 LVGL GUI lab commands:");
  Serial.println("  home   - switch to HOME screen");
  Serial.println("  about  - switch to ABOUT screen");
  Serial.println("  tick   - print the runtime counter (lv_timer)");
  Serial.println("  info   - boot info");
  Serial.println("  help   - this list");
  Serial.println("Also: press the BOOT button = click the focused LVGL button.");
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
        else if (line == "tick") Serial.printf("runtime: %u s\n", seconds);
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

  strip.begin();
  strip.setBrightness(40);

  tft.init();
  tft.setRotation(HOME_ROTATION);

  lvglInit();

  printBootInfo();
  printHelp();
  logLine("TRACE", "ready - watch the 1 s counter, then press BOOT to switch screens");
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