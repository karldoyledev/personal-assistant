# L9 — Battery gauge (ADC → voltage → %)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.5 (`Sketch_05.1_Battery_Voltage`) · Files: `code/L9_battery/main.cpp`, LVGL shell from L8

## Question
- How do I read the battery voltage from the onboard ADC and turn it into a charge **percentage** — including on the TFT?
- The board feeds Vbatt/2 into the ADC; how should the math and the gauge map work (and prove "sane readings")?

## Details
- **Built:** a third LVGL screen, **PWR**, added to the L8 shell (HOME → ABOUT → PWR → HOME ring; BOOT advances, LED = green/blue/amber). PWR shows `batt: N %` + `V: x.xxx V | ADC n`, refreshed every second by the existing `lv_timer`; a serial `batt` command dumps the same figures.
- **Key API / math:** `analogRead(PIN)` raw + `analogReadMilliVolts(PIN) * 2.0f / 1000.0f` for Vbatt (the board halves the battery into GPIO9); `batteryPercent()` = **linear 3.0 V → 0 % … 4.2 V → 100 %** Li-ion map (clamped).
- **Verified:** live battery present — readings `ADC 2393 → 4.120 V → 93 %` and `ADC 2367 → 4.090 V → 91 %` (stable, sane); PWR screen shows the live gauge (user-confirmed); BOOT ring navigation captured **12/12** presses correct.
- **Gotchas:** (1) the battery **needs the adapter cable** — with no battery the ADC reads ~0 V/0 % (still "sane"); (2) `analogReadMilliVolts` is in **millivolts** — the ×2/÷1000 scaling is easy to botch; (3) keep the gauge a *documented simple model* (linear) — real Li-ion curves are non-linear (fine for a lab).

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Battery ADC | **GPIO9**, Vbatt/2 into the pin | `analogRead(9)` raw ≈ 2393 |
| Voltage | `analogReadMilliVolts(9) × 2 / 1000` | e.g. 2060 mV → 4.120 V |
| Gauge | linear `3.0..4.2 V → 0..100 %` | clamped, Li-ion 1S |
| Screens | HOME → ABOUT → PWR → HOME (ring) | BOOT advances; serial `home/about/pwr` |
| LED (L4) | green HOME / blue ABOUT / amber PWR | screen mirror |
| LVGL gauge | 1 s `lv_timer` refreshes `battPct` + `battVolt` labels | only touches PWR objects |
| Console | USB CDC COM4/COM5 @ 921600 | `batt home about pwr info help` |

## Steps taken
1. Studied `Sketch_05.1_Battery_Voltage`: `BAT_ADC_PIN 9`, `analogReadMilliVolts * 2 / 1000`.
2. Extended the L8 LVGL shell: added `createPwr()` (gauge labels + HOME button), ring routing (`btnNext→ABOUT`, `btnAbout→PWR`, `btnHome→HOME`), amber LED state, and battery helpers (`readBattery`, `batteryPercent`, `printBattery`); `tickCb` now refreshes both the runtime counter and the gauge labels every 1 s.
3. Built → flashed → captured readings: connected battery → **4.12 V / 93 %**, repeat **4.09 V / 91 %** (stable, sane).
4. Verified the ring: serial `pwr` + physical **BOOT ×3** — 12/12 press→click→screen transitions captured; **user-confirmed** the PWR screen shows the live `batt %`.
5. Snapshot: `src/main.cpp` → `docs/lessons/code/L9_battery/main.cpp`.

## Findings & evidence

**Two `batt` reads** (stable, sane — a near-full 1S Li-ion):
```
ADC 2393 | V = 4.120 V (x2) | battery 93 %
ADC 2367 | V = 4.090 V (x2) | battery 91 %
```

**Screen ring with physical BOOT** (captured while the user pressed through HOME→ABOUT→PWR→HOME):
```
[116663] [LV-IN] BOOT pressed (GPIO0)
[116885] [LV-IN] BOOT released
[116886] [LV] button clicked: HOME -> back
[117119] [LV-IN] BOOT pressed (GPIO0)
[117285] [LV-IN] BOOT released
[117286] [LV] button clicked: NEXT PAGE -> ABOUT
[117578] [LV-IN] BOOT pressed (GPIO0)
[117774] [LV-IN] BOOT released
[117775] [LV] button clicked: PWR PAGE -> battery gauge
[118068] [LV-IN] BOOT pressed (GPIO0)
[118234] [LV-IN] BOOT released
[118235] [LV] button clicked: HOME -> back
... (12/12 transitions correct)
```

**user-confirmed:** PWR screen shows `batt: ~91 %` plus voltage, updating every second; LED amber on PWR, green on HOME, blue on ABOUT.

Observations:
- `analogReadMilliVolts` × 2 / 1000 is the whole sensing chain on this board; the raw ADC (~2390) and computed V (≈4.1 V) are mutually consistent.
- The linear 3.0–4.2 V model is a deliberate lab simplification — good enough for a gauge, not a fuel gauge.

## Issues & fixes
| Issue | Fix |
|---|---|
| **Would read 0 % with no battery/adapter** | Expected: the ADC floats low without the adapter cable. Document it; "sane readings" = real battery → sensible V/%, no battery → ~0 |
| **mV vs V scaling** | `analogReadMilliVolts` returns mV → `× 2 / 1000` for Vbatt (matching Ch.5) |
| **Gauge model curve** | Linear 3.0→4.2 V documented as a simplification (real curves droop at the tails) |
| BOOT-press plumbing | Reused the L8 `focusForIndev()` BUTTON-indev pattern — ring nav needed no new input code |

## Code
- `code/L9_battery/main.cpp` — the lab sketch (three-screen LVGL ring + battery gauge + serial console).
- Reuses `lib/lvgl` (L8), `lib/TFT_eSPI` (L2), BOOT button (L3), WS2812 (L4).

## Acceptance
- [x] Battery read on GPIO9 (`analogReadMilliVolts × 2`) — 4.12 V / 4.09 V captured
- [x] % shown on the TFT (PWR screen `batt: ~91 %`, live-updating, user-confirmed)
- [x] Sane readings: real battery → sensible V/% (93 % → 91 %), consistent ADC ↔ voltage
- [x] `batt` serial command + gauge screen proven; BOOT ring 12/12
- [x] Lesson note complete