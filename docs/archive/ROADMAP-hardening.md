# ROADMAP-hardening — platform hardening: memory safety, testing gaps, wiring follow-ups

> **ARCHIVED 2026-12-12 — reference only, not a plan.** Anything still open below was dropped.
> Active plan → [`../ROADMAP.md`](../ROADMAP.md).

> **Purpose — the cross-cutting hardening track that came out of the 2026-11-29 review of the v1.5.2
> PSRAM / heap / Groq-chunking work.** Phase 2's four elements are product features
> ([`ROADMAP-phase2.md`](ROADMAP-phase2.md)); this roadmap is the *platform quality* work that applies to
> every element: the memory-safety and test-coverage gaps the review found, plus the "built but not
> wired" modules (`ai_client` failover, `name_extractor`). It is the action list for taking each finding
> to done.
>
> **Status (2026-11-29): ACTIVE.** Tracks A (memory) + B (testing) are the priority; **A1 + A2 shipped in
> v1.5.3 (build 16)**, then **A3 + B1 shipped in v1.5.4 (build 18)**, and **B2 (the ASan/UBSan gate) shipped
> as dev-tooling** (llvm-mingw clang; `pio test -e native_san` → **218/218 PASS**). **Track C: C1 (wire the
> failover) shipped in v1.9.0 · **C2 (spoken-name routing) shipped in v1.10.0** · **C3 (mid-pipeline failover
> policy) shipped in v1.11.0** — **Track C COMPLETE** (C1 failover wiring · C2 spoken-name routing · C3
> mid-pipeline failover policy all shipped + host-tested). Each item has an ID, a
> priority, an effort estimate and a measurable acceptance criterion — see the sections below. Current
> state → [`STATUS.md`](../STATUS.md) · history → [`CHANGELOG.md`](../CHANGELOG.md) · rules →
> [`FOUNDATION.md`](../FOUNDATION.md) · pipeline spec → [`STT-TTS-PIPELINE.md`](../STT-TTS-PIPELINE.md).
>
> **Related docs:** [`ROADMAP-phase2.md`](ROADMAP-phase2.md) (element index) ·
> [`STT-DEBUG-NOTES-2026-11-29.md`](../STT-DEBUG-NOTES-2026-11-29.md) (the two bugs) ·
> [`NETWORK-WORKER-DEBUG-NOTES-2026-11-29.md`](../NETWORK-WORKER-DEBUG-NOTES-2026-11-29.md) (worker/job saga).

---

## Why this roadmap exists (origin)

The 2026-11-29 review (`pio test -e native` re-run + full read of the PSRAM/heap/chunked-Groq fixes)
confirmed the platform is solid **and** found the following remaining items:

- **Memory (the priority):** two latent memory-safety defects in the exact class §1.6 exists to catch —
  both now fixed + regression-tested in **v1.5.3** (A1, A2 below) — plus hardening opportunities that
  remain (broader heap-integrity gates, leak tripwires, allocator consolidation).
- **Testing gaps (the priority):** the single most failure-prone function in the firmware —
  `readReply`'s chunked de-chunker — has **zero host tests**; and the sanitizer promise in FOUNDATION
  §1.6 cannot run on the installed host toolchain.
- **Wiring gaps:** `ai_client` (endpoint planning + failover + response classification) and
  `name_extractor` (spoken-name tier routing) are **built and host-tested but never called by the
  firmware** — the pipeline still picks one static STT provider, so free-tier 429/503 has no failover
  net, and speaking "atlas, …" does nothing.
- **Docs/housekeeping:** small drift in STATUS (test/suite counts, S5/S6 hardware-verify status).

## How to use this roadmap

- **Priority:** P0 = do first (correctness/risk) · P1 = high-value hardening · P2 = quality-of-life.
- **Effort:** S = <0.5 day · M = 0.5–1 day · L = 1–2 days.
- **Done:** an item is **done** when its acceptance criterion is checked off AND the change ships with a
  CHANGELOG entry (FOUNDATION §5) and a version bump where required (§4).
- Track it in [`STATUS.md`](../STATUS.md) "Next actions"; per FOUNDATION, an element is "done" when its
  acceptance criteria pass.

