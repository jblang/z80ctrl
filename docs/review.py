"""Run common z80ctrl checks and collect evidence from the repository root."""

import argparse
import csv
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
from statistics import median
import subprocess
import struct
import sys
from urllib.parse import unquote, urlsplit
from zipfile import ZipFile

import check_links

ROOT = check_links.ROOT
PLANS = Path("docs/developer/plans")
FORK = Path("guest/RomWBW")
HOST = "host-win" if os.name == "nt" else "host"
sys.path.insert(0, str(ROOT / "firmware/scripts"))
from avr_flags import measurement
sys.path.insert(0, str(ROOT / ".github/ci"))
import package as release_package


def git(*args, repo="."):
    return subprocess.check_output(["git", "-C", repo, *args], text=True).rstrip("\n")


def pio(environment, *targets, **settings):
    env = os.environ.copy()
    for name in ("Z80CTRL_CARD", "Z80CTRL_SUITE", "Z80CTRL_SD_CARD_DIR", "Z80CTRL_SEED"):
        env.pop(name, None)
    args = ["pio", "run", "-e", environment]
    for target in targets:
        args.extend(["-t", target])
    print("+", *args, flush=True)
    subprocess.run(args, env={**env, **settings}, check=True)


def check():
    for env in release_package.FIRMWARE_ENVS:
        pio(env)
    pio(HOST, "check")
    pio(HOST, "integration")
    subprocess.run([sys.executable, "-B", "docs/check_links.py"], check=True)
    subprocess.run([sys.executable, "-B", ".github/ci/edits.py"], check=True)
    for scope in ([], ["--cached"]):
        subprocess.run(["git", "diff", *scope, "--check"], check=True)
    print(git("status", "--short", "--untracked-files=all") or "Clean worktree")


