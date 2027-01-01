"""Register the native firmware tests and AVR syntax checks."""

import os
from pathlib import Path
import shutil
import subprocess
import sys

DEVICES = (("ATmega1284P", 5), ("AVR128DB64", 104))
AVR_SOURCES = ("test/avr/gpio_probe.c", "lib/avr/avr_timer.c", "lib/avr/avr_uart.c",
               "lib/avr/avr_spi.c", "lib/peripherals/chipsel.c")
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


def register_avr_headers(env, firmware, standalone):
    def check_headers(target, source, env):
        settings = execution_env(env)
        required = standalone or settings.get("Z80CTRL_REQUIRE_AVR_HEADERS") == "1"
        default = Path(env.subst("$PROJECT_PACKAGES_DIR")) / "toolchain-atmelavr/avr/include"
        include = Path(settings.get("AVR_INCLUDE_DIR", default)).resolve()
        clang = shutil.which("clang", path=settings.get("PATH"))
        missing = []
        if not clang:
            missing.append("Clang")
        if not (include / "avr/io.h").is_file():
            missing.append(f"avr/io.h in {include}")
        if missing:
            prefix = "Cannot run" if required else "Skipping"
            print(f"{prefix} AVR header checks. Missing {', '.join(missing)}.", file=sys.stderr)
            return int(required)

        gpio, *peripherals = source
        common = [clang, "-fsyntax-only", "-std=gnu11", "-Wno-unknown-attributes",
                  "-I", str(firmware / "lib/avr")]
        failed = False
        for device, architecture in DEVICES:
            # Exercise the macros even if this Clang lacks the target CPU.
            flags = ["-Wno-macro-redefined", "-I", str(include),
                     f"-D__AVR_{device}__", f"-D__AVR_ARCH__={architecture}"]
            result = subprocess.run([*common, *flags, gpio.get_abspath()], env=settings)
            print(f"{device} GPIO: {'FAIL' if result.returncode else 'PASS'}")
            failed |= result.returncode != 0

            # Probe an empty translation unit so errors in real sources never cause skips.
            avr = [*common, "--target=avr", f"-mmcu={device.lower()}", "-ffreestanding"]
            probe = subprocess.run([*avr, "-x", "c", "-"], input="", text=True,
                                   capture_output=True, env=settings)
            if probe.returncode:
                if not required and "unknown target CPU" in probe.stderr:
                    print(f"Skipping {device} peripheral checks. Clang does not support this CPU.",
                          file=sys.stderr)
                    continue
                sys.stderr.write(probe.stderr)
                failed = True
                continue

            flags = ["-O1", "-Wall", "-Wextra", "-Werror", "-isystem", str(include),
                     "-I", str(firmware / "lib/peripherals"), "-DF_CPU=20000000UL"]
            for node in peripherals:
                path = Path(node.get_abspath())
                result = subprocess.run([*avr, *flags, path], env=settings)
                print(f"{device} {path.relative_to(firmware)}: {'FAIL' if result.returncode else 'PASS'}")
                failed |= result.returncode != 0
        return int(failed)

    sources = [str(firmware / name) for name in AVR_SOURCES]
    action = env.Action(check_headers, "Checking AVR device headers")
    return env.AddCustomTarget("avr-headers", sources, action, title="Check AVR device headers")


def configure_mock(mock_env, firmware):
    if mock_env["PIOPLATFORM"] == "windows_x86":
        # Use GCC's packed mailbox layout. Exclude multimedia macros that
        # conflict with the CP/M DRV_FREE opcode in the FatFs Windows port.
        # MinGW needs LTO to discard unused functions with unresolved AVR
        # symbols. Use the same optimization level at compile and link time.
        mock_env.Append(CCFLAGS=["-flto", "-mno-ms-bitfields"], LINKFLAGS=["-flto", "-O1"],
                        CPPDEFINES=["WIN32_LEAN_AND_MEAN"])
    mock = firmware / "test/memory_transfer_mock"
    compat = mock_env.File(str(mock / "stdio_compat.h"))
    mock_env.Append(
        CCFLAGS=["-std=gnu11", "-ffunction-sections", "-fdata-sections", "-include", compat],
        LINKFLAGS=["-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"],
        CPPDEFINES=[("BOARD_REV", 6)],
        CPPPATH=[str(mock), str(firmware / "include")] + [
            str(firmware / "lib" / library) for library in (
                "bus", "fatfs", "avr", "emulation", "iox", "peripherals", "util",
            )
        ],
    )
    return compat


def register(env, firmware, build, sanitize):
    """Return the always-run nodes for a host check configuration."""
    from host_cases import register_cases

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

    mock_env = env.Clone()
    compat = configure_mock(mock_env, firmware)
    is_clang = "clang" in Path(env.subst("$CC")).name.lower()

    warnings = GCC_WARNINGS.copy()
    if env["PIOPLATFORM"] == "windows_x86":
        # GCC 4.9 lacks the specific incompatible-pointer-types switch.
        warnings["-Werror=incompatible-function-pointer-types"] = "-Werror"

    def run_mock(name, sources, flags=(), test_args=(), board_rev=6):
        variant = mock_env.Clone()
        if board_rev != 6:
            variant["CPPDEFINES"] = [
                ("BOARD_REV", board_rev) if item == ("BOARD_REV", 6) else item
                for item in variant["CPPDEFINES"]
            ]
        if not is_clang:
            flags = tuple(warnings.get(flag, flag) for flag in flags)
        variant.MergeFlags(" ".join(flags))
        nodes.extend(add_test(variant, firmware, checks, name, sources, test_args, compat))

    register_cases(run_mock, firmware)
    return nodes
