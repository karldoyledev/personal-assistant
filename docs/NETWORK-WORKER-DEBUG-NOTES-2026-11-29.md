# Network-worker "did not start" — Debug notes 2026-11-29

Status: **resolved + firmware changed (v1.5.1).** File for the record; check §9 for
how to detect a recurrence.
> Durable STT/TTS architecture + wire-format reference: **`docs/STT-TTS-PIPELINE.md`**.

> **Why a separate file?** This is a **different root cause** from
> [`STT-DEBUG-NOTES-2026-11-29.md`](STT-DEBUG-NOTES-2026-11-29.md) (that one = HTTP
> body-reader / auth / WAV-parse protocol bugs in the STT hop). This one = a
> FreeRTOS **task-stack allocation failure** under RAM fragmentation. Both live in
> the network/pipeline path, but they are unrelated faults — keep them separate.
> It *is* the latest chapter in the recurring **"the big network-task stack is
> fragile"** saga (see §6).

---

## 1. Summary of the issue

- After a successful network job (e.g. a `chat` TLS POST), the next job (e.g. a
  `ping` / `http` GET) **did not start** — the board silently ignored the command.
- Serial printed:
  ```
  [NET] netJobStart: xTaskCreatePinnedToCore failed - job not started
  ```
- No crash / no reboot; the board kept running (BEAT + serial still alive) — just
  that one job never ran.

### Root cause
Every network job created a **brand-new FreeRTOS task with a 48 KB internal-RAM
stack** (the size the S6 AI pipeline needs for its deep TLS dive). Boot free heap
is only ~103 KB, so allocating *another* 48 KB **after** TLS heap churn fragmented
internal RAM failed — no contiguous 48 KB block was available. It was **pure
fragmentation, not a leak** (see typing, §3).

**Fix:** one **persistent network-worker task** — its 48 KB stack is reserved once
in `setup()` and the task lives forever, waiting on a binary semaphore for a job
(v1.5.1). No big stack is ever (re)allocated at job time.

---

## 2. Symptom / how it was caught

- Live smoke test on **v1.5.0 build 4**: `chat` OK (HTTP 200, +797 ms) →
  `ping` → `xTaskCreatePinnedToCore failed - job not started`.
- Deterministic repro: run any TLS job, then immediately run `ping`.

---

## 3. Evidence (typing: fragmentation, NOT a leak)

- `info` free heap stayed **~102.8 KB** before and after a `chat` job
  (102 852 B measured both times) → no growing leak.
- Boot free heap = **103 160 B** ≈ just over 2 × the 48 KB stack → only ~7 KB
  headroom above one stack copy; TLS churn splits the rest into sub-48 KB blocks.
- The failure is *positional*: the same `ping` works at boot (fresh heap) but
  fails right after a TLS job (fragmented heap) — classic fragmentation signature.

---

## 4. Timeline

1. v1.5.0 build 4 flashed; smoke test caught `chat` OK → `ping` "did not start".
2. Re-checked on the live board (COM5): idle heap 102 852 B; confirmed the exact
   failing log line. Live re-run of `chat` was unreliable over the flaky CDC link
   (loop blocks during the synchronous `chat`), but the smoke capture + heap typed
   it conclusively.
3. `net_http.cpp` reviewed — HTTPClient/TLS are properly `end()`ed (no leak).
4. Root cause assigned to the per-job 48 KB internal-stack allocation.
5. Fixed with a persistent worker task → **v1.5.1 build 6 SUCCESS**
   (RAM 58.6 %, Flash 41.7 %); host suite 190 assert-lines green.

---

## 5. Fix — code changes shipped (`src/main.cpp`)

- **Replaced create-per-job task with one persistent worker:**
  - Globals: `static StaticTask_t g_netTcb;`, `uint8_t* g_netStack` (reserved once),
    `SemaphoreHandle_t g_jobReady`, a shared one-at-a-time `NetJobIn g_netJob`,
    and `bool g_netWorkerUp`.
  - `setup()`: `g_netStack = malloc(NET_JOB_STACK)` + `xSemaphoreCreateBinary()` +
    `xTaskCreateStaticPinnedToCore(netWorker, "netjob", NET_JOB_STACK, 1, g_netStack,
    &g_netTcb, 1)`. Boot logs `worker: armed (48 KB stack reserved once)`; a failed
    arm logs `worker: NOT armed` (jobs then refuse cleanly, not silently).
  - `netWorker()`: now `for(;;) { take(g_jobReady); run shared g_netJob; signal done; }`
    — no `vTaskDelete`, no per-job malloc/free of the stack.
  - `netJobStart()`: fills the shared `g_netJob` slot then `xSemaphoreGive(g_jobReady)`.
  - (Build gotcha: `xTaskCreateStaticPinnedToCore` returns a **`TaskHandle_t`
    pointer**, so the success check is `!= nullptr`, not `== pdPASS`.)
- The 48 KB stack is now permanent internal-RAM (≈ −48 KB headroom, acceptable;
  audio stays in the 8 MB PSRAM).

---

## 6. Why it kept "happening" — the network-task-stack saga

This is **not the first** big-task-stack problem. Recorded history:

| Date (2026-11-29) | Symptom | Fix | Where |
|---|---|---|---|
| THINK reboot | worker stack overflow (16 KB) → FreeRTOS panic/reboot | raised worker stack **16 → 48 KB** | CHANGELOG "USB resetting during THINK" |
| crash sentinel | panic inside first AI hop | RTC crash sentinel + per-hop markers + 48 KB stack locked in | CHANGELOG follow-up #4/#5 |
| now (this file) | 48 KB *allocation* fails after TLS fragmentation | persistent worker; stack reserved once | this file |

Lesson: a **large per-job internal-RAM stack** is inherently fragile on this board
(~103 KB free). One-shot tasks that need a big stack either overflow (too small) or
fail to spawn (too big / fragmented). The persistent-worker design removes the
spawn step entirely, so the stack problem can't recur the same way.

---

## 7. Relationship to `STT-DEBUG-NOTES-2026-11-29.md`

- **Same area** (network / AI pipeline on the board), **different fault**:
  - STT file → HTTP body reader stalls, missing `Bearer`, Groq-TTS WAV parse.
  - This file → task-stack allocation failure (memory/FreeRTOS).
- If symptoms look related, read **both**; each documents its own root cause + fix.

---

## 8. Environment / tooling notes

- Board = Freenove ESP32-S3 (native-USB CDC, VID 303A); COM **renumbers** — auto-detect.
- One serial-owner rule: relay + `live.log` / `cmd.in`, or `serial_capture.py --send …`.
- Memory facts: boot free heap ≈ **103 KB** internal; **8 MB** PSRAM. Audio/WAV and
  the 512 KB reply buffers use PSRAM; the 48 KB worker stack is internal.
- Versioning: every build is tagged (`build_info/last_build.txt`); this fix is
  **v1.5.1**. `src/version.h` is the semantic single source of truth.

---

## 9. Open items / detecting a recurrence

- [x] Flash **v1.5.1** and re-run `chat` → `ping` (should both succeed now).
- If `worker: NOT armed` ever appears at boot → the stack/semaphore couldn't be
  reserved; treat as a hard network failure and investigate heap at boot.
- Future-proofing thought: consider moving the worker stack to **PSRAM** if a real
  ~48 KB margin is ever needed in internal RAM (deferred — PSRAM task stacks need
  `CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY` and weren't risk-free to adopt now).