```mermaid
flowchart LR
    R["2026-11-29 review"] --> S["v1.5.3 (A1 + A2 shipped)"]
    R --> A["Track A - Memory & heap"]
    R --> B["Track B - Test coverage"]
    R --> C["Track C - Functional wiring"]
    R --> D["Track D - Docs"]
    A --> B
    B --> A
    C -->|"failover + spoken-name"| P["Phase-2 elements"]
```

---

## Track A — Memory & heap hardening

> Every item in this track is about the class of bug that froze the whole board in v1.5.2: **writes past a
> caller-supplied buffer size**, and **heap metadata** being one wrong byte away from a dead system
> (FOUNDATION §1.6 / STT-TTS-PIPELINE §7).

| ID | Item | Priority | Effort | Status | Acceptance |
|---|---|---|---|---|---|
| **A1** | **`apiJsonEscape` 1-byte NUL overrun — fixed.** When escaped output exactly filled the caller's buffer, the terminating NUL landed at `buf[cap]` (1 byte past). Confirmed by canary probe. | P0 | S | ✅ **DONE v1.5.3 build 16** | `test_api::test_escape_small_cap_canary` passes (canary past `cap` untouched); `pio test -e native` 161/161 |
| **A2** | **`audioCapturePump` write-after-failed-grow — fixed.** The pump `memcpy`'d `got` bytes even when the grow alloc failed → potential overrun past the last good `sCapCap`. | P0 | S | ✅ **DONE v1.5.3 build 16** | `ensureCaptureCapacity` returns bool; pump skips the write on failure; device build SUCCESS |
| **A3** | **Extend on-device heap-integrity checks to every large PSRAM sequence** — beyond the STT body free. Added `[AUDIO] heap integrity after <TTS wav swap \| playback stop \| capture start>: OK/CORRUPT` gates (`heap_caps_check_integrity_all(true)`) in `audio_io.cpp` at each buffer hand-off. | P0 | M | ✅ **DONE v1.5.4 build 18** | `[AUDIO] heap integrity after …: OK` logs at all three points on a live run; a `CORRUPT` line logs loudly per the published diagnostic; device build SUCCESS |
| **A4** | **Mark the cross-core job handoff statics `volatile` (or move to a small struct with a release fence).** `g_jobDone/g_jobCode/g_jobReply/g_jobReplyLen` + `g_jobUserText/g_jobReplyText` are written by the worker task (core 1) and read by the loop — correct today via semaphore ordering, but none are `volatile`/atomic. | P2 | S | ⬜ TODO | All cross-core handoff globals annotated; a comment documents the ordering contract (semaphore give → worker writes → loop observes `g_jobDone`) |
| **A5** | **Heap-leak tripwire (live gate).** Repeated `record` → AI reply → playback cycles must return free heap + free PSRAM to baseline. | P1 | M | ✅ **DONE 2026-12-12** (`tools/live_gate.py`, PASS on v1.42.0) | Live checklist / smoke assertion: after 3 consecutive full cycles `info` free-heap and free-PSRAM are within ~2 KB of the pre-cycle baseline |
| **A6** | **`readReply`: allocate by body size, not cap, for Content-Length replies.** A 512 B LLM JSON currently allocates the full 32 KB cap up front; the TTS hop always allocates the full 512 KB cap even when the body is ~100 KB. | P2 | S | ⬜ TODO | Content-Length path allocates `min(cl, cap)`; logged `tls: end - N B read` unchanged; host/device builds pass |
| **A7** | **Consolidate the PSRAM-with-internal-fallback allocator** (currently duplicated in `ai_transport.cpp` `devAlloc`, `net_http.cpp` ×3, `audio_io.cpp` ×2, `main.cpp` `netJobStart` + `armNetWorker`). One `memAlloc(n)` helper: `heap_caps_malloc(MALLOC_CAP_SPIRAM)` → `malloc`, 0-size guard, shared "alloc failed (n B)" log. | P2 | M | ⬜ TODO | Single allocator used by all six call sites (worker stack keeps its own INTERNAL-first variant); no behaviour change; `pio run` SUCCESS |
| **A8** | **Low-water memory telemetry.** `info`/boot banner report `ESP.getMinFreeHeap()` + minimum free PSRAM since boot so a slow leak is visible in one command instead of cross-referencing many logs. | P1 | S | ✅ **DONE v1.42.0** (hw-verified 2026-12-12) | `info` prints min-free-heap + min-free-PSRAM; documented in FOUNDATION tooling table |

