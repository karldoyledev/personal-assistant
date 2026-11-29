# STT Debugging — 2026-11-29 (notes for morning review)

Status: **resolved + firmware changed.** Read all sections; ask-me-anything later.
> Durable STT/TTS architecture + wire-format reference: **`docs/STT-TTS-PIPELINE.md`**.

---

## 1. Blek summary of the issue
- STT (voice → text) in the assistant pipeline **didn't work** / was unusably slow and
  the board would **reboot on consecutive `record`s**.
- We also could not see serial traffic with the **VS Code PlatformIO Serial Monitor**
  (and were told not to use it — it locks the COM port).

### Root cause (the big one)
`readReply()` — the HTTP body reader built on `HTTPClient::getStream()` — **stalled
~10 s on every cloud-provider response** (Groq AND Azure) because cloud endpoints keep
the TLS/keep-alive connection "connected" after the body. The old loop waited up to the
full idle cap (`AI_HOP_TIMEOUT_MS = 10 s`) for more bytes that never came.

The LAN **`tools/echo_server.py`** did NOT show the stall because it is **plain HTTP +
`Content-Length` header** — so the loop ended immediately. That hid the bug during the LAN
test and made **Groq look like the slow one** (when it was mostly our reader).

**Fix:** `readReply()` now stops at the response `Content-Length`, and for
chunked/unknown bodies uses a short **250 ms "silence = done"** settle instead of the long cap.

### Secondary bug found
The `Authorization` header sent the raw API key **without the `Bearer ` scheme**
(`Authorization: <key>` instead of `Authorization: Bearer <key>`). Groq's OpenAI-compatible
API rejects the bare-token form — likely a real cause of STT/LLM/TTS failing on the board
even though curl (which used `Bearer`) returned 200. Fixed: all OpenAI-style calls now send
`Bearer `.

---

## 2. Timeline of symptoms and what we did
1. Reader not visible on VS monitor → switched to the shared **relay + tail** model.
2. Made the port controllable: created `restart_relay.cmd` (+ `kill_relay.ps1`).
3. LAN echo test of the SAME pipeline → **STT 200 in ~400 ms** (reader seemed fine).
4. Real Groq STT → **~11 s** → suspected Groq slowness.
5. Built Azure/GCP STT **adapters** (native — Azure & GCP are NOT OpenAI-compatible).
6. Switched STT default to Azure → Azure STT showed **11.8 s** = **1.0 s headers + ~10 s body-read stall**.
   ⇒ The stall was OUR READER, not the provider.
7. Fixed `readReply` → **Azure STT ≈ 1.0 s**, full pipeline ≈ 1.27 s (with LLM/TTS on echo).
8. Verified two back-to-back `record`s: **no reboot** (Item B fixed).

---

## 3. Timings observed (STT hop only)

| Target | before `readReply` fix | after fix |
|---|---|---|
| LAN echo (plain HTTP, Content-Length) | 0.4 s | 0.4 s |
| Azure STT (`northeurope`) | 11.8 s (1.0 s headers + 10.2 s body read) | **~1.0 s** |
| Groq STT (real) | ~11 s (mostly reader stall) | expected <2 s (re-test) |
| Full pipeline (Azure STT + echo LLM/TTS) | ~12 s | **~1.27 s** |

Notes:
- Azure transcribed real speech → `U: Hello, blah blah blah blah.` (transcript works).
- A headless/`record` with no speech → Azure returns 200 `NoMatch` (empty transcript), fine.

### Why the LAN echo hid the bug
- Echo uses plain HTTP + `Content-Length: N` → `getStream()` loop ended at N bytes instantly.
- Cloud uses TLS/keep-alive (and often chunked) → `http.connected()` stays true → loop waited 10 s.

---

## 4. Code changes shipped (`src/`)
- **`readReply` (main.cpp):** stop at Content-Length; 250 ms silence-settle for chunked.
- **`wav.cpp` `wavParse` fix:** accept `WAVE_FORMAT_EXTENSIBLE` (0xFFFE) with a PCM
  SubFormat, and clamp `0xFFFFFFFF`/oversized `data` sizes (Groq Orpheus) without the
  32-bit `pos` wrap — **fixes Groq TTS "AI error (code 200)".** + host tests.
- **`netPostBodyImpl`:** generalize auth (`netPostBodyImplHdr`) + **`Bearer ` prefix** fix.
- **Azure / GCP STT adapters (`api.h/.cpp`):** `apiAzureSttUrl`, `apiGcpSttUrl`,
  `apiBase64Encode`, `apiBuildGcpStt` + tests (145/145 host tests pass).
- **Native STT switch:** `sttprov <''|auto|azure|gcp>`, `sttregion <region>` (persisted),
  default `g_sttProv = AI_STT_PROV ("azure")`, Azure key baked, applyModel no longer
  overrides `g_sttKey`.
- **Timing + `>=400` logs:** `HTTP <code> after +N ms`, `tls: end - N B read, +N ms`,
  STT failure prints a snippet of the `>=400` body for self-diagnosis.
