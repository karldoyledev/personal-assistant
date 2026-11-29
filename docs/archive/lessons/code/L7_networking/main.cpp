#include <Arduino.h>
#include <WiFi.h>
#include <WiFiServer.h>
#include <HTTPClient.h>
#include <NetworkClient.h>
#include <NetworkClientSecure.h>
#include <TFT_eSPI.h>
#include "Freenove_WS2812_Lib_for_ESP32.h"

// =================================================================
//  L7 NETWORKING LAB  (Track A - learning)
//
//  WiFi connect + HTTP. Port of Freenove Tutorial_No_Touch Ch.9
//  (Sketch_09.1_WiFi_Web_Servers_LED) in client AND server form:
//    - STA mode joins a home Wi-Fi (credentials below - edit to taste)
//    - HTTP client GET right after boot (the lab's "one HTTP request")
//    - Tiny web server on port 80 -> page that turns the WS2812 LED
//      (GPIO42, from L4) red/green/blue - the Ch.9 tutorial reference.
//
//  `wifi`          (re)connect to Wi-Fi
//  `ip`            show link status / IP / RSSI / gateway
//  `http [url]`    HTTP GET (full http:// or https:// URL; no arg = example.com)
//  `server`        start the port-80 LED page (Ch.9)
//  `stop`          stop the web server
//  `led r,g,b`     set the WS2812 directly
// =================================================================

TFT_eSPI tft = TFT_eSPI();

// --- Wi-Fi credentials (edit before flashing) ---
const char* WIFI_SSID = "Watashi-wa-WaiFai-desu";
const char* WIFI_PASS = "HighPressureWashingMachine1!";

// --- defaults ---
const char*  DEF_HTTP_URL   = "http://example.com/"; // plain HTTP -> no TLS needed
const uint32_t WIFI_TIMEOUT_MS = 20000;  // max wait to join the network
const uint32_t WIFI_RETRY_MS   = 10000;  // loop() retry delay after a drop
const uint16_t HTTP_TIMEOUT_MS = 10000;  // HTTPClient::setTimeout() is in MILLISECONDS (core 3.3.x)
const uint16_t SERVER_PORT     = 80;

// --- WS2812 LED (reused from L4) - target of the web-server page ---
#define LED_PIN   42
#define LED_COUNT 1
#define CHANNEL   0
Freenove_ESP32_WS2812 strip(LED_COUNT, LED_PIN, CHANNEL, TYPE_GRB);
bool ledOn[3] = { false, false, false };   // R, G, B toggles

const uint8_t HOME_ROTATION = 1;

WiFiServer httpServer(SERVER_PORT);
bool    serverOn       = false;
bool    wifiConnecting = false;

// ------------------------------------------------------------------
// serial helpers (reused from L1-L6)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  Serial.printf("[%6lu ms] [%s] %s\n", millis(), tag, msg);
}

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | L7 networking lab | boot OK");
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("CPU clock  : %u MHz\n", F_CPU / 1000000UL);
  Serial.printf("Flash      : %u MB\n", ESP.getFlashChipSize() / (1024UL * 1024UL));
  Serial.printf("Free heap  : %d bytes\n", ESP.getFreeHeap());
  Serial.printf("WiFi       : SSID \"%s\" (STA mode)\n", WIFI_SSID);
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.println("==============================");
}

// ------------------------------------------------------------------
// TFT status screen (L2 pattern)
// ------------------------------------------------------------------

void drawStatus(const char* line1, const char* line2) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextFont(4);
  tft.drawString("L7 networking", 10, 6, 4);

  tft.setTextFont(2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("WiFi connect + HTTP (Ch.9)", 10, 46, 2);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(line1, 10, 84, 2);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString(line2, 10, 112, 2);
}

// ------------------------------------------------------------------
// WS2812 LED helpers (web-server target, from L4)
// ------------------------------------------------------------------

void ledApply() {
  uint8_t r = ledOn[0] ? 255 : 0;
  uint8_t g = ledOn[1] ? 255 : 0;
  uint8_t b = ledOn[2] ? 255 : 0;
  strip.setLedColorData(0, r, g, b);
  strip.show();
}

void ledAllOff() {
  ledOn[0] = ledOn[1] = ledOn[2] = false;
  ledApply();
}

void logLedState(const char* why) {
  char msg[48];
  snprintf(msg, sizeof(msg), "%s: R%d G%d B%d", why, ledOn[0], ledOn[1], ledOn[2]);
  logLine("LED", msg);
}

