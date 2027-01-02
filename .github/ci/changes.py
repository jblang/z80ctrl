"""Map changes in the Git tree to the tasks that consume them."""

import os
from pathlib import PurePosixPath
import subprocess


OUTPUTS = (
    "firmware", "checks", "compare", "guest", "romwbw", "integration",
    "native_romwbw", "win_launcher", "win_tools", "package", "test_package", "audit", "docs", "native",
)

# Keep the published asset list aligned with docs/build_pages.py.
ASSETS = {".bin", ".com", ".csv", ".gif", ".jpg", ".pdf", ".png", ".prg", ".svg"}
SHARED_CONFIG = {"platformio.ini", "firmware/platformio.ini"}
HOST_BUILD = {"firmware/host.ini", "firmware/scripts/host.py", "firmware/scripts/targets.py"}
FIRMWARE = ("firmware/src/", "firmware/include/", "firmware/lib/")


def classify_paths(paths):
    tasks = dict.fromkeys(OUTPUTS, False)
    for path in paths:
        name = PurePosixPath(path)
        suffix = name.suffix.lower()
        if path in {".github/workflows/ci.yml", ".github/ci/changes.py", ".github/ci/plan.py"}:
            return dict.fromkeys(OUTPUTS, True)
        if path == ".github/workflows/native.yml":
            tasks["native"] = True
        if path == ".github/ci/package.py":
            # Rebuild the firmware record along with any changed package format.
            tasks["firmware"] = True

        # Both PlatformIO entry points load the AVR and host environments.
        if path in SHARED_CONFIG or path in HOST_BUILD:
            tasks.update(checks=True, compare=True, guest=True, romwbw=True,
                         integration=True, native_romwbw=True, docs=True, audit=True)
        if (path in SHARED_CONFIG or path == "firmware/avr.ini"
                or (path.startswith(FIRMWARE) and suffix in {".c", ".h"})):
            tasks.update(firmware=True, checks=True, integration=True, docs=True, audit=True)

        if path in {"firmware/test/fixtures/z80ops.asm", "firmware/test/integration/disasm.py"}:
            # Only the local integration suite assembles the opcode fixture.
            tasks["integration"] = True
        elif path.startswith("firmware/test/integration/") and suffix in {".c", ".h", ".py"}:
            tasks["test_package"] = True
            if name.name != "romwbw.py":
                tasks["integration"] = True
            if name.name not in {"guests.py", "monitor.py"}:
                tasks["native_romwbw"] = True
        elif (path in {"firmware/test/host_cases.py", "firmware/test/run_board.py",
                       "firmware/test/test_board.py", "firmware/test/test_sd_catalog.py"}
              or (path.startswith("firmware/test/rev6/") and suffix == ".py")
              or (path.startswith("firmware/test/") and suffix in {".c", ".h"})):
            tasks["checks"] = True
        if path == "firmware/scripts/host_checks.py":
            tasks.update(checks=True, integration=True, native_romwbw=True, test_package=True)
        if (path == "firmware/test/run_integration.py" or
                path.startswith(("firmware/test/avr_uart_mock/", "firmware/test/memory_transfer_mock/"))):
            tasks.update(integration=True, native_romwbw=True, test_package=True)

        if (path.startswith("guest/") and suffix == ".asm") or path in {
            "firmware/scripts/guest_build.py", "firmware/scripts/host_tools.py",
        }:
            tasks.update(compare=True, guest=True, integration=True)
        if (path.startswith("guest/assets/") or path.startswith("guest/sd_card/")
                or path == "guest/bbcbasic"
                or path in {"firmware/scripts/sd_catalog.py", "firmware/scripts/sd_catalog.json"}):
            tasks.update(guest=True, integration=True)
        if path == "guest/assets/SIMHBOOT.BIN":
            tasks["checks"] = True  # Also used by the floppy mock.
        if path in {".gitmodules", "guest/RomWBW"}:
            # The ordinary card includes the submodule's ZSDOS license.
            tasks.update(guest=True, romwbw=True, native_romwbw=True)
        if path == "firmware/scripts/romwbw.py":
            tasks.update(romwbw=True, native_romwbw=True)
        if path == "firmware/scripts/python3.c":
            tasks["win_launcher"] = True
        if path.startswith("firmware/scripts/mingw/"):
            tasks["win_tools"] = True
        if path == "firmware/scripts/host_tools.py":
            tasks["native_romwbw"] = True

        if (path.startswith(("firmware/Doxy", "firmware/doxygen-"))
                or (path.startswith(FIRMWARE) and suffix == ".dox")):
            tasks.update(audit=True, docs=True)
        if path == "docs/audit_doxygen.py":
            tasks["audit"] = True
        if (suffix == ".md" or name.name == "README" or suffix in ASSETS or path in {
            "docs/build_pages.py", "docs/mkdocs.yml", "docs/requirements.txt", "docs/check_links.py",
        }):
            tasks["docs"] = True

    tasks["package"] = tasks["firmware"] or tasks["guest"] or tasks["romwbw"]
    tasks["test_package"] |= tasks["package"]
    return tasks


def changed_paths(base, head="HEAD"):
    """Include both sides of renames, deletions and submodule pointer changes."""
    data = subprocess.check_output([
        "git", "diff", "--name-only", "--no-renames", "-z", base, head,
    ])
    return [os.fsdecode(part) for part in data.split(b"\0") if part]
