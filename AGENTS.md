# AGENTS.md — rules for AI agents working in this repo

> **Entry point.** Full project rules, hardware & tooling → **[docs/FOUNDATION.md](docs/FOUNDATION.md)**.
> Current state → [`docs/STATUS.md`](docs/STATUS.md) · history → [`docs/CHANGELOG.md`](docs/CHANGELOG.md).
> **Mandatory first read:** **[`.clinerules.md`](.clinerules.md)** (memory-bank handoff workflow, push
> ritual, cost discipline) **+ the `memory-bank/` files** (`projectbrief.md`, `productContext.md`,
> `systemPatterns.md`, `techContext.md`, `activeContext.md`, `progress.md`).

## Non-negotiable tripwires (details in FOUNDATION / .clinerules.md)

1. **Read `memory-bank/` before exploring the codebase.** Do not re-scan the repo when `systemPatterns.md`
   already maps it. **Checkpoint + hand off** at ~80k–100k tokens or before ending a task: update
   `memory-bank/activeContext.md` + `memory-bank/progress.md` (lean pointers, not narratives), then start a
   fresh task via the `handoff` skill with a short prompt pointing at `memory-bank/`.
2. **Memory-touching change ⇒ ASan/UBSan gate MUST pass before shipping:** `tools\test_native_san.ps1`
   + baseline `pio test -e native`. Verdict is binary — clean under ASan+UBSan (currently 251/251 as of
   v1.14.1), or the change does not ship (FOUNDATION §1.6).
3. **Every build uniquely versioned:** bump `src/version.h` (PATCH = fix, MINOR = feature), add a
   `docs/CHANGELOG.md` entry with the *reason*, and report the exact version from
   `build_info/last_build.txt`. Never silently change sources; keep `docs/STATUS.md` honest.
4. **Pure modules stay pure + host-tested:** Arduino-free modules under `src/`, one Unity suite per module
   under `test/<module>/` (`pio test -e native`); every buffer-writing API gets a canary test.
5. **Serial port has ONE owner at a time.** Watch `.\live.log` / send `.\cmd.in`; never hardcode a COM number.
6. **Diagrams are Mermaid; secrets never land in the repo** (git-ignored `src/secrets.h` / `SECRETS.md` /
   `keys.json` / `AI_API_NOTES.md` / `*.log` / `build_info/`).
7. **Push after every session:** commit + push to `origin/<branch>` and fix failures until pushed (full
   ritual + retry steps → `.clinerules.md`). Report the commit hash + branch in the final response.