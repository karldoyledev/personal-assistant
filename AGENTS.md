# AGENTS.md — rules for AI agents working in this repo

> These are the **must-follow** rules for any AI/agent (or human) making changes here.
> The full project-wide rules + hardware/tooling live in **[docs/FOUNDATION.md](docs/FOUNDATION.md)**;
> current state + history live in `docs/STATUS.md` / `docs/CHANGELOG.md`. Read those too.
>
> **Mandatory first read:** [`./clinerules.md`](.clinerules.md) + the **`memory-bank/`** files
> (`projectbrief.md`, `productContext.md`, `systemPatterns.md`, `techContext.md`,
> `activeContext.md`, `progress.md`). This repo uses a **Memory-bank / context-handoff workflow** —
> read `memory-bank/` at the start of every task, DO NOT re-scan the repo when
> `systemPatterns.md` already documents the structure, and when context reaches ~80k–100k
> tokens (or before ending a task) update `activeContext.md` / `progress.md` and hand off to a
> fresh task. Ignoring this is what makes sessions balloon.

## 0. Keep sessions small (memory-bank workflow — read `.clinerules.md` first)
- **At the start of every task, read `memory-bank/` before exploring the codebase.**
- Do not re-read every doc/source if `systemPatterns.md` already maps the repo.
- **Checkpoint + hand off** when context hits ~80k–100k tokens (update `memory-bank/activeContext.md`
  and `memory-bank/progress.md`, then start a fresh task with a short handoff prompt pointing at `memory-bank/`).
- Treat the memory-bank files as the authoritative summary; read the specific files you'll touch,
  not the whole repo, on each new task.

## 1. Sanitizer gate is MANDATORY for memory-touching changes

**Any change that touches memory or buffers MUST pass the ASan/UBSan gate before shipping:**

```
tools\test_native_san.ps1        # pio test -e native_san  (clang, ASan+UBSan, fatal)
pio test -e native               # baseline host suite (g++)
```

A "memory-touching change" means **any** of: allocation/free/realloc (`malloc`, `free`, `heap_caps_*`,
PSRAM, `new`/`delete`); buffer sizing/offsets/capacity or **ownership transfers**; any write into a
caller-supplied buffer (`memcpy`/`strcpy`/`snprintf`/`memmove`, string building); **any parser/decoder**
that reads or writes buffers (`dechunk` chunked HTTP, `wav`, `api` JSON/multipart, `uri`, `multipart`,
`transcript`, `logbuf`, `audio_io` capture/playback, `net_http` reply buffers).

Verdict is binary: **clean 179/179 under ASan+UBSan, or the change does not ship** (FOUNDATION §1.6).

## 2. Every build is uniquely versioned; never silently change sources

- Semantic version lives in `src/version.h` (bump per FOUNDATION §4: PATCH = fix, MINOR = feature).
- **Never** change sources and keep the version. If you change firmware, bump `src/version.h`
  and add a `docs/CHANGELOG.md` entry with the *reason* (FOUNDATION §5).
- After any `pio run`, **report the exact version from `build_info/last_build.txt`**
  (that is the authoritative "what you built" answer). Don't claim a version you didn't build.
- Keep docs/STATUS.md honest (tests/build numbers, hardware-verified status).

## 3. Pure modules stay pure + host-tested

- Large/reusable logic goes in Arduino-free modules under `src/` with a Unity suite under
  `test/<module>/` (`pio test -e native`). `main.cpp` stays thin glue (FOUNDATION §1.1).
- Every buffer-writing API gets a **canary** test (pad + sentinel beyond the nominal size,
  assert untouched) — FOUNDATION §1.6. `test_api` and `test_dechunk` are the reference patterns.

## 4. Serial port has ONE owner at a time

- Only one process may own the board's COM port. Don't start a serial monitor/relay/capture
  while another is running. Watch: `Get-Content -Wait -Tail 40 .\live.log`;
  send: `Add-Content .\cmd.in -Value <cmd>`; never hardcode a COM number (it drifts COM4↔COM5).

## 5. Diagrams are Mermaid; secrets never land in the repo

- Docs/graphics use Mermaid fences. Keys only in git-ignored `src/secrets.h` / `SECRETS.md` —
  never in code, never in a changelog, never in a commit.

## 6. Push after every session (commit + push; fix failures until pushed)

- **A coding session is not complete until its changes are committed and pushed to `origin`**
  (the pre-commit secret guard in `tools/git_hooks` runs on commit; GitHub Push Protection is
  the remote backstop).
- After the task's own gates pass (host tests / `tools\test_native_san.ps1`, `pio run` + version
  bump + CHANGELOG when firmware changed, memory-bank updates), `git add` the session's files
  (never secrets — `.gitignore` covers `SECRETS.md`, `AI_API_NOTES.md`, `src/secrets.h`,
  `keys.json`, `*.log`, `build_info/`), commit with a descriptive message, push to
  `origin/<branch>`, and verify the commit is on the remote.
- **If the push errors, fix and retry until it succeeds:** unstage anything the secret guard
  blocks (it is git-ignored by design); `git pull --rebase origin <branch>` on a
  non-fast-forward rejection and resolve conflicts; check the remote/credentials on auth or
  network failures; never weaken the hook or `--force`-push without explicit user approval. A
  gate failure before commit means the code is not ready — fix, re-run the gate, bump
  `src/version.h` + CHANGELOG if user-visible, then commit + push.
- Keep commits scoped to the session; commit unrelated pre-existing changes separately or flag
  them in the final response rather than folding them in silently. Report the commit hash +
  branch in the final response.