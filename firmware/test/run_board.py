"""Run Rev 6 tests over UART0 or rehearse them on a disposable image."""

import argparse
from contextlib import contextmanager
import fcntl
import json
import os
from pathlib import Path
import shutil
from statistics import mean
import subprocess
import sys
import tempfile
import time

from rev6.media import Card, Journal, inputs, require, save, volume


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_STATE = Path.home() / ".local/state/z80ctrl/rev6"


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", nargs="?", default="run",
                        choices=["run", "setup", "update", "recover", "retire", "rehearse"])
    parser.add_argument("--state", type=Path, default=os.getenv("Z80CTRL_BOARD_STATE", DEFAULT_STATE),
                        help="host profile, backups and logs")
    parser.add_argument("--profile", default=os.getenv("Z80CTRL_BOARD_PROFILE"),
                        help="select a saved card by volume ID (default: most recently prepared)")
    parser.add_argument("--volume", type=Path,
                        help="removable FAT32 mount point (update uses ZMODEM when omitted)")
    parser.add_argument("--card", type=Path, default=os.getenv("Z80CTRL_CARD", ROOT / "guest/build/sd-card"),
                        help="source directory containing packaged guest programs")
    parser.add_argument("--cpm2", type=Path, default=os.getenv("Z80CTRL_CPM2"), help="source cpm2.dsk")
    parser.add_argument("--romwbw", type=Path, default=ROOT / "guest/RomWBW/Source/Images",
                        help="source directory containing RomWBW disk image files")
    parser.add_argument("--port", help="UART0 serial device, saved at setup")
    parser.add_argument("--runner", type=Path, default=ROOT / "firmware/.pio/build/host/integration")
    parser.add_argument("--prepare-only", action="store_true", help="skip the test after setup or update")
    parser.add_argument("--upload", action="store_true", help="build, upload and verify rev6 before testing")
    parser.add_argument("--repeat", type=int, default=1, help="repeat complete successful runs")
    diagnostics = parser.add_mutually_exclusive_group()
    diagnostics.add_argument("--benchmark", action="store_true", help="run the diagnostic benchmark batch")
    diagnostics.add_argument("--timed-smoke", action="store_true", help="collect benchmark timings during smoke tests")
    diagnostics.add_argument("--apps", action="store_true", help="benchmark real-world CP/M tools from RomWBW")
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error("Specify a positive repeat count")
    if not args.volume and args.action in ("setup", "recover", "retire"):
        parser.error("Specify --volume MOUNTPOINT")
    if args.volume and args.action in ("run", "rehearse"):
        parser.error("--volume is only for setup, update, recover and retire")
    if args.action in ("setup", "rehearse") and not args.cpm2:
        parser.error("Specify --cpm2 FILE")
    if args.action == "setup" and not args.port:
        parser.error("Specify --port DEVICE for setup")
    if args.prepare_only and args.action not in ("setup", "update"):
        parser.error("--prepare-only requires setup or update")
    if args.upload and (args.prepare_only or args.action in ("rehearse", "recover", "retire")):
        parser.error("--upload requires a hardware test")
    if args.benchmark or args.timed_smoke or args.apps:
        option = "--benchmark" if args.benchmark else ("--timed-smoke" if args.timed_smoke else "--apps")
        if args.action not in ("run", "rehearse"):
            parser.error(f"{option} requires run or rehearse")
        if args.upload and not args.apps:
            parser.error(f"{option} requires an installed diagnostic build")
    args.state = args.state.resolve()
    return args


def prepare(args):
    if not args.volume:
        from rev6.update import update

        media = Journal(args.state, args.state.name)
        prior = live(args)
        floppy = args.cpm2 or Path(prior["stage"]) / "TESTS/CPMTEST.DSK"
        try:
            update(media, args.card, floppy, args.port or prior["port"])
        except BaseException:
            print("For a mounted update, use update --volume MOUNTPOINT --prepare-only "
                  "with the same guest files.", file=sys.stderr)
            raise
        save(args.state.parent / "active.json", {"profile": media.uuid})
        return

    require(shutil.which("udisksctl"), "Install udisksctl to unmount the card")
    root = args.volume.resolve(strict=True)
    uuid, device = volume(root)
    require(uuid == args.state.name, "Card changed after profile selection")
    media = Card(root, args.state, uuid)
    if args.action in ("recover", "retire"):
        media.undo(args.action == "retire")
    else:
        if args.action == "update" and "serial_backup" in (media.log["pending"] or {}):
            print("Rolling back the interrupted serial update.", flush=True)
            media.undo()
        prior = media.log["history"][-1] if media.log["history"] else {}
        require(args.action != "update" or prior, "No existing installation. Use setup first.")
        floppy = args.cpm2 or Path(prior["stage"]) / "TESTS/CPMTEST.DSK"
        profile = media.install(args.card, floppy, args.port or prior.get("port"), args.action == "update")
        save(args.state.parent / "active.json", {"profile": uuid})
        print(f"Installed {profile['marker']}. Card backup: /{profile['saved']}", flush=True)
    require(volume(root) == (uuid, device), "Volume changed before eject")
    subprocess.run(["udisksctl", "unmount", "--no-user-interaction", "-b", device], check=True)
    print(f"Verified and unmounted {uuid}. Safe to return the card to the powered-off board.", flush=True)


@contextmanager
def rehearsal(args):
    from integration.interactive import seed

    with tempfile.TemporaryDirectory(prefix="rev6-") as temp:
        base = Path(temp)
        profile = inputs(base / "card", args.card, args.cpm2, "REHEARSAL")
        image = base / "session.img"
        seed(base / "card", image)
        yield profile, image


