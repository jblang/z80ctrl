"""PlatformIO targets for the host tools, test suites and SD card."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from SCons.Script import COMMAND_LINE_TARGETS

Import("env", "projenv")

firmware = Path(env.subst("$PROJECT_TEST_DIR")).parent
# SCons restores sys.path between the pre- and post-build scripts.
sys.path.insert(0, str(firmware / "test"))

import guest_build
import host_checks
import host_tools
import romwbw
from integration.build import DEFINES

build = Path(env.subst("$BUILD_DIR"))
card = Path(os.getenv("Z80CTRL_SD_CARD_DIR", firmware.parent / "guest/build/sd-card")).resolve()

if env["PIOPLATFORM"] == "native":
    compiler = os.getenv("CC") or ("clang" if shutil.which("clang") else "gcc")
    env.Replace(CC=compiler, LINK=compiler)
    projenv.Replace(CC=compiler)

host = env.Clone()
host.Replace(CCFLAGS=["-O1", "-g"], CPPPATH=[], CPPDEFINES=[])
compat = host_checks.configure_mock(projenv, firmware)
projenv.Prepend(CPPPATH=[str(firmware / "test/avr_uart_mock"), str(firmware / "test/integration")])
projenv.Append(CCFLAGS=["-O1", "-g", "-Werror=return-type"], CPPDEFINES=DEFINES)
if os.getenv("Z80CTRL_SUITE") == "benchmark":
    projenv.Append(CPPDEFINES=[("FEAT_BENCHMARK", 1)])
env.Depends(env["PIOBUILDFILES"], compat)
env.AppendUnique(LINKFLAGS=projenv["LINKFLAGS"])


def test_host_tools(target, source, env):
    tests = ["test_module_sizes", "test_avr_flags", "test_sd_catalog"]
    if sys.platform == "linux" and sys.version_info >= (3, 11):
        tests.append("test_board")
    return subprocess.run([sys.executable, "-B", "-m", "unittest", *tests],
                          cwd=firmware / "test").returncode


headers = host_checks.register_avr_headers(env, firmware, "avr-headers" in COMMAND_LINE_TARGETS)
for name, title in (("check", "Run host regression tests"), ("sanitize", "Run with ASan and UBSan")):
    tests = []
    action = None
    if name in COMMAND_LINE_TARGETS:
        checks = host.Clone()
        if name == "sanitize":
            flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
            checks.Append(CCFLAGS=flags, LINKFLAGS=flags)
        tests = host_checks.register(checks, firmware, build, name == "sanitize") + headers
        if name == "check":
            action = env.Action(test_host_tools, "Test host tools without hardware")
    env.AddCustomTarget(name, tests, action, title=title)


def run_doc_script(script, *args):
    settings = host_checks.execution_env(env)
    if script != "check_links.py" and not shutil.which("doxygen", path=settings.get("PATH")):
        print("Install Doxygen 1.18.0 on PATH to build the firmware reference.", file=sys.stderr)
        return 1
    return subprocess.run([sys.executable, "-B", "-X", "utf8", f"docs/{script}", *args],
                          cwd=firmware.parent, env=settings).returncode


def check_links(target, source, env):
    return run_doc_script("check_links.py")


def audit_doxygen(target, source, env):
    return run_doc_script("audit_doxygen.py")


def build_pages(target, source, env):
    # Replace the previous preview only after a successful build.
    output = build / "pages"
    build.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=build) as tmp:
        site = Path(tmp) / "site"
        result = run_doc_script("build_pages.py", site)
        if result:
            return result
        if output.exists():
            output.rename(Path(tmp) / "previous")
        site.rename(output)
    print(f"Open {output / 'index.html'}")
    return 0


links = env.AddCustomTarget("check-links", None, env.Action(check_links, "Check Markdown links"),
                            title="Check Markdown links")
env.AddCustomTarget("audit-doxygen", None, env.Action(audit_doxygen, "Audit Doxygen profiles"),
                    title="Audit Doxygen profiles")
env.AddCustomTarget("pages", links, env.Action(build_pages, "Build the documentation site"),
                    title="Build the documentation site")

# A supplied card is read-only. Monitor-only and package checks do not
# depend on the assembler or on a locally staged card.
supplied = os.getenv("Z80CTRL_CARD")
suite = os.getenv("Z80CTRL_SUITE", "all" if "integration-all" in COMMAND_LINE_TARGETS else "both")
integration = {"integration", "integration-all"}.intersection(COMMAND_LINE_TARGETS)
interactive = "interactive" in COMMAND_LINE_TARGETS
image = os.getenv("Z80CTRL_IMAGE")
seed_image = interactive and not (image and Path(image).exists())
stage_guests = not supplied and (seed_image or (integration and suite in ("both", "guests", "all", "benchmark")))
test_disasm = integration and (suite == "disasm" or (not supplied and suite in ("both", "all")))
guest_targets = {"guest", "guest-compare", "sd-card"}.intersection(COMMAND_LINE_TARGETS)
need_card = stage_guests or "sd-card" in COMMAND_LINE_TARGETS
assembler, zxcc, guests, staged = [], None, [], []
if test_disasm or stage_guests or guest_targets or "z80asm" in COMMAND_LINE_TARGETS:
    assembler = host_tools.z80asm(host, firmware, build)
if (need_card and (firmware.parent / "guest/bbcbasic/src/Z8CDIST.Z80").is_file()
        and (firmware.parent / "guest/RomWBW/Tools/cpm/bin80/Z80ASM.COM").is_file()):
    zxcc = host_tools.zxcc(host, firmware, build)
if need_card or guest_targets:
    guests, staged = guest_build.register(host, firmware, assembler, card,
                                          stage_card=need_card, zxcc=zxcc)
env.AddCustomTarget("z80asm", assembler, None, title="Build z80asm", always_build=False)
env.AddCustomTarget("guest", guests, None, title="Assemble guest software", always_build=False)
env.AddCustomTarget("guest-compare", guests, env.Action(guest_build.compare, "Compare guest binaries"),
                    title="Compare z80asm and SjASMPlus")
env.AddCustomTarget("sd-card", staged, None, title="Stage SD card files", always_build=False)


mtools = []
if integration or seed_image or {"mtools", "board-rehearse"}.intersection(COMMAND_LINE_TARGETS):
    mtools = [host_tools.mtools(host, firmware, build)]
env.AddCustomTarget("mtools", mtools, None, title="Build GNU mtools", always_build=False)


def run_integration(target, source, env):
    command = [sys.executable, str(firmware / "test/run_integration.py"), suite,
               "--runner", source[0].get_abspath(), "--card", str(supplied or card),
               "--seed", os.getenv("Z80CTRL_SEED", "0")]
    if test_disasm:
        command.extend(["--z80asm", assembler.get_abspath()])
    if os.getenv("Z80CTRL_KEEP") == "1":
        command.append("--keep")
    settings = dict(os.environ, Z80CTRL_MTOOLS=mtools[0].get_abspath())
    return subprocess.run(command, env=settings).returncode


def run_interactive(target, source, env):
    command = [sys.executable, str(firmware / "test/run_integration.py"), "--interactive",
               "--runner", source[0].get_abspath(), "--card", str(supplied or card)]
    if image:
        command.extend(["--image", image])
    settings = os.environ.copy()
    if seed_image:
        settings["Z80CTRL_MTOOLS"] = mtools[0].get_abspath()
    return subprocess.run(command, env=settings).returncode


env.AddCustomTarget("interactive", list(env["PIOMAINPROG"]) + mtools + staged,
                    env.Action(run_interactive, "Start the host console"),
                    title="Run the monitor and guests interactively")


def run_board(target, source, env):
    command = [sys.executable, "-B", str(firmware / "test/run_board.py")]
    settings = os.environ.copy()
    if source:
        command.extend(["rehearse", "--runner", source[0].get_abspath(), "--card", str(supplied or card)])
        settings["Z80CTRL_MTOOLS"] = mtools[0].get_abspath()
    return subprocess.run(command, cwd=firmware.parent, env=settings).returncode


env.AddCustomTarget("board", None, env.Action(run_board, "Run Rev 6 hardware checks"),
                    title="Test the prepared Rev 6 board via UART0")
env.AddCustomTarget("board-rehearse", list(env["PIOMAINPROG"]) + mtools,
                    env.Action(run_board, "Rehearse the board checks on a host image"),
                    title="Rehearse Rev 6 checks without hardware")


rom_target = romwbw.register(env, host, firmware, build, card)
dependencies = list(env["PIOMAINPROG"]) + mtools
if test_disasm:
    dependencies.append(assembler)
if stage_guests:
    dependencies.extend(staged)
if not supplied and "integration-all" in integration and suite in ("all", "romwbw"):
    dependencies.extend(rom_target)
for name, title in (("integration", "Test the monitor and guests"),
                    ("integration-all", "Include RomWBW boot tests")):
    env.AddCustomTarget(name, dependencies, env.Action(run_integration, title), title=title)
