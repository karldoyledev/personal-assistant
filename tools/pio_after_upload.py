"""PlatformIO extra script: auto-run the live smoke test after every firmware upload.

Wired from platformio.ini for the board env:

    extra_scripts = post:tools/pio_after_upload.py

What it does, on a *successful* `pio run -t upload` (also covers the VS Code
PlatformIO "Upload" button, which drives the same CLI target):

  1. Runs `tools\\flash_smoke.ps1 -Auto` synchronously from the project root.
     `-Auto` skips the rebuild + reflash (PlatformIO just did both) but still
     waits for the app console (with the USB re-seat retry for the board left
     stuck in download mode), then:
        tools\\smoke_test.ps1        <- checks the LIVE responses (boot, WiFi/NTP,
                                        applyModel, real LLM chat reply, HTTP GET 200...)
        tools\\smoke_investigate.ps1 <- structures any failure into a report.
     Output streams straight into the PlatformIO terminal.
  2. If the smoke test fails, the upload target itself is marked FAILED so an
     unverified push cannot be mistaken for a green one (the firmware DID flash;
     see the investigation output above the error for the cause).

Disable (e.g. quick throwaway flashes) with environment variable:

    PLATFORMIO_AUTO_SMOKE=0
"""

import os
import subprocess
from pathlib import Path

Import("env")  # noqa: F821 - injected builtin by the SCons/PlatformIO script runner


def after_upload(source, target, env):
    """Runs after the upload firmware action, only if the upload succeeded."""

    if os.environ.get("PLATFORMIO_AUTO_SMOKE", "1") == "0":
        print("auto-smoke: disabled (PLATFORMIO_AUTO_SMOKE=0) - skipping")
        return

    root = Path(env.subst("$PROJECT_DIR"))
    ps1 = root / "tools" / "flash_smoke.ps1"
    if not ps1.exists():
        print("auto-smoke: %s not found - skipping" % ps1)
        return

    print("")
    print("### auto-smoke: running live smoke test after upload (flash_smoke.ps1 -Auto) ###")
    print("    checks: boot OK / no PANIC | WiFi + NTP | applyModel tiers | live LLM reply |")
    print("            HTTP GET 200 | BEAT cadence    ... then auto-investigates any failure.")

    cmd = [
        "powershell",
        "-NoProfile",
        "-ExecutionPolicy", "Bypass",
        "-File", str(ps1),
        "-Auto",
    ]
    # Inherit stdio -> the smoke/investigate output streams into the pio terminal.
    proc = subprocess.run(cmd, cwd=str(root))

    if proc.returncode != 0:
        print("")
        print("!!! AUTO-SMOKE FAILED !!!")
        print("    The firmware flashed, but the live smoke test did NOT pass.")
        print("    See the smoke_test assertions + smoke_investigate report above for the cause.")
        print("    (an unverified push is being reported as FAILED on purpose)")
        raise RuntimeError("auto-smoke failed - firmware did not pass the live smoke test")


env.AddPostAction("upload", after_upload)