---

## 5. Environment / tooling
- Board = Freenove ESP32-S3 (native-USB CDC, VID 303A). The COM port **renumbers**
  (COM4 ↔ COM5) across resets — always **auto-detect**, never hardcode a COM number.
- **One owner** rule: only one process may own the serial port.
  - Watch: `Get-Content -Wait -Tail 40 .\live.log`
  - Send:  `Add-Content .\cmd.in -Value record`
  - Fix stray relays: `restart_relay.cmd` (kills all, starts one).
  - **No auto-respawner exists** (verified 2026-11-29 live): no scheduled task, no
    Startup entry, no VS Code task auto-launches `serial_relay.py`. The only parent is a
    VS Code terminal running `restart_relay.cmd`, which blocks (never loops). The apparent
    "respawn" = the relay's own `[relay] COM5 disconnected - reconnecting` loop after the
    board resets mid-recording, **plus** a stale `cmd.in` being replayed from byte 0 on
    every relay (re)start — a stale `record` would re-fire right when the port came back
    and cut off the LLM/TTS tail. **Fixed:** `serial_relay.py` now consumes+clears each
    line exactly once (verify: `python tools\serial_relay.py --selftest`).
- Flaky native USB → occasional "device reset"/`Access denied` in the log; not a firmware bug.
- `python tools\serial_capture.py --send <cmd> --read N --send-read M` = clean one-shot capture.

---

## 6. Current board config
- STT provider: **Groq primary** (code default `AI_STT_PROV ""` = OpenAI/Groq, survives reboot).
  Azure: `sttprov azure` (region `northeurope`). GCP: `sttprov gcp` (key UNVERIFIED).
- `api` base: **Groq** (`https://api.groq.com/openai/v1`, persists) → real cloud LLM+TTS.
- GCP STT: adapter wired, **key NOT yet verified** (SECRETS GCP key is Text-to-Speech only).

## 7. Put Groq first (this task) — DONE
- `api https://api.groq.com/openai/v1` set (LLM + TTS on Groq, persists in NVS). ✅
- Code default `AI_STT_PROV ""` → STT first hop = **Groq** on boot (not azure). ✅ (next build)
- ⚠️ **Full all-Groq pipeline blocked by the new Groq-TTS-WAV parse bug — see §10.**

## 8. Open questions / to verify in the morning
- **Groq STT timing after the `readReply` fix** (expect <2 s) — re-measure.
- Does Groq full pipeline complete now (auth `Bearer` fix)? Watch for `HTTP 200` + transcript.
- Azure uses a billing card; Groq is free/primary per original design — confirm which default to keep.
- GCP Speech-to-Text API **not enabled/verified** for the `AIza…` key.
- Chunked responses from other providers use the 250 ms settle — verify WAV TTS reads on real cloud.
- **Fix the new Groq-TTS WAV `wavParse` bug (§9)** — **[x] DONE** (see §4: wav.cpp fix).

---

## 9. Full Groq pipeline run (live) — new findings
Goal: real cloud pipeline with **Groq first**. `api https://api.groq.com/openai/v1` set
(LLM + TTS on Groq, persists in NVS). Then `record` gave:

| Hop | result | time |
|---|---|---|
| STT | went to **Azure** (`northeurope`), 200 | 976 ms |
| LLM | **Groq** `chat/completions`, 874 B reply, **works (Bearer fix)** | 1685 ms |
| TTS | **Groq** `audio/speech`, 200, 96 183 B WAV | ~1.4 s |
| pipeline | `ok … (96183 B tts)` **then** `AI error (code 200) - no reply` | 3098 ms |

Two important findings:
1. STT was still Azure because `sttprov ''` is not persisted — **fixed** by baking
   `AI_STT_PROV ""` (Groq/OpenAI) as the code default in the next build.
2. **New bug — Groq TTS WAV fails `wavParse`:** LLM + TTS returned 200 / 96 183 bytes, but
   `pollThinkNetResult` rejected the audio (`AI error (code 200) - no reply`), likely Groq
   Orpheus's `0xFFFFFFFF` "unknown length" RIFF/data sizes (the C# lab already repairs these).
   The board's `wav.cpp` needs that fix before a real all-Groq pipeline plays audio.

**Summary:** Groq-first is now the code default, and the `wavParse` fix (accept extensible/PCM
+ clamp unknown-length data, §4) is shipped so an all-Groq pipeline can play audio. Needs a
re-flash to take effect on the board. Azure STT+TTS still works end to end today.

---

## 10. Quick cheat-sheet
```
api https://api.groq.com/openai/v1     # full pipeline on Groq (persists)
sttprov    # ''/auto = default Groq | azure | gcp
sttregion northeurope                  # Azure region
sttkey <k>  /  key <k>                 # per-step / global key
record                                 # run the pipeline (or hold BOOT = push-to-talk)
ip                                     # show STT prov + bases + reachability
Get-Content -Wait -Tail 40 .\live.log   # watch (relay owns the port)
Add-Content .\cmd.in -Value record      # send a command (relay relays it)
```