def live(args):
    path = args.state / "media.json"
    require(path.is_file(), f"No profile in {args.state}. Prepare a test card with setup first.")
    log = json.loads(path.read_text())
    require(not log["pending"] and not log.get("retiring"), "Unfinished card operation. Use recover.")
    require(log["history"], "No installed test card")
    return log["history"][-1]


def stats(values):
    """Return arithmetic mean and min/max range for numeric samples."""
    return {"mean": mean(values), "range": [min(values), max(values)]}


def summarize_commands(samples):
    """Aggregate per-command elapsed timings across completed runs."""
    first = samples[0]
    return {
        "samples": len(samples),
        "command_seconds": {
            command: stats([sample["command_seconds"][command] for sample in samples])
            for command in first["command_seconds"]
        },
    }


def summarize_benchmarks(samples, *, per_operation=False):
    first = samples[0]
    rows = {}
    for name, row in first["benchmark"].items():
        measurements = [sample["benchmark"][name] for sample in samples]
        counts = [measurement["count"] for measurement in measurements]
        rows[name] = summary = {"unit": row["unit"],
                                "total": stats([measurement["total"] for measurement in measurements])}
        if min(counts) == max(counts):
            summary["count"] = counts[0]
        if per_operation:
            summary["count_range"] = [min(counts), max(counts)]
            means = [measurement["total"] / count for measurement, count in zip(measurements, counts) if count]
            if means:
                summary["per_operation"] = stats(means)
    return summarize_commands(samples) | {"rows": rows}


def run(args, profile, image=None):
    from rev6.apps import Apps, seed_image, stage_files, upload_stage
    from rev6.checks import Benchmark, Smoke
    from rev6.console import connect

    samples = []
    app_stage = None
    app_names = ()
    app_temp = None
    try:
        if args.apps:
            app_temp = tempfile.TemporaryDirectory(prefix="rev6-apps-")
            app_stage = Path(app_temp.name)
            app_names = stage_files(args.romwbw, app_stage)
            if image:
                seed_image(image, app_stage, app_names)
        for index in range(args.repeat):
            name = time.strftime("%Y%m%d-%H%M%S") + f"-{time.time_ns() % 1000000000:09}"
            folder = args.state / "runs" / name
            folder.mkdir(parents=True)
            print(f"Recording {folder}", flush=True)
            head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
            if args.benchmark:
                checks = Benchmark.steps
            elif args.apps:
                checks = (*Apps.steps, "cleanup")
            else:
                checks = (*(Smoke.timed_steps if args.timed_smoke else Smoke.steps), "cleanup")
            report = {"checkout_revision": head, "upload_requested": args.upload,
                      "started": name, "marker": profile["marker"], "inputs": profile["inputs"],
                      "mode": "rehearsal" if image else "UART0", "status": "failed",
                      "checks": dict.fromkeys(checks, "not run")}
            start = time.monotonic()
            try:
                with connect(args, profile, folder, image, index) as console:
                    if args.benchmark:
                        Benchmark(console, report, image).run()
                    elif args.apps:
                        if not image and index == 0:
                            print(f"Staging {len(app_names)} tool files to /TESTS/APPS", flush=True)
                            upload_stage(console, app_stage, app_names)
                        Apps(console, report, app_names,
                             cleanup_all=(index == args.repeat - 1)).run()
                    else:
                        Smoke(console, profile, report, folder, image, timed=args.timed_smoke).run()
                samples.append(report)
                report["status"] = "passed"
            except BaseException as exc:
                report["error"] = str(exc) or type(exc).__name__
                raise
            finally:
                if samples:
                    if args.benchmark or args.timed_smoke:
                        report["benchmark_summary"] = summarize_benchmarks(samples, per_operation=not args.benchmark)
                    elif samples[0].get("command_seconds"):
                        report["command_summary"] = summarize_commands(samples)
                report["seconds"] = round(time.monotonic() - start, 3)
                save(folder / "report.json", report)
                print(f"{report['mode']} {report['status']} in {report['seconds']} s", flush=True)
    finally:
        if app_temp is not None:
            app_temp.cleanup()


def select_profile(args):
    base = args.state
    if args.volume:
        root = args.volume.resolve()
        require(not base.is_relative_to(root), "Backups must be off card")
        uuid, _ = volume(root)
        require(not args.profile or args.profile == uuid, "Wrong card for selected profile")
    elif args.action == "rehearse":
        uuid = "rehearsal"
    elif args.profile:
        uuid = args.profile
    else:
        active = base / "active.json"
        require(active.is_file(), "No active profile. Prepare a card with setup first.")
        uuid = json.loads(active.read_text())["profile"]
    require(uuid and all(ch.isalnum() or ch == "-" for ch in uuid), "Invalid profile")
    return base / uuid


def main():
    args = arguments()
    args.state = select_profile(args)
    args.state.mkdir(mode=0o700, parents=True, exist_ok=True)
    with (args.state / "lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if args.action == "rehearse":
            with rehearsal(args) as (profile, image):
                run(args, profile, image)
            return
        if args.action not in ("recover", "retire") and not (args.prepare_only and args.volume):
            import serial
            require(hasattr(serial, "Serial"), "Install pyserial")
            if not args.benchmark:
                require(shutil.which("sz") and shutil.which("rz"), "Install lrzsz")
        if args.action != "run":
            prepare(args)
            if args.prepare_only or args.action in ("recover", "retire"):
                return
        run(args, live(args))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError, ImportError) as exc:
        sys.exit(f"Board test failed: {exc}")
