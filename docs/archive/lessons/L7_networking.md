# L7 — Networking (WiFi connect + HTTP client/server)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.9 (`Sketch_09.1_WiFi_Web_Servers_LED`) · Files: `code/L7_networking/main.cpp`, `tools/serial_capture.py`

## Question
- How do I join a home Wi-Fi from the ESP32-S3 and prove the link with one HTTP request?
- How does the board behave when the join or HTTP request fails (diagnosis), and how do I serve a page back (the Ch.9 web-server demo)?

## Details
- **Built:** a small networking hub in client **and** server form. STA connects to Wi-Fi at boot, fires one HTTP GET (`http://example.com/`), then leaves a serial console (`wifi`, `ip`, `http <url>`, `scan`, `server`, `stop`, `led r,g,b`, `info`, `home`, `help`) plus a mini web server on port 80 whose page toggles the L4 WS2812 LED red/green/blue.
- **Key API:** `WiFi.begin()/status()/localIP()/RSSI()`, `WiFi.scanNetworks()` (sync scan), `WiFi.onEvent()` (real-time STA connect/disconnect reason codes), `HTTPClient.begin(client, url) → GET() → getString()`, `WiFiServer.accept()` + request-line parsing.
- **Verified:** joined `Watashi-wa-WaiFai-desu` (ch 2, RSSI −63 dBm, IP 192.168.1.16); HTTP GET `http://example.com/` → **200, 577 B** with full body printed; web page served to the PC (`curl` → HTTP 200, 572 B); `/red/ON` + `/red/OFF` toggles turned the LED **red on → off** (user-confirmed + server logs).
- **Gotchas:** (1) `HTTPClient::setTimeout()` is in **milliseconds** in core 3.3.12 — passing `10` meant 10 ms → every GET failed instantly with `-11` (read timeout). (2) This core has **no `HTTPClient::setInsecure()`** — TLS is configured on `NetworkClientSecure` and passed into `begin()`. (3) The Freenove `rmtWrite()` returns a *bool* but the lib returns it as `esp_err_t`, so `show()` reporting `err 1` actually means **success** (`true`). (4) `WiFiServer.available()` was renamed `accept()`. (5) The chip can't HTTP-GET its own server: the client call blocks `loop()`, so the server never gets to answer.

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Wi-Fi (radio) | 2.4 GHz STA, ch 2 | ESP32-S3 is 2.4 GHz only |
| Network | 192.168.1.16 (DHCP), gw 192.168.1.1 | RSSI −63 dBm |
| HTTP client | `http://example.com/` or any URL | HTTPS via `NetworkClientSecure.setInsecure()` |
| Web server | port 80, HTML page | toggles WS2812 (`/red|green|blue/ON|OFF`) |
| WS2812 LED | GPIO42 (1 LED, GRB, RMT ch 0), brightness 40 | from L4 |
| Console | USB CDC COM4/COM5 @ 921600 | `wifi ip http scan server stop led info home help` |

## Steps taken
1. Wrote `src/main.cpp`: STA connect + timeout/retry, HTTP client, port-80 web server with LED page (Ch.9 port from `Sketch_09.1_WiFi_Web_Servers_LED`), serial console and TFT status.
2. Built → flashed (download-mode dance, COM4↔COM5 drift) → WiFi kept timing out for several attempts.
3. Added `scan` → target AP visible (ch 2, −52 dBm) → SSID/range/radio fine; router had been throttling after the repeated rapid re-auth attempts; left it alone, then a fresh attempt **joined**.
4. Added `WiFi.onEvent` disconnect-reason logging (for the lab and future debugging).
5. HTTP GET failed `-11` instantly → found the timeout unit mismatch (ms, not s) → fixed → GET `http://example.com/` → **200, 577 B** with body.
6. Started the web server; `curl http://192.168.1.16/` from the PC → 200 (572 B); `/red/ON` and `/red/OFF` toggled the LED (user-confirmed red on → off; server log shows `web toggle: R1 G0 B0`).
7. Snapshot: `src/main.cpp` → `docs/lessons/code/L7_networking/main.cpp`.

## Findings & evidence

