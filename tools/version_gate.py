"""PlatformIO PRE-build script: the firmware version gate (FOUNDATION dev rule 4).

Does three things on every build of the board env (runs before compilation):

  1. NUMBER the build - reads a monotonic counter from ``build_number.txt``
     (incremented each build; git-ignored), so every compiled .bin has a UNIQUE
     build number even at the same semantic version.
  2. STITCH + EMBED the identity - reads the semantic MAJOR.MINOR.PATCH from
     ``src/version.h`` and writes the combined version into ``src/version_build.h``
     (git-ignored, generated) which ``src/main.cpp`` includes. The firmware can
     therefore always print/show its own exact version.
  3. CHECK the version - records a fingerprint of the sources under ``src/`` +
     ``platformio.ini`` for this semantic version in ``build_info/version_state.json``.
     If the semantic version is unchanged since the last build but the sources
     changed, it prints a loud ``[VERSION-GATE] BUMP REQUIRED`` warning.

The just-built identity is also written to ``build_info/last_build.txt`` (and
appended to ``build_info/build_history.txt``). AFTER a build, an AI/agent must
read ``build_info/last_build.txt`` and report that exact version so "what was
flashed" is never ambiguous.

Wired in platformio.ini (board env only):  extra_scripts = pre:tools/version_gate.py
"""

import hashlib
import json
import re
from datetime import datetime
from pathlib import Path

Import("env")  # noqa: F821 - injected builtin by the SCons/PlatformIO script runner

BOARD_ENV = "freenove_esp32_s3_wroom"


def log(msg):
    print("[VERSION-GATE] " + msg)


def main():
    env_name = env.subst("$PIOENV")
    if env_name and env_name != BOARD_ENV:
        # Only number the board firmware; the native host-test env must not consume
        # a build number (and has no src/main.cpp anyway).
        log("skipping env '%s' (build numbering only applies to '%s')"
            % (env_name, BOARD_ENV))
        return

    root = Path(env.subst("$PROJECT_DIR"))
    src = root / "src"
    ver_h = src / "version.h"
    gen_h = src / "version_build.h"
    info_dir = root / "build_info"

    # --- 1. read semantic version from src/version.h (single source of truth) --
    semver = {"MAJOR": None, "MINOR": None, "PATCH": None}
    name = "ESP32-Display"
    author = "?"
    try:
        for line in ver_h.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            m = re.match(r'#define\s+FW_NAME\s+"([^"]+)"', line)
            if m:
                name = m.group(1)
            m = re.match(r'#define\s+FW_AUTHOR\s+"([^"]+)"', line)
            if m:
                author = m.group(1)
            for key in semver:
                m = re.match(r"#define\s+FW_VERSION_%s\s+(\d+)" % key, line)
                if m:
                    semver[key] = int(m.group(1))
    except OSError as e:
        log("WARN: cannot read %s (%s) - using fallback version" % (ver_h, e))
    ver = ".".join(str(semver[k] if semver[k] is not None else 0)
                   for k in ("MAJOR", "MINOR", "PATCH"))

    now = datetime.now()
    stamp = now.strftime("%Y-%m-%d %H:%M:%S")

    # --- 2. build number (idempotent per version + source fingerprint) --------
    # PlatformIO can invoke this pre script TWICE per `pio run` (the parent
    # process and the SCons child). To avoid double-counting, a build number is
    # REUSED when the (semantic version, source fingerprint) is unchanged - i.e.
    # it is literally the same build - and bumped only for a genuinely different
    # build. The timestamp below still advances every invocation, so a rebuild is
    # always distinguishable even if it reuses the number.
    info_dir.mkdir(parents=True, exist_ok=True)
    state_file = info_dir / "version_state.json"
    state = {}
    if state_file.exists():
        try:
            state = json.loads(state_file.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            state = {}

    def fingerprint():
        h = hashlib.sha1()
        files = sorted(list(src.glob("*.h")) + list(src.glob("*.cpp")))
        files.append(root / "platformio.ini")
        for p in files:
            if p.name == "version_build.h":
                continue  # generated - ignore
            try:
                st = p.stat()
            except OSError:
                continue
            h.update((str(p.relative_to(root)) + "|%d|%d"
                      % (st.st_mtime_ns, st.st_size)).encode("utf-8"))
        return h.hexdigest()

    fp = fingerprint()

    # --- 3. version check: same semver but sources changed => BUMP REQUIRED --
    prev = state.get(ver)
    if prev and prev.get("fp") and prev["fp"] != fp:
        log("WARN: sources changed since build %s (fp %s -> %s) but %s was NOT bumped."
            % (prev.get("build"), prev["fp"][:10], fp[:10], ver))
        log("      >>> BUMP REQUIRED: update src/version.h (MAJOR/MINOR/PATCH) <<<")
    elif prev is None:
        log("first build of version %s" % ver)

    # Choose the number: reuse if this exact build already ran (the double
    # invocation case), otherwise take the next monotonic number across history.
    if prev and prev.get("fp") == fp and prev.get("build"):
        build = int(prev["build"])
    else:
        all_builds = [int(v.get("build", 0)) for v in state.values()] or [0]
        build = max(all_builds) + 1
    state[ver] = {"build": build, "time": stamp, "fp": fp}

    bn_file = root / "build_number.txt"
    bn_file.write_text(str(build), encoding="utf-8")
    state_file.write_text(json.dumps(state, indent=2), encoding="utf-8")

    full = "v%s (build %d, %s)" % (ver, build, stamp)

    # --- 5. write the generated header the firmware compiles in ---------------
    gen_h.write_text(
        "#pragma once\n"
        "// AUTO-GENERATED by tools/version_gate.py - DO NOT EDIT.\n"
        "#define FW_VERSION_BUILD   %d\n"
        '#define FW_VERSION_TIME    "%s"\n'
        '#define FW_VERSION_FULL    "%s"\n' % (build, stamp, full),
        encoding="utf-8")
    log("wrote %s: %s" % (gen_h.relative_to(root), full))

    # --- 6. record the just-built identity for the AI / human to report -------
    last_build = (
        "version_full: %s\n"
        "semver: %s\n"
        "build: %d\n"
        "time: %s\n"
        "author: %s\n"
        "source_fp: %s\n"
        % (full, ver, build, stamp, author, fp))
    (info_dir / "last_build.txt").write_text(last_build, encoding="utf-8")

    with open(info_dir / "build_history.txt", "a", encoding="utf-8") as fh:
        fh.write("%s | %s | %s | fp %s\n" % (stamp, full, author, fp[:12]))

    print("")
    print("============================================================")
    print("[VERSION-GATE] Building firmware: %s" % full)
    print("[VERSION-GATE]   product  : %s" % name)
    print("[VERSION-GATE]   author   : %s" % author)
    print("[VERSION-GATE]   source_fp: %s" % fp[:16])
    print("[VERSION-GATE]   record   : build_info/last_build.txt  <- report THIS after building")
    print("============================================================")
    print("")


main()