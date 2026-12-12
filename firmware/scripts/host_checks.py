"""Register the native firmware tests and AVR syntax checks."""

import os
from pathlib import Path
import shutil
import subprocess
import sys

from host_cases import register_cases


DEVICES = (("ATmega1284P", 5), ("AVR128DB64", 104))
AVR_HEADER_SCRIPTS = ("check_gpio_headers.py", "check_peripheral_headers.py")
GCC_WARNINGS = {
    "-Werror=incompatible-function-pointer-types": "-Werror=incompatible-pointer-types",
    "-Werror=unsequenced": "-Werror=sequence-point",
}


def execution_env(env):
    return {**os.environ, **env["ENV"]}


def add_test(env, firmware, checks, name, sources, args=(), compat=None):
    directory = checks / name
    objects = []
    for source in sources:
        obj = env.Object(str((directory / source).with_suffix(env.subst("$OBJSUFFIX"))),
                         str(firmware / source))
        if compat is not None:
            env.Depends(obj, compat)
        objects.extend(obj)
    program = env.Program(str(directory / name), objects)

    def run_test(target, source, env):
        return subprocess.run([source[0].get_abspath(), *args],
                              env=execution_env(env)).returncode

    action = env.Action(run_test, f"Running {name}")
    return env.AlwaysBuild(env.Alias(str(directory / "run"), program, action))


def register_avr_headers(env, firmware, checks):
    scripts = [str(firmware / "test/avr" / name) for name in AVR_HEADER_SCRIPTS]

    def check_headers(target, source, env):
        process_env = execution_env(env)
        include = Path(process_env.get(
            "AVR_INCLUDE_DIR",
            Path.home() / ".platformio/packages/toolchain-atmelavr/avr/include",
        ))
        missing = []
        if not shutil.which("clang", path=process_env.get("PATH")):
            missing.append("Clang")
        if not (include / "avr/io.h").is_file():
            missing.append(f"avr/io.h in {include}")
        if missing:
            required = process_env.get("Z80CTRL_REQUIRE_AVR_HEADERS") == "1"
            prefix = "Cannot run" if required else "Skipping"
            print(f"{prefix} AVR header checks. Missing {', '.join(missing)}.",
                  file=sys.stderr, flush=True)
            return int(required)

        process_env["AVR_INCLUDE_DIR"] = str(include.resolve())
        failed = False
        for script in source:
            result = subprocess.run([sys.executable, script.get_abspath()], env=process_env)
            failed |= result.returncode != 0
        return int(failed)

    action = env.Action(check_headers, "Checking AVR device headers")
    return env.AlwaysBuild(env.Alias(str(checks / "avr-headers"), scripts, action))


def configure_rev6(rev6, firmware):
    if rev6["PIOPLATFORM"] == "windows_x86":
        # Use GCC's packed mailbox layout. Exclude multimedia macros that
        # conflict with the CP/M DRV_FREE opcode in the FatFs Windows port.
        # MinGW needs LTO to discard unused functions with unresolved AVR
        # symbols. Use the same optimization level at compile and link time.
        rev6.Append(CCFLAGS=["-flto", "-mno-ms-bitfields"], LINKFLAGS=["-flto", "-O1"],
                    CPPDEFINES=["WIN32_LEAN_AND_MEAN"])
    mock = firmware / "test/memory_transfer_mock"
    compat = rev6.File(str(mock / "stdio_compat.h"))
    rev6.Append(
        CCFLAGS=["-std=gnu11", "-ffunction-sections", "-fdata-sections", "-include", compat],
        LINKFLAGS=["-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"],
        CPPDEFINES=[("BOARD_REV", 6), ("BANK_PORT", "0x78"), ("TMS_BASE", "0xBE")],
        CPPPATH=[str(mock), str(firmware / "include")] + [
            str(firmware / "lib" / library) for library in (
                "bus", "fatfs", "avr", "emulation", "iox", "peripherals", "util",
            )
        ],
    )
    return compat


def register(env, firmware, build, sanitize):
    """Return the always-run nodes for a host check configuration."""
    checks = build / "host-checks" / ("sanitize" if sanitize else "check")
    nodes = []
    for device, architecture in DEVICES:
        for peripheral in ("uart", "spi", "timer"):
            mock = f"test/avr_{peripheral}_mock"
            peripheral_env = env.Clone()
            peripheral_env.Append(
                CCFLAGS=["-std=c11"],
                CPPDEFINES=[f"__AVR_{device}__", ("__AVR_ARCH__", architecture),
                            ("F_CPU", "20000000UL")],
                CPPPATH=[str(firmware / mock), str(firmware / "lib/avr")],
            )
            nodes.extend(add_test(peripheral_env, firmware, checks, f"{device}-{peripheral}",
                                  (f"{mock}_test.c",)))

    rev6 = env.Clone()
    compat = configure_rev6(rev6, firmware)
    is_clang = "clang" in Path(env.subst("$CC")).name.lower()

    warnings = GCC_WARNINGS.copy()
    if env["PIOPLATFORM"] == "windows_x86":
        # GCC 4.9 lacks the specific incompatible-pointer-types switch.
        warnings["-Werror=incompatible-function-pointer-types"] = "-Werror"

    def run_rev6_mock(name, sources, flags=(), test_args=()):
        variant = rev6.Clone()
        if not is_clang:
            flags = tuple(warnings.get(flag, flag) for flag in flags)
        variant.MergeFlags(" ".join(flags))
        nodes.extend(add_test(variant, firmware, checks, name, sources, test_args, compat))

    register_cases(run_rev6_mock, firmware)
    nodes.extend(register_avr_headers(env, firmware, checks))
    return nodes
