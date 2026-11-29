from os.path import join
import os

Import("env")


def _apply_san_toolchain():
    """Only meaningful for [env:native_san]; leaves every other env untouched."""
    if str(env.subst("$PIOENV")) != "native_san":
        return

    # llvm-mingw UCRT x86_64 install (see docs/ROADMAP-hardening.md item B2 for
    # how to install/update it). Adjust this constant for your machine.
    LLVM_MINGW_BIN = "C:/Users/karle/.san-toolchain/llvm-mingw-20261117-ucrt-x86_64/bin"
    CC = join(LLVM_MINGW_BIN, "x86_64-w64-mingw32-clang.exe")
    CXX = join(LLVM_MINGW_BIN, "x86_64-w64-mingw32-clang++.exe")

    if not os.path.isfile(CXX):
        raise SystemExit(
            "[native_san] ASan/UBSan toolchain not found at %s\n"
            "  Install llvm-mingw (ucrt-x86_64) and fix LLVM_MINGW_BIN in tools/san_env.py."
            % CXX)

    env["CC"] = CC
    env["CXX"] = CXX
    env["LINK"] = CXX
    # Sanitizer + MinGW runtime DLLs (libc++.dll, libclang_rt.asan_dynamic-x86_64.dll,
    # libwinpthread-1.dll, ...) must be findable when the SANITIZED test binaries
    # run. This prepends for build-time spawns; tools/test_native_san.ps1 does the
    # same for the pio process itself so pio's test-runner child processes load them.
    env.PrependENVPath("PATH", LLVM_MINGW_BIN)


_apply_san_toolchain()