void ledCmd(const String& rest) {
  int c1 = rest.indexOf(',');
  int c2 = rest.indexOf(',', c1 + 1);
  if (c1 < 0 || c2 < 0) {
    Serial.println("> usage: led r,g,b  (0..255 each)");
    return;
  }
  uint8_t r = (uint8_t)rest.substring(0, c1).toInt();
  uint8_t g = (uint8_t)rest.substring(c1 + 1, c2).toInt();
  uint8_t b = (uint8_t)rest.substring(c2 + 1).toInt();
  esp_err_t e = strip.setLedColorData(0, r, g, b);
  esp_err_t s = strip.show();
  ledOn[0] = (r > 0); ledOn[1] = (g > 0); ledOn[2] = (b > 0);
  char msg[48];
  snprintf(msg, sizeof(msg), "led %u,%u,%u (set err %d, show err %d)", r, g, b, (int)e, (int)s);
  logLine("LED", msg);
}

// ------------------------------------------------------------------
// WiFi (STA client)
// ------------------------------------------------------------------

const char* wlText(wl_status_t s) {
  switch (s) {
    case WL_IDLE_STATUS:     return "idle";
    case WL_NO_SSID_AVAIL:   return "no-ssid";
    case WL_CONNECTED:       return "connected";
    case WL_CONNECT_FAILED:  return "connect-failed";
    case WL_CONNECTION_LOST: return "connection-lost";
    case WL_DISCONNECTED:    return "disconnected";
    default:                 return "?";
  }
}

// ESP-IDF disconnect reason codes -> human text (the "why" of a failed join)
const char* wifiReasonText(uint8_t reason) {
  switch (reason) {
    case 1:  return "unspecified";
    case 2:  return "auth expired";
    case 3:  return "auth leave";
    case 4:  return "assoc expired";
    case 5:  return "assoc too many";
    case 6:  return "not authed";
    case 7:  return "not assoced";
    case 8:  return "assoc leave";
    case 15: return "4-way handshake timeout (bad password / wrong auth)";
    case 16: return "IE in 4-way differs";
    case 18: return "group key timeout";
    case 24: return "EAPOL failed";
    case 25: return "SAE wrong key (password?)";
    case 26: return "cipher suite rejected";
    case 200: return "MIC failure -> wrong password!";
    case 201: return "AP not found / no ssid";
    case 202: return "auth fail";
    case 203: return "assoc fail";
    default:  return "?";
  }
}

// WiFi task callback: log connect state + the disconnect reason in real time
void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
    logLine("WIFI", "event: STA connected to AP");
  } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    uint8_t r = info.wifi_sta_disconnected.reason;
    char msg[64];
    snprintf(msg, sizeof(msg), "event: STA disconnected, reason %u (%s)", r, wifiReasonText(r));
    logLine("WIFI", msg);
  } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    logLine("WIFI", "event: got IP from AP");
  }
}

void wifiConnect() {
  if (wifiConnecting) return;
  wifiConnecting = true;

  char msg[48];
  snprintf(msg, sizeof(msg), "connecting to %s", WIFI_SSID);
  logLine("WIFI", msg);
  drawStatus("wifi: connecting...", WIFI_SSID);

  WiFi.disconnect(true, true);          // clean slate
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < WIFI_TIMEOUT_MS) {
    delay(200);
    Serial.print('.');
  }
  Serial.println();
  wifiConnecting = false;

  if (WiFi.status() == WL_CONNECTED) {
    snprintf(msg, sizeof(msg), "connected - IP %s", WiFi.localIP().toString().c_str());
    logLine("WIFI", msg);
    snprintf(msg, sizeof(msg), "rssi %d dBm | gateway %s",
             WiFi.RSSI(), WiFi.gatewayIP().toString().c_str());
    drawStatus(WiFi.localIP().toString().c_str(), msg);
  } else {
    logLine("WIFI", "FAILED - not connected (loop will retry)");
    drawStatus("wifi: FAILED", "type 'wifi' to retry");
  }
}