---

## Track B — Test coverage gaps

> The two live bugs in v1.5.2 were both *buffer-boundary* bugs. The review's hardest lesson: **the chunked
> de-chunker — the exact function that fixed the Grok/TTS truncation bug — has zero host tests**, and the
> sanitizer gate FOUNDATION §1.6 promises cannot currently build on the installed toolchain.

| ID | Item | Priority | Effort | Status | Acceptance |
|---|---|---|---|---|---|
| **B1** | **Host-test the chunked-transfer de-chunker (biggest testing gap) — done.** Extracted into a pure, Arduino-free `src/dechunk.{h,cpp}` (`Dechunker` streaming feed + `dechunkBody()` memory-buffer convenience; `DE_OK/NEED_MORE/OUT_FULL/MALFORMED/TRUNCATED`). `readReply` now drives the same decoder for the chunked path (bulk-read → staging → feed); framing rules lifted 1:1 from the v1.5.2 fix + two safe strictness rules (>8 hex digits = MALFORMED, missing data-CRLF = MALFORMED). | P0 | L | ✅ **DONE v1.5.4 build 18** | New `test/test_dechunk` suite: 18 tests passing (single/multi/odd chunks, `;ext`, bare-LF framing, trailer-after-0 ignored, embedded CR/LF in data, empty body, exact-fit-at-cap, **cap truncation mid-chunk with canary untouched**, bad hex, missing data-CRLF, oversized size no-wrap, truncated bodies, null args, Groq-WAV-like 600 B payload byte-exact, streaming-feed == `dechunkBody` parity). `pio test -e native` = 179/179 PASS |
| **B2** | **Make the sanitizer gate real (ASan/UBSan) — done.** The installed WinLibs UCRT g++ cannot link `-fsanitize` (`cannot find -lasan/-lubsan`), so an **llvm-mingw** clang toolchain was installed (`C:\Users\karle\.san-toolchain\llvm-mingw-20261117-ucrt-x86_64`) and a `[env:native_san]` was added (`-fsanitize=address,undefined -fno-sanitize-recover=undefined -g -O1 -Wl,--disable-dynamicbase`, `-fno-sanitize=enum` because the firmware deliberately defensive-tests invalid enum values). `tools/san_env.py` swaps that env's compiler to clang; `tools/test_native_san.ps1` puts the runtime DLLs on PATH and runs the gate. | P0 | L | ✅ **DONE v1.5.4 (tooling)** | `tools\test_native_san.ps1` → **179/179 PASS under ASan+UBSan**; negative probe proved both fire (heap-buffer-overflow report on a 1-byte `malloc` overrun; `signed integer overflow` report terminating the run); plain `pio test -e native` unchanged (179/179) |
| **B3** | **Canary audit of every pure buffer-writing API (§1.6).** `apiBuildStt` and `apiJsonEscape` have canary tests now; audit the rest — `apiBuildChat`, `apiBuildTts`, `apiBuildGcpStt`, `apiAzureSttUrl`/`apiGcpSttUrl`, `apiEndpointUrl`, `uriParse`, `multipartWrite*`, `wavBuildHeader`, `logbuf`/`transcript`/`chat`/`cli` writers, `name_extractor`/`model_registry` copies. | P1 | M | ✅ **DONE v1.42.1** (26 tests, 7 latent defects fixed) | Every buffer-writing pure API has a canary/boundary test (FOUNDATION §1.6 checklist filled in; a `test/README` documents the checklist) |
| **B4** | **Pipeline boundary mocks — done.** `test_ai_pipe` now covers: STT transcript overflowing `AI_TEXT_LEN` (-921, strict on purpose — never cut the user's own question), LLM body truncated at the transport cap (-933, the soft parse must NOT mask it), LLM reply exactly `AI_REPLY_LEN-1` (complete, no false "clipped" log), TTS exactly at the min-playable boundary (-943 at `44+16`, 200 at `44+17`), a TTS WAV filling `AI_TTS_WAV_CAP` exactly (2 MB — full-cap buffer math under ASan), and the `rtc` hop-sentinel bytes asserted as `STT`/`LLM`/`TTS`. Plus `test_json_string_exact_fit_is_not_truncated` (a value that exactly fills the buffer isn't clipped). | P1 | M | ✅ **DONE v1.8.1** | Each case is a named `RUN_TEST`; `pio test -e native` + `tools\test_native_san.ps1` → **203/203 PASS**; every boundary returns its documented code (`-921`/`-933`/`-943` or the clipped 200) without crash or leak |
| **B5** | **Live regression gate for the two bug classes.** Extend `tools/smoke_test.ps1` (or a new `tools/live_gate.ps1`) with a full `record` → THINK → SPEAK cycle and assert: no freeze (BEATs continuous), `heap integrity before body free: OK`, WAV parses (no `WAV parse failed / hdr:`), and **A5's leak baseline** holds after the cycle. | P2 | M | ✅ **DONE 2026-12-12** (`tools/live_gate.py`, PASS on v1.42.0) | A scripted live run passes the new assertions on hardware (documented, repeatable) |