def snapshot(folder, env="rev6"):
    """Keep each linked image and the source state that produced it."""
    folder.mkdir(parents=True)
    pio(env)
    build_root = Path(os.getenv("PLATFORMIO_BUILD_DIR", "firmware/.pio/build"))
    build = build_root / env
    for name in ("firmware.hex", "firmware.elf"):
        shutil.copyfile(build / name, folder / name)
    core = Path(os.getenv("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    packages = Path(os.getenv("PLATFORMIO_PACKAGES_DIR", core / "packages"))
    tools = packages / "toolchain-atmelavr/bin"
    flash, ram, digest = measurement(folder, tools)
    record = release_package.firmware_record({env: folder / "firmware.hex"})
    record.update(flash=flash, static_sram=ram)
    (folder / "build.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(f"{folder} ({env}): {flash} flash, {ram} static SRAM, HEX SHA-256 {digest}")
    if record["changes"]:
        print("Local changes recorded in build.json. Treat HEAD as a baseline.")
    return record


def compare(before, after):
    for field in ("compiler", "flags", "avr_ini_sha256"):
        if before[field] != after[field]:
            raise ValueError(f"{field} differs. Review build settings before comparing.")
    for key in ("flash", "static_sram"):
        print(f"{key}: {before[key]} -> {after[key]} ({after[key] - before[key]:+d} bytes)")


def library_member(data, filename):
    """Read the one active client entry from a CP/M LBR (128-byte sectors)."""
    directory = int.from_bytes(data[14:16], "little") * 128
    stem, suffix = filename.split(".")
    key = f"{stem:8}{suffix:3}".encode("ascii")
    if not 128 <= directory <= len(data):
        raise ValueError("Invalid LBR directory length")
    entries = [offset for offset in range(32, directory, 32)
               if data[offset:offset + 12] == b"\0" + key]
    if len(entries) != 1:
        raise ValueError(f"Expected one active {filename} in library")
    sector, count = struct.unpack_from("<HH", data, entries[0] + 12)
    start = sector * 128
    end = start + count * 128
    if not directory <= start < end <= len(data):
        raise ValueError(f"Invalid {filename} extent in library")
    return data[start:end]


def verify_clients(image, output):
    tools = FORK / "Tools"
    copy = tools / ("cpmtools/cpmcp.exe" if os.name == "nt" else platform.system() + "/cpmcp")
    builds = FORK / "Source/CPNET"
    output.mkdir(parents=True)
    for number, client, archive in ((0, "SNIOS.SPR", "CPN12Z8C.LBR"), (3, "NDOS3.COM", "CPN3Z8C.LBR")):
        for user, name, source in ((0, client, builds / "z80ctrl"), (4, archive, builds)):
            target = output / name
            subprocess.run([copy.resolve(), "-f", f"wbw_hd1k_{number}", image.resolve(),
                            f"{user}:{name}", target.resolve()], cwd=tools / "cpmtools", check=True)
            if target.read_bytes() != (source / name.lower()).read_bytes():
                raise ValueError(f"Slice {number}: stale {name}")
        if library_member((output / archive).read_bytes(), client) != (output / client).read_bytes():
            raise ValueError(f"Slice {number}: stale {client} in {archive}")
        print(f"Slice {number}: installed and archived {client} match the build")


def package(folder):
    """Build with the pinned fork and run the package tests used by CI."""
    if not (FORK / ".git").exists():
        raise ValueError("Initialize guest/RomWBW with git submodule update --init guest/RomWBW")
    revision = git("rev-parse", "HEAD", repo=FORK)
    if git("status", "--porcelain", repo=FORK) or revision != git("rev-parse", ":guest/RomWBW"):
        raise ValueError("Check RomWBW changes and the staged submodule pin before packaging")
    folder.mkdir(parents=True)
    build_root = Path(os.getenv("PLATFORMIO_BUILD_DIR", "firmware/.pio/build"))
    hex_files = {}
    for env in release_package.FIRMWARE_ENVS:
        pio(env)
        dest = folder / f"{env}.hex"
        shutil.copyfile(build_root / env / "firmware.hex", dest)
        hex_files[env] = dest
    build = release_package.firmware_record(hex_files)
    (folder / "build.json").write_text(json.dumps(build, indent=2) + "\n", encoding="utf-8")
    card = folder / "sd_card"
    pio(HOST, "sd-card", "romwbw", Z80CTRL_SD_CARD_DIR=str(card.resolve()))
    archive = folder / "z80ctrl.zip"
    release_package.write_package(archive, hex_files, card, build)
    with ZipFile(archive) as source:
        source.extractall(folder / "extracted")
    extracted = folder / "extracted/sd_card"
    release_package.verify(folder / "extracted", revision, git("rev-parse", "HEAD"))
    verify_clients(extracted / "romwbw/hd0.img", folder / "clients")
    for suite, seed in (("all", "0"), ("romwbw", "42")):
        pio(HOST, "integration-all", Z80CTRL_CARD=str(extracted.resolve()),
            Z80CTRL_SUITE=suite, Z80CTRL_SEED=seed)
    print(f"Passed {archive} SHA-256 {release_package.sha256(archive)}")


def destinations(page):
    lines = page.read_text(encoding="utf-8").splitlines()
    for number, start, end in check_links.destinations(lines):
        url = urlsplit(lines[number - 1][start:end])
        if url.path and not url.scheme and not url.netloc:
            yield number, (page.parent / unquote(url.path)).resolve()


def csv_issues(path):
    """Recognize the build register and board report conventions when present."""
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = csv.reader(stream, strict=True)
        header = next(rows, [])
        if not header or len(set(header)) != len(header):
            yield f"{path}: missing or duplicate column names"
            return
        count = 0
        for row in rows:
            if not row:
                continue
            count += 1
            where = f"{path}:{rows.line_num}"
            if len(row) != len(header):
                yield f"{where}: expected {len(header)} columns, got {len(row)}"
                continue
            values = dict(zip(header, row))
            if header in (["field", "value"], ["run", "field", "value"]):
                values = {row[-2]: row[-1]}
            for name, value in values.items():
                if name.endswith("sha256") and value and not re.fullmatch("[0-9a-fA-F]{64}", value):
                    yield f"{where}: invalid {name}"
                if name.endswith(("_base", "_next", "_revision")) and value == "pending":
                    yield f"{where}: unresolved {name}"
            if "z80ctrl_base" in values and not (values["z80ctrl_base"] or values.get("romwbw_base")):
                yield f"{where}: missing source revision"
        if not count:
            yield f"{path}: header without measurements"


def plan(page):
    page = page.resolve()
    relative = page.relative_to(PLANS.resolve())
    if page.suffix != ".md" or page.name == "README.md" or not page.is_file():
        raise ValueError("Choose an individual Markdown plan")
    archived = relative.parts[0] == "complete"
    index = PLANS / ("complete/README.md" if archived else "README.md")
    errors = []
    if page not in {target for _, target in destinations(index)}:
        errors.append(f"Missing plan link in {index}")
    sidebar = Path("docs/mkdocs.yml").read_text(encoding="utf-8").splitlines()
    if sum(line.strip().endswith(": " + page.relative_to(ROOT).as_posix()) for line in sidebar) != 1:
        errors.append("Expected one plan entry in docs/mkdocs.yml")
    evidence = page.with_suffix("")
    tracked = set(git("ls-files", "--", str(PLANS)).splitlines())
    links = {target for _, target in destinations(page)}
    files = [file for file in evidence.rglob("*") if file.is_file()]
    for file in [page, *sorted(files)]:
        if file.relative_to(ROOT).as_posix() not in tracked:
            errors.append(f"Missing from Git index: {file.relative_to(ROOT)}")
        if file != page and file not in links:
            print("Review indirect or missing evidence link:", file.relative_to(ROOT))
        if file.suffix == ".csv":
            errors.extend(csv_issues(file))
    print(f"{relative}: {len(files)} evidence files. Incoming links to review when moving:")
    for name in git("ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "*.md").split("\0"):
        source = Path(name)
        if source.is_file() and source.resolve() != page:
            for number, target in destinations(source):
                if target == page or evidence in target.parents or target == evidence:
                    print(f"  {source}:{number}")
    if check_links.main():
        errors.append("Fix repository links")
    if errors:
        raise ValueError("\n".join(errors))
    print("Mechanical checks passed. Review the outcome and remaining work in docs/developer/plan-guide.md.")


def fields(value, key=""):
    if isinstance(value, dict):
        for name, item in value.items():
            yield from fields(item, f"{key}.{name}" if key else name)
    elif isinstance(value, list):
        for i, item in enumerate(value):
            yield from fields(item, f"{key}[{i}]")
    else:
        yield key, value


def samples(report):
    simulated = {"clock": "simulated read only", "transfer": "image readback only"}
    checks = report["checks"]
    if report["status"] != "passed" or not checks:
        raise ValueError("Incomplete or failed checks")
    for name, state in checks.items():
        if report["mode"] == "rehearsal" and name in simulated and state == simulated[name]:
            continue
        if state != "passed":
            raise ValueError(f"Incomplete check: {name} ({state})")
    if "benchmark" not in checks and checks.get("cleanup") != "passed":
        raise ValueError("Missing cleanup result")
    if report.get("fixture_cleanup", "passed") != "passed":
        raise ValueError("Fixture cleanup failed")
    result = {(name, "s"): value for name, value in report["command_seconds"].items()}
    for name, row in report.get("benchmark", {}).items():
        if row["count"] > 0:
            result[(name, row["unit"] + "/op")] = row["total"] / row["count"]
        elif row["count"] < 0:
            raise ValueError("Negative operation count")
    if not result or any(value < 0 or not math.isfinite(value) for value in result.values()):
        raise ValueError("Missing or invalid timing samples")
    return result


def reports(paths, output):
    """Keep every raw report field. Summarize comparable successful runs only."""
    runs = []
    seen = set()
    for path in paths:
        if path.is_dir():
            path /= "report.json"
        if path.resolve() in seen:
            raise ValueError(f"Duplicate report: {path}")
        seen.add(path.resolve())
        report = json.loads(path.read_text(encoding="utf-8"))
        if not isinstance(report, dict):
            raise ValueError(f"Expected a board report in {path}")
        runs.append(report)
    if output:
        with output.open("x", encoding="utf-8", newline="") as stream:
            writer = csv.writer(stream, lineterminator="\n")
            writer.writerow(["run", "field", "value"])
            for i, report in enumerate(runs, 1):
                for name, value in fields(report):
                    writer.writerow([i, name, value])
    for name in ("mode", "checkout_revision", "inputs", "marker", "firmware_sha256",
                 "romwbw_revision", "checks", "settings"):
        if any(run.get(name) != runs[0].get(name) for run in runs):
            raise ValueError(f"Mixed {name}. Summarize each setup separately.")
    results = [samples(run) for run in runs]
    if any(result.keys() != results[0].keys() for result in results):
        raise ValueError("Different commands, units or active counters")
    print(runs[0]["mode"], runs[0]["checkout_revision"], "HEX", runs[0].get("firmware_sha256", "unrecorded"))
    print("n  median  min  max  unit  command")
    for name, unit in sorted(results[0]):
        values = [result[name, unit] for result in results]
        print(len(values), f"{median(values):g} {min(values):g} {max(values):g}", unit, name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("check", help="Firmware builds, host checks, integration, links and Git checks")
    audit = commands.add_parser("plan", help="check a plan and list incoming links")
    audit.add_argument("page", type=Path)
    clients = commands.add_parser("clients", help="compare staged CP/NET clients and archives with the fork build")
    clients.add_argument("card", type=Path, help="staged SD card directory")
    clients.add_argument("folder", type=Path, help="new extraction directory under scratch/")
    for name, help_text in (("size", "save firmware image, sizes and hash"),
                            ("package", "build a ZIP, extract and run package integration twice")):
        command = commands.add_parser(name, help=help_text)
        command.add_argument("folder", type=Path, help="new output directory under scratch/")
        if name == "size":
            command.add_argument("--env", choices=release_package.FIRMWARE_ENVS, default="rev6",
                                 help="firmware environment to measure (default: rev6)")
            command.add_argument("--against", type=Path, help="previous size directory")
    timing = commands.add_parser("reports", help="summarize related run_board.py reports")
    timing.add_argument("paths", nargs="+", type=Path, help="run directories or report.json files")
    timing.add_argument("--csv", type=Path, help="new file for all raw fields, including failed runs")
    args = parser.parse_args()
    if Path.cwd() != ROOT:
        parser.error("Run from the repository root")
    try:
        if hasattr(args, "folder") and ROOT / "scratch" not in args.folder.resolve().parents:
            raise ValueError("Choose a new directory under scratch/")
        if args.command == "plan":
            plan(args.page)
        elif args.command == "check":
            check()
        elif args.command == "package":
            package(args.folder)
        elif args.command == "clients":
            verify_clients(args.card / "romwbw/hd0.img", args.folder)
        elif args.command == "size":
            before = json.loads((args.against / "build.json").read_text(encoding="utf-8")) if args.against else None
            after = snapshot(args.folder, args.env)
            if before:
                compare(before, after)
        else:
            reports(args.paths, args.csv)
    except (OSError, ValueError, KeyError, TypeError, csv.Error, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Review failed: {error}\n")


if __name__ == "__main__":
    main()