void printWiFiInfo() {
  wl_status_t s = WiFi.status();
  Serial.printf("WiFi status : %s (%d)\n", wlText(s), (int)s);
  if (s == WL_CONNECTED) {
    Serial.printf("SSID        : %s\n", WiFi.SSID().c_str());
    Serial.printf("IP          : %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("Gateway     : %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("Subnet      : %s\n", WiFi.subnetMask().toString().c_str());
    Serial.printf("MAC         : %s\n", WiFi.macAddress().c_str());
    Serial.printf("RSSI        : %d dBm\n", WiFi.RSSI());
  }
  Serial.printf("Web server  : %s (port %u)\n", serverOn ? "ON" : "OFF", SERVER_PORT);
}

// passive -> active 2.4 GHz scan; prints every AP we can see (diagnosis aid)
void wifiScan() {
  logLine("WIFI", "scanning networks (up to 15 s)...");
  drawStatus("wifi: scanning...", "nearby networks");
  int16_t n = WiFi.scanNetworks();   // sync scan
  if (n < 0) {
    logLine("WIFI", "scan FAILED");
    drawStatus("wifi: scan failed", "type 'help'");
    return;
  }
  Serial.printf("scan done - %d network(s) found:\n", n);
  for (int16_t i = 0; i < n; i++) {
    bool target = (WiFi.SSID(i) == WIFI_SSID);
    Serial.printf("  %2d: ch %2d  rssi %4d dBm  %-5s  %s%s\n",
                  (int)i, (int)WiFi.channel(i), (int)WiFi.RSSI(i),
                  WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "open" : "pass",
                  WiFi.SSID(i).c_str(),
                  target ? "   <- target" : "");
  }
  WiFi.scanDelete();
  char msg[48];
  snprintf(msg, sizeof(msg), "scan done - %d network(s)", n);
  drawStatus(msg, WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "not connected");
}

// drop-detection: reconnect on a schedule while disconnected
void wifiMaintain() {
  if (wifiConnecting || WiFi.status() == WL_CONNECTED) return;
  static uint32_t lastTry = 0;
  if (millis() - lastTry >= WIFI_RETRY_MS) {
    lastTry = millis();
    wifiConnect();
  }
}

// ------------------------------------------------------------------
// HTTP client (the lab's "one HTTP request")
// ------------------------------------------------------------------

void httpGet(const String& url) {
  if (WiFi.status() != WL_CONNECTED) {
    logLine("HTTP", "not connected - run 'wifi' first");
    drawStatus("http: no wifi", "type 'wifi' first");
    return;
  }
  char msg[48];
  snprintf(msg, sizeof(msg), "GET %s", url.c_str());
  logLine("HTTP", msg);

  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);

  // This core (Arduino ESP32 3.3.x) moved TLS options to the client object:
  // https URLs go over NetworkClientSecure with setInsecure() (lab: accept
  // any TLS cert), plain http:// URLs use an ordinary NetworkClient.
  NetworkClient       plainTcp;
  NetworkClientSecure tlsTcp;
  String urlLower = url;
  urlLower.toLowerCase();
  bool ok = false;
  if (urlLower.startsWith("https://")) {
    tlsTcp.setInsecure();
    ok = http.begin(tlsTcp, url);
  } else {
    ok = http.begin(plainTcp, url);
  }

  if (!ok) {
    logLine("HTTP", "begin FAILED (bad URL?)");
    drawStatus("http: begin failed", "check URL / type 'help'");
    return;
  }

  int code = http.GET();
  if (code > 0) {
    String body = http.getString();
    snprintf(msg, sizeof(msg), "GET -> %d (%u B)", code, (unsigned)body.length());
    logLine("HTTP", msg);

    String shortUrl = url;
    if (shortUrl.length() > 16) shortUrl = shortUrl.substring(0, 16) + "..";
    drawStatus(msg, shortUrl.c_str());

    Serial.printf("[HTTP] response body (%u B):\n", (unsigned)body.length());
    size_t shown = body.length() < 1024 ? body.length() : 1024;
    for (size_t i = 0; i < shown; i++) Serial.print(body[i]);
    if (body.length() > shown)
      Serial.printf("\n... (%u more bytes)\n", (unsigned)(body.length() - shown));
    Serial.println();
  } else {
    snprintf(msg, sizeof(msg), "http GET failed (code %d)", code);
    logLine("HTTP", msg);
    drawStatus(msg, "check URL / network");
  }
  http.end();
}

// ------------------------------------------------------------------
// web server (port 80) - Ch.9 style LED control page
// ------------------------------------------------------------------

void serverStart() {
  if (WiFi.status() != WL_CONNECTED) {
    logLine("HTTP", "not connected - run 'wifi' first");
    drawStatus("server: no wifi", "type 'wifi' first");
    return;
  }
  if (serverOn) {
    logLine("HTTP", "already running");
    return;
  }
  httpServer.begin();
  serverOn = true;
  logLine("HTTP", "web server ON (port 80)");
  char msg[48];
  snprintf(msg, sizeof(msg), "http://%s/", WiFi.localIP().toString().c_str());
  Serial.printf("Open %s in a browser to toggle the LED.\n", msg);
  drawStatus("server ON", msg);
}

void serverStop() {
  if (!serverOn) {
    Serial.println("> server already stopped");
    return;
  }
  httpServer.stop();
  serverOn = false;
  ledAllOff();
  logLine("HTTP", "web server stopped");
  drawStatus("server stopped", "type 'help'");
}