---

## Track C — Functional wiring (built but not running)

> Reviewed modules that are **compiled and host-tested but never called by `main.cpp`**. These are
> already-implemented features of the Models element that the firmware has not yet exercised — closing
> this is the fastest user-visible win available and directly serves ROADMAP-voice's "free provider + use
> it a lot" decision.

| ID | Item | Priority | Effort | Status | Acceptance |
|---|---|---|---|---|---|
| **C1** | **Wire `ai_client` into the pipeline — done.** The STT hop now runs the real failover chain `groq → azure → gcp` (`aiNextSttEligible` + `AiSttCooldowns`, all three adapters already built-in), the LLM/TTS hops resolve endpoints via `aiEndpointFor` per tier and classify responses (`aiClassify`), retryable results cool the provider down, and paid fallbacks are gated by `allowPaid=false` at the MODEL level (`aiProviderPaid` + `aiModelFree`: the oracle `:free` rotation stays eligible, the `deepseek` paid backup is blocked pre-call). Preflight no longer mistakes a per-provider TCP refusal for dead WAN (independent WAN probe). The motivating Groq `HTTP -1` (2026-11-29, Models §5.9 #1): an STT `-1` now completes via azure; only after EVERY eligible provider fails does a clear `AI unreachable (code -1, transport)` surface. | P1 | L | ✅ **DONE v1.9.0** | host-proven: simulated STT **429** AND simulated **transport refusal (`AI_RES_TRANSPORT`)** each fail over to azure and the session completes (`test_ai_pipe` +7); `aiClassify`/`aiNextEligible` called from `ai_pipe.cpp` (device code, not just tests); an `HTTP -1` is never a fabricated-`AI error` (raw code + class logged; `chat` and the THINK-result message show `transport`); oracle `:free` eligible under `allowPaid=false`, paid `deepseek` gated (`-934`, no network call); STT-TTS-PIPELINE §6/§7 updated; `pio test -e native` + sanitizer gate **215/215** |
| **C2** | **Wire `name_extractor` from the STT text — done.** `aiPipeRun` now calls `extractName(userText)` after the STT hop: a leading registry name routes THIS question to that tier (LLM+TTS model/voice/provider-base follow the tier — the same effective config `model <name>` applies, one-shot; the persisted default/per-step config is untouched), anonymous → the armed default (LOW `echo`), and a transcript that is only a tier name stays on the default. The tier that actually answered is reported via `tierUsed` out → transcript `A: (atlas) …`. | P1 | M | ✅ **DONE v1.10.0** | Speak "atlas, what is …" → transcript shows `A: (atlas) …`; "what is …" → default tier; `name_extractor` referenced from device code (`src/ai_pipe.cpp`; `test_ai_pipe` +3: atlas model beats the armed echo default, anonymous default, oracle → OpenRouter `:free` under `allowPaid=false`); `pio test -e native` + sanitizer gate **218/218** |
| **C3** | **Decide + implement mid-pipeline failover policy within the THINK budget — done.** Decided (v1.11.0): **retry = failover to the next candidate, never a blind same-provider retry** (`429/5xx/transport` incl. Groq `HTTP -1` = cooldown 10 s + next eligible; `401/403` + `400/413` = abort on first failure, no cooldown; `OK` = proceed + **clear** the provider's window). Cooldowns are now **session-scoped** (`g_sttCds/g_llmCds/g_ttsCds` owned by main, passed via `AiPipeCfg`; NULL = run-local) and **reset on success** (`aiClearCooldown` + the new `aiClearSttCooldown`). The **`THINK_TIMEOUT_MS` 40 s budget is enforced INSIDE the pipeline** (`cfg.budgetMs`): elapsed ≥ budget before any hop attempt / failover step aborts with `-929` (`AI_BUDGET_EXCEEDED`) — a chain can never burn past the machine deadline. Web verified by `test_ai_pipe` (+4: mid-pipeline guard at the LLM gate, failover stopped by the guard, STT session cooldown set→respected→cleared, LLM cooldown set on transport→cleared on success) + `test_ai_client`; Full policy table in STT-TTS-PIPELINE §6.1/§7. | P2 | M | ✅ **DONE v1.11.0** | A concise policy block in STT-TTS-PIPELINE §6/§7 maps every `aiClassify` bucket to an action ✅; a live hop failure behaves per the policy (host-proven by `test_ai_pipe` 30/30; the §5.7 hw-verify + simulated-429/transport tests keep guarding it); `pio test -e native` + sanitizer gate **222/222** ✅ |

---

## Track D — Docs & housekeeping

| ID | Item | Priority | Effort | Status | Acceptance |
|---|---|---|---|---|---|
| **D1** | **Fix STATUS drift:** snapshot says "160/160 (17 host suites)" (actual **161/161, 16 suites**) and "v1.5.2 build 15" (now **v1.5.3 build 16**); Phase-1 row still says "S5/S6 hw-verify pending" though v1.5.2 build 15 verified both live. | P2 | S | ✅ **DONE (this change)** | STATUS matches reality (see STATUS.md snapshot + Phase-1 row) |
| **D2** | **Point STATUS.next-actions + ROADMAP-phase2 index at this roadmap** so the hardening track is visible from the single source of truth. | P2 | S | ✅ **DONE (this change)** | STATUS "Next actions" lists this roadmap; phase2 index links it |
| **D3** | **Ongoing** — every change ships a CHANGELOG entry with the reason (§5) and a version bump where required (§4); the two new latent-memory bugs found in this review already have their entry (v1.5.3). | — | S per change | 🔄 ongoing | CHANGELOG is the single chronological record |

---

## Suggested ordering

1. ✅ **B1** (biggest test gap) + **A3** (broaden the heap gate) — **done, v1.5.4**.
2. ✅ **B2** (ASan/UBSan gate) — **done** — `tools\test_native_san.ps1`, **215/215 clean** (B4 in v1.8.1 too).
3. ✅ **C1** (wire the built `ai_client` failover) — **done, v1.9.0** · ✅ **C2** (wire `name_extractor` spoken-name routing) — **done, v1.10.0** · ✅ **C3** (mid-pipeline failover policy) — **done, v1.11.0**. **Track C complete** — the user-visible resilience + name-routing wins are all wired and host-tested.
4. ✅ **A5 + B5** (leak tripwire + live gate) — **done 2026-12-12**, `tools/live_gate.py`.
5. ✅ **A8** (low-water telemetry) — **done, v1.42.0**. ✅ **B3** (canary audit) — **done, v1.42.1**. Remaining: **A4, A6, A7** — as effort allows.

## Out of scope (for now)

- New providers beyond `groq/azure/gcp/openrouter` (that is Phase-2 Voice work — [`ROADMAP-voice.md`](ROADMAP-voice.md)).
- Moving the worker task off the persistent-task design (re-invented per job) — explicitly rejected in v1.5.1.
- Streaming TTS playback instead of the buffered WAV path — deferred (recorded in [`ROADMAP-voice.md`](ROADMAP-voice.md)).
- L10 (SD/BLE) and the Pi local tier — separate roadmaps.


