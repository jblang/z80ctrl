"""Replace changed guest programs on a prepared card through UART0."""

import os
from pathlib import Path
import shutil
import time

from .checks import check_clock
from .console import identify, uart
from .media import MARK, digest, parents, require, sync


def timeout(size):
    # At 115200 baud we normally see about 10 KiB/s. Allow for retries.
    return 60 + size // 4096


def rename(console, source, dest):
    """The monitor silently skips a rename if the source doesn't match."""
    src, dst = Path("/") / source, Path("/") / dest
    require(src.name in console.listing(str(src.parent)), f"Missing {src}")
    names = console.listing(str(dst.parent))
    require(dst.name not in names and dst.name + "/" not in names, f"Occupied destination {dst}")
    console.quiet(f"ren {src} {dst}")
    require(dst.name in console.listing(str(dst.parent)) and src.name not in console.listing(str(src.parent)),
            f"Failed to move {src} to {dst}")


def replace(console, media, card, floppy, port):
    current = media.log["history"][-1]
    identify(console, current["marker"])
    require(console.cwd == "/", "Start at the root monitor prompt")
    print("Checking clock", flush=True)
    check_clock(console, {})
    console.monitor("mount", b"no disk images mounted")
    console.monitor("share", b"no directories shared")
    root = console.listing()
    require("BACKUPS" not in root, "/BACKUPS is a file")
    existing = None
    if "BACKUPS/" in root:
        existing = {name.rstrip("/") for name in console.listing("/BACKUPS")}
    tx = media.stage(card, floppy, port, True, existing)
    if not tx:
        return
    saved = tx["saved"]
    print(f"Updating {', '.join(tx['install'])}. Card backup: /{saved}", flush=True)

    stage = Path(tx["stage"])
    folder = stage.parent
    sent, received = folder / "sent", folder / "received"
    sent.mkdir()
    received.mkdir()
    swaps = []
    backup = tx["serial_backup"] = {}
    size = 0
    for i, name in enumerate(tx["install"]):
        # Back up the actual contents, including guest writes to a disk image.
        original = folder / "backup" / name
        original.parent.mkdir(parents=True, exist_ok=True)
        previous = Path(current["stage"]) / name
        console.transfer(original.parent, ["/" + name], False, timeout(previous.stat().st_size))
        with original.open("rb") as file:
            os.fsync(file.fileno())
        sync(original.parent)
        backup[name] = digest(original)
        shutil.copyfile(stage / name, sent / str(i))
        size += (stage / name).stat().st_size
        swaps.extend([(name, f"{saved}/{name}"), (f"{saved}/NEW/{i}", name)])
    require(backup[MARK] == current["inputs"][MARK], "Card marker changed during backup")
    print(f"Backed up {len(backup)} files to {folder / 'backup'}", flush=True)

    # The receiver skips existing names. Stage a batch in a new directory,
    # using the same numbered slots the mounted recovery path understands.
    media.begin(tx, swaps)
    if tx["created_backups"]:
        console.quiet("mkdir /BACKUPS")
    console.quiet(f"mkdir /{saved}")
    for path in parents(tx["install"]):
        console.quiet(f"mkdir /{saved}/{path}")
    console.quiet(f"mkdir /{saved}/NEW", f"cd /{saved}/NEW")
    slots = [str(i) for i in range(len(tx["install"]))]
    print(f"Sending and verifying {size:,} bytes over ZMODEM", flush=True)
    console.transfer(sent, slots, True, timeout(size))
    require(console.listing() == set(slots), "Unexpected files in staging directory")
    console.transfer(received, slots, False, timeout(size))
    console.quiet("cd /")
    for slot, name in zip(slots, tx["install"]):
        require(digest(received / slot) == tx["inputs"][name], f"Readback mismatch for {name}")

    identify(console, current["marker"])
    media.swap(tx, lambda src, dst: rename(console, src, dst))
    identify(console, tx["marker"])
    console.quiet(f"rmdir /{saved}/NEW")
    media.finish(tx)
    print(f"Installed {tx['marker']}", flush=True)


def update(media, card, floppy, port):
    folder = media.state / "updates" / str(time.time_ns())
    folder.mkdir(parents=True)
    print(f"Recording {folder}", flush=True)
    with (folder / "uart.log").open("wb", buffering=0) as log, (folder / "events.log").open("w") as trace:
        with uart(port, log, trace, 0, media.log["history"][-1]["marker"]) as console:
            replace(console, media, card, floppy, port)