void handleWebClient() {
  WiFiClient client = httpServer.accept();
  if (!client) return;

  char msg[48];
  snprintf(msg, sizeof(msg), "client from %s", client.remoteIP().toString().c_str());
  logLine("HTTP", msg);

  String request = "";
  String currentLine = "";
  uint32_t lastActivity = millis();

  // Read until the blank line that ends the request headers (tutorial style).
  while (client.connected() && (millis() - lastActivity) < 5000) {
    if (!client.available()) continue;
    lastActivity = millis();
    char c = (char)client.read();
    request += c;
    if (c == '\n') {
      if (currentLine.length() == 0) break;   // headers done
      currentLine = "";
    } else if (c != '\r') {
      currentLine += c;
    }
  }

  // LED toggles from GET /<color>/ON|OFF (mirrors Sketch_09.1).
  const char* colors[3] = { "red", "green", "blue" };
  bool toggled = false;
  for (int i = 0; i < 3; i++) {
    if (request.indexOf(String("/") + colors[i] + "/") >= 0) {
      ledOn[i] = (request.indexOf(String("/") + colors[i] + "/ON") >= 0);
      toggled = true;
    }
  }
  if (toggled) {
    ledApply();
    logLedState("web toggle");
  }
  char reqMsg[96];
  snprintf(reqMsg, sizeof(reqMsg), "req(%u): %s", (unsigned)request.length(), request.substring(0, 80).c_str());
  logLine("HTTP", reqMsg);

  // Small HTML page.
  client.println("HTTP/1.1 200 OK");
  client.println("Content-type:text/html");
  client.println("Connection: close");
  client.println();
  client.println("<!DOCTYPE html><html><head><meta charset=\"UTF-8\">");
  client.println("<title>L7 ESP32 LED</title>");
  client.println("<style>body{font-family:Segoe UI,sans-serif;text-align:center;margin:2em}a{margin:8px;text-decoration:none;border:1px solid #888;padding:6px 14px}</style>");
  client.println("</head><body>");
  client.println("<h1>L7 networking - ESP32 LED</h1>");
  client.println("<p>Device IP: " + WiFi.localIP().toString() + "</p>");
  for (int i = 0; i < 3; i++) {
    client.printf("<p><b>%s:</b> %s | <a href=\"/%s/ON\">ON</a> <a href=\"/%s/OFF\">OFF</a></p>",
                   colors[i], ledOn[i] ? "ON" : "OFF", colors[i], colors[i]);
  }
  client.println("</body></html>");
  client.stop();
  logLine("HTTP", "response sent, client closed");
}

// ------------------------------------------------------------------
// serial console (established L1-L6 pattern)
// ------------------------------------------------------------------

void refreshStatus() {
  if (WiFi.status() == WL_CONNECTED) {
    char l2[48];
    snprintf(l2, sizeof(l2), "rssi %d dBm | server %s", WiFi.RSSI(), serverOn ? "ON" : "OFF");
    drawStatus(WiFi.localIP().toString().c_str(), l2);
  } else {
    drawStatus("wifi: not connected", "type 'wifi' to connect");
  }
}

void printHelp() {
  Serial.println("L7 networking lab commands:");
  Serial.println("  wifi         - (re)connect to Wi-Fi");
  Serial.println("  scan         - list nearby Wi-Fi networks (diagnosis)");
  Serial.println("  ip           - link status, IP, RSSI, gateway");
  Serial.println("  http <url>   - HTTP GET: full http:// or https:// URL (or just 'http' for example.com)");
  Serial.println("  server       - start web page on port 80 (LED control, Ch.9)");
  Serial.println("  stop         - stop the web server");
  Serial.println("  led r,g,b    - set the WS2812 LED directly (0..255 each)");
  Serial.println("  info         - boot info");
  Serial.println("  home         - redraw status screen");
  Serial.println("  help         - this list");
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        if (line == "wifi")      wifiConnect();
        else if (line == "scan") wifiScan();
        else if (line == "ip")   printWiFiInfo();
        else if (line == "http") httpGet(DEF_HTTP_URL);
        else if (line.startsWith("http://") || line.startsWith("https://")) httpGet(line);
        else if (line == "server") serverStart();
        else if (line == "stop") serverStop();
        else if (line.startsWith("led ")) ledCmd(line.substring(4));
        else if (line == "info") printBootInfo();
        else if (line == "home") refreshStatus();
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

  bool ledOk = strip.begin();
  strip.setBrightness(40);
  logLine("LED", ledOk ? "WS2812 begin OK (GPIO42)" : "WS2812 begin FAILED!");
  ledAllOff();

  WiFi.onEvent(onWiFiEvent);   // log STA connect/disconnect reasons

  tft.init();
  tft.setRotation(HOME_ROTATION);
  drawStatus("booting...", "wifi connect + HTTP");

  printBootInfo();
  wifiConnect();

  if (WiFi.status() == WL_CONNECTED) {
    logLine("TRACE", "boot demo: one HTTP request");
    httpGet(DEF_HTTP_URL);          // the lab's acceptance: one HTTP request
  }
  printHelp();
  logLine("TRACE", "ready - try 'ip', 'http <url>', 'server'");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  handleSerial();
  wifiMaintain();
  if (serverOn) handleWebClient();
}