**Wi-Fi scan** (target present and reachable):
```
scan done - 11 network(s) found:
   0: ch  2  rssi  -52 dBm  pass   Watashi-wa-WaiFai-desu   <- target
   1: ch 11  rssi  -61 dBm  pass   SKYTTY8C
   ...
```

**Connected** (`ip`):
```
WiFi status : connected (3)
SSID        : Watashi-wa-WaiFai-desu
IP          : 192.168.1.16
Gateway     : 192.168.1.1
MAC         : 14:C1:9F:D1:B5:B0
RSSI        : -63 dBm
```

**One HTTP request** (the lab's acceptance — GET → 200 with body):
```
[44569 ms] [HTTP] GET http://example.com/
[44622 ms] [HTTP] GET -> 200 (577 B)
[HTTP] response body (577 B):
<!doctype html><html lang=en>...<title>Example Domain</title>...
```

**Web server + LED** (curl from the PC, `192.168.1.14`; the LED went red then off):
```
[160896] [HTTP] client from 192.168.1.14
[160901] [LED]  web toggle: R0 G0 B0      <- GET /red/OFF
[162021] [HTTP] client from 192.168.1.14
[162025] [LED]  web toggle: R1 G0 B0      <- GET /red/ON  (LED red)
[165093] [HTTP] client from 192.168.1.14
[165118] [LED]  web toggle: R0 G0 B0      <- GET /red/OFF
```

**user-confirmed:** LED clearly red during the 3 s ON window (brightness 40), then off.

Observations:
- A steady 2.4 GHz network + correct credentials join in ~2–5 s; the earlier failures were AP-side throttling of a client that hammered it with rapid reconnects (both manual `wifi` and the 10 s auto-retry). After a pause it joined first try.
- `setTimeout(10000)` (ms) is the correct call in core 3.3.12; the classic `10` seconds habit from Arduino 2.x silently becomes 10 ms.
- int32/uint32 printf format warnings in core 3.3.x are pre-existing across L1–L6 and harmless.

## Issues & fixes
| Issue | Fix |
|---|---|
| **WiFi never joined at first (×2 attempts, 20 s timeouts)** | `scan` proved the SSID/RSSI/radio were fine — the router throttled rapid re-auth attempts (`WiFi.disconnect`+reconnect every 10 s). Slowed down, then a fresh attempt joined in seconds. Also added `WiFi.onEvent` reason logging for future diagnosis |
| **HTTP GET always failed `-11` (read timeout) in ~50 ms** | `HTTPClient::setTimeout()` is **ms** in core 3.3.12; had passed `10` (i.e. 10 ms) → now `HTTP_TIMEOUT_MS = 10000`. GET → 200 |
| **`setInsecure()` unknown on `HTTPClient`** | TLS moved to the client: create `NetworkClientSecure`, `setInsecure()`, pass it to `http.begin(tlsClient, url)`; plain `http://` uses a `NetworkClient` |
| **`WiFiServer::available()` deprecated** | Use `accept()` in this core |
| **`led ...` → `show err 1` but LED worked** | `rmtWrite()` returns `bool`; the Freenove lib returns it straight as `esp_err_t` → `true` (=1) is *success*. Read it as "set OK / transmit OK" |
| **LED unnoticeable at brightness 20** | Raised `strip.setBrightness(40)` |
| **ESP couldn't GET its own server page (`-1`)** | The client call blocks `loop()`; use a browser/curl from another host (or a task). Not a firmware bug |
| Re-flash / silent console / port drift | Standard L1 routine: download-mode dance, power-cycle, COM4↔COM5 re-detect |

## Code
- `code/L7_networking/main.cpp` — the lab sketch (WiFi client + HTTP + web server + serial console).
- Reuses `lib/Freenove_WS2812_Lib_for_ESP32` (L4) for the web-page LED target.

## Acceptance
- [x] Joined a real Wi-Fi network (SSID visible on `scan`, status `connected`, IP 192.168.1.16, RSSI logged)
- [x] One HTTP request verified on hardware: GET `http://example.com/` → **200, 577 B**, body printed
- [x] Web server page served over LAN (`curl` → HTTP 200, 572 B) and `/red/ON|OFF` toggled the WS2812 LED (server log + user-confirmed)
- [x] Lesson note complete