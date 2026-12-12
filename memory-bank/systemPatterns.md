# System Patterns — architecture & conventions

> **Purpose:** architecture, design patterns, and component relationships. Rarely changes.
> Canonical detail: [`docs/FOUNDATION.md`](../docs/FOUNDATION.md) ("Development rules", "Documentation standard").

## Architecture (top-down)
- **Layered C++:** device hardware init + wiring only in `src/main.cpp` (thin glue); all reusable logic in **pure, Arduino-free modules** under `src/` (`.h` + `.cpp`).
- **Async network worker:** one persistent FreeRTOS task (reserved 48 KB stack) executes network jobs via a binary semaphore — never create-per-job (avoids internal-RAM fragmentation).
- **Pipeline (STT→LLM→TTS):** `ai_pipe` drives 3 HTTPS hops; each hop bounded/fail-fast; mocks injected (`AiPlat`/`AiHttp`) for host tests.

## Folder layout
| Path | Role |
|---|---|
| `src/` | firmware sources: pure modules + thin `main.cpp` glue |
| `test/<module>/` | Unity host suites, one per module (`pio test -e native`) |
| `include/` · `lib/` | headers / vendored libs (LVGL, TFT_eSPI, Freenove) |
| `docs/` | FOUNDATION (rules) · STATUS (state) · CHANGELOG (history) · ROADMAP.md (open work) · archive/ (older plans) |
| `tools/` | dev tooling (.ps1 / .py): build, smoke test, relay, sanitizer gate |
| `memory-bank/` | Cline context files (this folder) |

## Key conventions / rules (from FOUNDATION + AGENTS.md)
1. **Memory-touching change ⇒ mandatory ASan/UBSan gate:** `tools\test_native_san.ps1` (clang) + baseline `pio test -e native`. Verdict binary: clean under ASan+UBSan (currently 251/251 as of v1.14.1) or it doesn't ship.
   - Enumerated triggers: alloc/free/realloc, buffer sizing/ownership, any caller-buffer write, any parser/decoder over buffers.
2. **Every build uniquely versioned:** bump `src/version.h` (PATCH=fix, MINOR=feature); log a reason in `docs/CHANGELOG.md`; report exact version from `build_info/last_build.txt`.
3. **Pure modules stay pure + host-tested:** every buffer-writing API gets a **canary** test (pad + sentinel beyond nominal size).
4. **Serial port has ONE owner at a time.** One process only; never hardcode a COM number (drifts COM4↔COM5).
5. **Diagrams are Mermaid**; secrets live only in git-ignored `src/secrets.h` / `SECRETS.md` — never in code or logs.