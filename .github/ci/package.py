"""Record firmware build provenance and verify the contents of a distribution ZIP."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED


MANIFEST = "manifest.json"
COMPONENTS = ("firmware", "guest", "romwbw")
REQUIRED = {"firmware/rev6.hex", "firmware/rev4.hex", "sd_card/romwbw/source.txt",
            "sd_card/romwbw/romwbw.rom", "sd_card/romwbw/hd0.img"}


def git(*args):
    return subprocess.check_output(["git", *args], text=True).rstrip("\n")


def sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def firmware_record(hex_file, rev4_hex=None):
    """Capture settings on the machine that actually built the firmware."""
    core = Path(os.getenv("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    packages = Path(os.getenv("PLATFORMIO_PACKAGES_DIR", core / "packages"))
    compiler = packages / "toolchain-atmelavr/bin/avr-gcc"
    config = json.loads(subprocess.check_output(["pio", "project", "config", "--json-output"], text=True))
    settings = dict(config)
    rev6 = dict(settings["env:rev6"])
    record = {
        "checkout_revision": git("rev-parse", "HEAD"),
        "changes": git("status", "--short", "--untracked-files=all"),
        "compiler": subprocess.check_output([compiler, "--version"], text=True).splitlines()[0],
        "flags": os.getenv("PLATFORMIO_BUILD_FLAGS", ""),
        "avr_ini_sha256": sha256(Path("firmware/avr.ini")),
        "platformio_version": subprocess.check_output(["pio", "--version"], text=True).strip(),
        "platformio_packages": subprocess.check_output(["pio", "pkg", "list", "-e", "rev6"], text=True).strip(),
        "rev6_settings": {key: value for key, value in rev6.items()
                          if key.startswith(("build_", "board", "platform", "lib_"))},
        "hex_sha256": sha256(hex_file),
        "ci_run_id": os.getenv("GITHUB_RUN_ID"),
        "ci_run_attempt": os.getenv("GITHUB_RUN_ATTEMPT"),
    }
    if rev4_hex is not None:
        rev4 = dict(settings["env:rev4"])
        record["rev4_settings"] = {key: value for key, value in rev4.items()
                                   if key.startswith(("build_", "board", "platform", "lib_"))}
        record["rev4_hex_sha256"] = sha256(rev4_hex)
    return record


def write_package(archive, firmware_hex, rev4_hex, card, firmware_build, component_runs=None):
    """Keep the producing firmware revision even when CI reuses the artifact."""
    files = {"firmware/rev6.hex": firmware_hex, "firmware/rev4.hex": rev4_hex}
    for path in sorted(card.rglob("*")):
        if path.is_file():
            files["sd_card/" + path.relative_to(card).as_posix()] = path
    revision = git("rev-parse", "HEAD")
    fork = git("rev-parse", ":guest/RomWBW")
    build = dict(firmware_build)
    build["dirty"] = bool(build.pop("changes"))
    manifest = {
        "schema_version": 1,
        "checkout_revision": revision,
        "dirty": bool(git("status", "--short", "--untracked-files=all")),
        "romwbw_revision": fork,
        "firmware_build": build,
        "ci_run_id": os.getenv("GITHUB_RUN_ID") if component_runs else None,
        "ci_run_attempt": os.getenv("GITHUB_RUN_ATTEMPT") if component_runs else None,
        "component_runs": component_runs,
        "sha256": {name: sha256(path) for name, path in files.items()},
    }
    check_manifest(manifest, fork, revision)
    check_romwbw(files["sd_card/romwbw/source.txt"], fork)
    with ZipFile(archive, "x", ZIP_DEFLATED) as output:
        for name, path in files.items():
            output.write(path, name)
        output.writestr(MANIFEST, json.dumps(manifest, indent=2) + "\n")
    return manifest


def check_romwbw(source, revision):
    if not source.read_text(encoding="ascii").rstrip().endswith("/" + revision):
        raise ValueError("Packaged RomWBW source revision differs from the pin")


def check_manifest(manifest, expected_fork, expected_revision):
    if manifest["schema_version"] != 1:
        raise ValueError("Unsupported package manifest version")
    if manifest["romwbw_revision"] != expected_fork:
        raise ValueError("Packaged RomWBW revision differs from the pin")
    if expected_revision and manifest["checkout_revision"] != expected_revision:
        raise ValueError("Package checkout revision differs from the assembly revision")
    if not REQUIRED <= manifest["sha256"].keys():
        raise ValueError("Missing required package files")
    if any(manifest["sha256"][name] == hashlib.sha256(b"").hexdigest() for name in REQUIRED):
        raise ValueError("Empty required package file")
    build = manifest["firmware_build"]
    if build["hex_sha256"] != manifest["sha256"]["firmware/rev6.hex"]:
        raise ValueError("Firmware build record digest differs from the packaged HEX")
    if build["rev4_hex_sha256"] != manifest["sha256"]["firmware/rev4.hex"]:
        raise ValueError("Rev 4 firmware build record digest differs from the packaged HEX")
    runs = manifest["component_runs"]
    if runs is None:
        if build["checkout_revision"] != manifest["checkout_revision"]:
            raise ValueError("Local firmware checkout differs from the assembly revision")
    else:
        if set(runs) != set(COMPONENTS) or build["ci_run_id"] != runs["firmware"]:
            raise ValueError("Firmware build record differs from the component run")
        if (runs["firmware"] == manifest["ci_run_id"]
                and build["checkout_revision"] != manifest["checkout_revision"]):
            raise ValueError("Firmware revision differs from the current assembly revision")
        if manifest["dirty"] or build["dirty"]:
            raise ValueError("CI package contains local changes")


def verify(directory, expected_fork, expected_revision=None):
    manifest = json.loads((directory / MANIFEST).read_text(encoding="utf-8"))
    check_manifest(manifest, expected_fork, expected_revision)
    actual = {path.relative_to(directory).as_posix(): sha256(path)
              for path in directory.rglob("*") if path.is_file() and path != directory / MANIFEST}
    if actual.keys() != manifest["sha256"].keys():
        raise ValueError("Extracted package file list differs from its manifest")
    for name, digest in actual.items():
        if digest != manifest["sha256"][name]:
            raise ValueError(f"Package SHA-256 mismatch: {name}")
    check_romwbw(directory / "sd_card/romwbw/source.txt", expected_fork)
    print(f"Verified {len(actual)} packaged files from {manifest['checkout_revision']}")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    firmware = commands.add_parser("firmware", help="record a firmware component's build")
    firmware.add_argument("directory", type=Path)
    create = commands.add_parser("create", help="package downloaded CI components")
    create.add_argument("directory", type=Path)
    create.add_argument("archive", type=Path)
    for component in COMPONENTS:
        create.add_argument(f"--{component}-run", required=True)
    check = commands.add_parser("verify", help="verify an extracted package against the current pin")
    check.add_argument("directory", type=Path)
    check.add_argument("--current-revision", action="store_true", help="require the current parent revision")
    args = parser.parse_args()
    try:
        if args.command == "firmware":
            record = firmware_record(args.directory / "rev6.hex", args.directory / "rev4.hex")
            (args.directory / "build.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
        elif args.command == "create":
            firmware_dir = args.directory / "firmware"
            record = json.loads((firmware_dir / "build.json").read_text(encoding="utf-8"))
            runs = {component: getattr(args, component + "_run") for component in COMPONENTS}
            write_package(args.archive, firmware_dir / "rev6.hex", firmware_dir / "rev4.hex",
                          args.directory / "sd_card", record, runs)
        else:
            verify(args.directory, git("rev-parse", ":guest/RomWBW"),
                   git("rev-parse", "HEAD") if args.current_revision else None)
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Package failed: {error}\n")


if __name__ == "__main__":
    main()
