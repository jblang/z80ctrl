"""Run the sanitized firmware mocks and AVR header checks."""

from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


sys.dont_write_bytecode = True
from host_cases import register_cases

ROOT = Path(__file__).resolve().parents[1]
DEVICES = (("ATmega1284P", 5), ("AVR128DB64", 104))
SANITIZER_FLAGS = (
    "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
)
FALLBACK_FLAGS = ("-O1", "-g")


def select_compiler(build_dir):
    clang = shutil.which("clang")
    compiler = clang or shutil.which("gcc")
    if compiler is None:
        return None, False, ()

    is_clang = clang is not None
    probe_src = Path(build_dir) / "_probe.c"
    probe_bin = Path(build_dir) / "_probe"
    probe_src.write_text("int main(void) { return 0; }\n", encoding="utf-8")
    probe = subprocess.run(
        [compiler, *SANITIZER_FLAGS, str(probe_src), "-o", str(probe_bin)],
        capture_output=True,
        text=True,
    )
    if probe.returncode == 0:
        return compiler, is_clang, SANITIZER_FLAGS

    print(
        f"Warning: {Path(compiler).name} sanitizers unavailable; running host tests without ASan/UBSan",
        file=sys.stderr,
    )
    return compiler, is_clang, FALLBACK_FLAGS


def adapt_flags(flags, is_clang):
    if is_clang:
        return list(flags)
    flag_map = {
        "-Werror=incompatible-function-pointer-types": "-Werror=incompatible-pointer-types",
        "-Werror=unsequenced": "-Werror=sequence-point",
    }
    return [flag_map.get(flag, flag) for flag in flags]


def build_rev6_mock(compiler, is_clang, compile_flags, build_dir, name, sources, extra_flags=()):
    executable = Path(build_dir) / name
    mock = "test/memory_transfer_mock"
    # Link only the production functions reached by this test and its mocks.
    strip_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    command = [
        compiler, "-std=gnu11", *compile_flags,
        "-ffunction-sections", "-fdata-sections", strip_unused,
        "-DBOARD_REV=6", "-DBANK_PORT=0x78", "-DTMS_BASE=0xBE",
        *adapt_flags(extra_flags, is_clang),
        f"-I{mock}", "-Iinclude", "-Ilib/bus", "-Ilib/fatfs",
        "-Ilib/avr", "-Ilib/emulation", "-Ilib/iox", "-Ilib/peripherals", "-Ilib/util",
        "-include", f"{mock}/stdio_compat.h",
        *sources, "-o", str(executable),
    ]
    print(f"rev6 {name} mock", flush=True)
    subprocess.run(command, cwd=ROOT, check=True)
    return executable


def run_rev6_mock(compiler, is_clang, compile_flags, build_dir, name, sources, extra_flags=(), test_args=()):
    executable = build_rev6_mock(compiler, is_clang, compile_flags, build_dir, name, sources, extra_flags)
    subprocess.run([executable, *test_args], check=True)


def main():
    try:
        with TemporaryDirectory(prefix="z80ctrl-host-") as build_dir:
            compiler, is_clang, compile_flags = select_compiler(build_dir)
            if compiler is None:
                print("clang or gcc is required to run host tests", file=sys.stderr)
                return 1

            for device, architecture in DEVICES:
                for peripheral in ("uart", "spi", "timer"):
                    mock = f"test/avr_{peripheral}_mock"
                    executable = Path(build_dir) / f"{device}-{peripheral}"
                    command = [
                        compiler,
                        "-std=c11", *compile_flags,
                        f"-D__AVR_{device}__",
                        f"-D__AVR_ARCH__={architecture}",
                        "-DF_CPU=20000000UL",
                        f"-I{mock}", "-Ilib/avr",
                        f"{mock}_test.c", "-o", str(executable),
                    ]
                    print(f"{device} {peripheral} mock", flush=True)
                    subprocess.run(command, cwd=ROOT, check=True)
                    subprocess.run([executable], check=True)

            def run_case(name, sources, flags=(), test_args=()):
                run_rev6_mock(compiler, is_clang, compile_flags, build_dir,
                              name, sources, flags, test_args)

            register_cases(run_case, ROOT)

            if is_clang:
                for script in ("check_gpio_headers.py", "check_peripheral_headers.py"):
                    print(script, flush=True)
                    subprocess.run([sys.executable, f"test/avr/{script}"], cwd=ROOT, check=True)
            else:
                print("Skipping AVR clang header checks (clang not installed)", flush=True)
    except (OSError, subprocess.CalledProcessError) as error:
        print(error, file=sys.stderr)
        return 1

    print("Host regression suite passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
