"""Prepare a dedicated test card. The live runner never mounts or edits a host volume."""

from array import array
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time


WORK = "TESTS/WORK"
MARK = WORK + "/MARK.TXT"
DATA = WORK + "/DATA.BIN"
SIZE = 130 * 128
BOOT = "AUTOEXEC.Z8C"
SCRATCH = ("_BDOSTST", "_Z8CTST")
PROGRAMS = ("ZSDOS.BIN", "SIMHBOOT.BIN", "ROMWBW/ROMWBW.ROM", "ROMWBW/HD0.IMG",
            "EXAMPLES/GREET.PRG", "TESTS/ACIATEST.PRG", "TESTS/Z8CTEST.PRG",
            "TESTS/BDOSTEST.COM", "TESTS/CPMTEST.COM")


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def test_data():
    return bytes((37 * i + i // 256) & 255 for i in range(SIZE))


def save(path, obj):
    """Commit a host journal before the next card mutation."""
    tmp = path.with_suffix(".tmp")
    with tmp.open("w") as f:
        json.dump(obj, f, indent=2, sort_keys=True)
        f.flush()
        os.fsync(f.fileno())
    tmp.replace(path)
    sync(path.parent)


def sync(directory):
    fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def volume(root):
    """Only accept a single, explicitly named removable FAT32 mount on Linux."""
    info = subprocess.check_output(
        ["lsblk", "-Jpo", "NAME,RM,FSTYPE,FSVER,UUID,MOUNTPOINTS"], text=True)

    def devices(items):
        for item in items:
            yield item
            yield from devices(item.get("children", []))

    entries = list(devices(json.loads(info)["blockdevices"]))
    found = [d for d in entries if str(root) in d["mountpoints"]]
    require(len(found) == 1 and root.is_mount() and root != Path("/"),
            f"Expected a removable mount point at {root}")
    disk = found[0]
    require(disk["rm"] and disk["fstype"] == "vfat" and disk["fsver"] == "FAT32"
            and disk["uuid"] and disk["mountpoints"] == [str(root)]
            and sum(x["uuid"] == disk["uuid"] for x in entries) == 1,
            "Expected a uniquely identified removable FAT32 volume")
    return disk["uuid"], disk["name"]


def tree(root):
    """Walk every entry and propagate any errors reading a directory."""
    for p in sorted(root.iterdir()):
        require(not p.is_symlink() and (p.is_file() or p.is_dir() and not p.is_mount()),
                f"Unexpected link, special file or nested mount at {p}")
        yield p
        if p.is_dir():
            yield from tree(p)


def attributes(path):
    # Linux FAT_IOCTL_GET_ATTRIBUTES includes hidden, system and read-only flags.
    attr = array("I", [0])
    fd = os.open(path, os.O_RDONLY)
    try:
        fcntl.ioctl(fd, 0x80047210, attr)
        return attr[0]
    finally:
        os.close(fd)


def inventory(root, fat=False):
    result = {}
    for path in tree(root):
        st = path.stat()
        entry = {"mtime": st.st_mtime_ns, "mode": st.st_mode}
        if fat:
            entry["fat"] = attributes(path)
        if path.is_file():
            entry.update(size=st.st_size, sha256=digest(path))
        result[str(path.relative_to(root))] = entry
    return result


def hashes(entries):
    return {name: value.get("sha256") for name, value in entries.items()}


def contents(path, name):
    """Hash one file or directory under the spelling used in the journal."""
    require(not path.is_symlink(), f"Unexpected link at {path}")
    if path.is_file():
        return {name: digest(path)}
    require(path.is_dir() and not path.is_mount(), f"Missing or invalid directory {path}")
    return {name: None, **{f"{name}/{p}": h for p, h in hashes(inventory(path)).items()}}


def snapshot(root, dest, fat):
    """Finish and independently read back a full backup before touching the card."""
    print(f"Backing up {root} to {dest}", flush=True)
    before = inventory(root, fat)
    require(shutil.disk_usage(dest.parent).free > sum(x.get("size", 0) for x in before.values()),
            "Insufficient backup space")
    dest.mkdir()
    for name, info in before.items():
        out = dest / name
        if "sha256" in info:
            shutil.copy2(root / name, out)
            with out.open("rb") as stream:
                os.fsync(stream.fileno())
        else:
            out.mkdir()
    require(hashes(inventory(dest)) == hashes(before) and inventory(root, fat) == before,
            "Backup mismatch or card changed during backup")
    save(dest.parent / "manifest.json", before)
    print(f"Verified {sum('size' in e for e in before.values())} files", flush=True)
    return before


def inputs(stage, card, floppy, card_id):
    """Build a private set of 8.3 files. Never run guests against the supplied images."""
    stage.mkdir()
    for name in PROGRAMS:
        src = card.joinpath(*name.lower().split("/"))
        if not src.is_file():
            src = card / name
        require(src.is_file() and src.stat().st_size, f"Missing guest file {src}")
        (stage / name).parent.mkdir(exist_ok=True)
        shutil.copyfile(src, stage / name)
    require((stage / "SIMHBOOT.BIN").stat().st_size == 256, "Invalid SIMH bootstrap")
    require(floppy.stat().st_size >= 32 * 137 and floppy.stat().st_size % (32 * 137) == 0,
            "Expected a complete AltairZ80 cpm2.dsk")
    for name in ("CPMTEST.DSK", "SECOND.DSK"):
        shutil.copyfile(floppy, stage / "TESTS" / name)
    (stage / "TESTS/BLKTEST.IMG").write_bytes(bytes(512) + bytes(range(256)) + bytes(range(255, -1, -1)))
    (stage / WORK).mkdir()
    (stage / DATA).write_bytes(test_data())
    (stage / BOOT).write_bytes(b"type /TESTS/WORK/MARK.TXT\r\n")
    files = hashes(inventory(stage))
    version = hashlib.sha256(json.dumps(files, sort_keys=True).encode()).hexdigest()[:12]
    marker = f"REV6 {card_id} {version}"
    (stage / MARK).write_bytes(marker.encode() + b"\r\n")
    files[MARK] = digest(stage / MARK)
    return {"marker": marker, "inputs": files, "stage": str(stage)}


def move(src, dst):
    require(src.exists() and not dst.exists(), f"Unsafe move {src} to {dst}")
    src.rename(dst)
    sync(dst.parent)
    sync(src.parent)


def originals(root, names):
    """Keep the original spelling for rollback and reject FAT short aliases."""
    for name in names:
        path = root / name
        if path.exists():
            matches = [p for p in path.parent.iterdir() if p.name.casefold() == path.name.casefold()]
            require(len(matches) == 1, f"FAT short-name collision at {name}")
            yield str(matches[0].relative_to(root))


def backup_name(entries):
    """Allocate an 8.3 name after the last backup on either the card or the host."""
    today = time.strftime("%Y%m%d")
    used = [int(name[9:]) for name in entries if name.startswith(today + ".")
            and len(name) == 12 and name[9:].isdecimal()]
    number = max(used, default=0) + 1
    require(number <= 999, "All backup numbers for today are in use")
    return f"BACKUPS/{today}.{number:03}"


def parents(names):
    """Return the directories needed to preserve relative paths in a backup."""
    return sorted({str(d) for name in names for d in Path(name).parents if d != Path(".")})


def displaced(tx):
    """Return the moves that save originals, excluding the installation of replacements."""
    return [(src, dst) for src, dst in tx["swaps"] if dst.startswith(tx["saved"] + "/")]


class Journal:
    """Keep the same reversible moves for mounted and serial updates."""

    def __init__(self, state, uuid):
        self.state = state
        self.uuid = uuid
        self.journal = state / "media.json"
        self.log = json.loads(self.journal.read_text()) if self.journal.exists() else {
            "uuid": uuid, "history": [], "pending": None}
        require(self.log["uuid"] == uuid, "Wrong card for this profile")

    def commit(self):
        save(self.journal, self.log)

    def backup(self, existing):
        folder = self.state / "BACKUPS"
        folder.mkdir(exist_ok=True)
        used = {p.name for p in folder.iterdir()} | (existing or set())
        saved = backup_name(used)
        (self.state / saved).mkdir()
        return saved

    def stage(self, card, floppy, port, update, existing):
        history = self.log["history"]
        require(not self.log["pending"] and not self.log.get("retiring"),
                "Interrupted transfer. Use recover first.")
        require(bool(history) == update, "Use update for an existing card or setup for a new one")
        saved = self.backup(existing)
        output = self.state / saved
        info = inputs(output / "inputs", card, floppy, self.uuid)
        if update:
            current = history[-1]
            require(info["inputs"]["TESTS/CPMTEST.DSK"] == current["inputs"]["TESTS/CPMTEST.DSK"],
                    "Updates must use the installed SIMH source")
            install = [n for n in PROGRAMS if info["inputs"][n] != current["inputs"][n]]
            if not install:
                shutil.rmtree(output)
                print("All guest programs already match.")
                return None
            install.append(MARK)
        else:
            install = [BOOT, "TESTS", "EXAMPLES", "ROMWBW", "SIMHBOOT.BIN", "ZSDOS.BIN"]
        return dict(info, saved=saved, created_backups=existing is None, port=port,
                    done=0, install=install)

    def begin(self, tx, swaps):
        tx["swaps"] = swaps
        self.log["pending"] = tx
        self.commit()

    def swap(self, tx, rename):
        for i, (src, dest) in enumerate(tx["swaps"]):
            tx["done"] = i + 1
            self.commit()
            rename(src, dest)

    def finish(self, tx):
        self.log["history"].append(tx)
        self.log["pending"] = None
        self.commit()


class Card(Journal):
    """Prepare or restore a mounted card, including interrupted serial updates."""

    def __init__(self, root, state, uuid, fat=True):
        require(not state.is_relative_to(root) and not root.is_relative_to(state),
                "Keep test data and backups outside the card")
        super().__init__(state, uuid)
        self.root = root
        self.fat = fat

    def backups(self):
        folder = self.root / "BACKUPS"
        if folder.exists():
            require(folder.is_dir() and not folder.is_symlink() and not folder.is_mount(),
                    "Expected a BACKUPS directory on the card")
            return {p.name for p in folder.iterdir()}
        return None

    def install(self, card, floppy, port, update=False):
        tx = self.stage(card, floppy, port, update, self.backups())
        if update:
            current = self.log["history"][-1]
            require((self.root / MARK).read_text().strip() == current["marker"], "Wrong card marker")
            if not tx:
                return current
        else:
            require(not (self.root / MARK).exists(), "Card already has a test marker")
        saved = tx["saved"]
        holder = self.root / saved
        require(not holder.exists(), "Backup directory already exists")
        stage = Path(tx["stage"])
        install = tx["install"]
        names = install if update else [*install, *SCRATCH]
        required = sum(p.stat().st_size for p in tree(stage) if p.is_file() and
                       (not update or str(p.relative_to(stage)) in install))
        require(shutil.disk_usage(self.root).free > required + 1024 * 1024, "Insufficient card space")
        snapshot(self.root, stage.parent / "backup", self.fat)
        if self.fat:
            require(volume(self.root)[0] == self.uuid, "Card changed during setup")
        # Save the startup script first and install it last.
        swaps = [(n, f"{saved}/{n}") for n in originals(self.root, names)]
        order = range(len(install))
        swaps.extend((f"{saved}/NEW/{i}", install[i]) for i in (order if update else reversed(order)))
        self.begin(tx, swaps)
        holder.mkdir(parents=True)
        for name in parents(install):
            (holder / name).mkdir()
        new = holder / "NEW"
        new.mkdir()
        for i, name in enumerate(install):
            src, dst = stage / name, new / str(i)
            if src.is_dir():
                shutil.copytree(src, dst)
                require(hashes(inventory(src)) == hashes(inventory(dst)), f"Copy failed for {name}")
            else:
                shutil.copyfile(src, dst)
                require(digest(dst) == digest(src), f"Copy failed for {name}")
        sync(new)
        self.swap(tx, lambda src, dst: move(self.root / src, self.root / dst))
        for name, expected in tx["inputs"].items():
            if expected and (not update or name in install):
                require(digest(self.root / name) == expected, f"Readback failed for {name}")
        new.rmdir()
        self.finish(tx)
        return tx

    def check_originals(self, tx):
        """Verify just the paths displaced by this transaction, wherever a rename left them."""
        expected = tx.get("serial_backup")
        if expected is None:
            manifest = Path(tx["stage"]).parent / "manifest.json"
            expected = hashes(json.loads(manifest.read_text()))
        for name, dst in displaced(tx):
            saved = self.root / dst
            path = saved if saved.exists() else self.root / name
            original = {p: h for p, h in expected.items() if p == name or p.startswith(name + "/")}
            require(contents(path, name) == original, f"Missing or modified original {name}")

    def check_replacements(self, tx, holder):
        # Once renames begin, keep the expected hashes in the journal
        # through cleanup, even when every rename has been reversed.
        if tx["done"]:
            tx.setdefault("discard", tx["inputs"])
        expected = tx.get("discard", tx["inputs"])
        for i, name in enumerate(tx["install"]):
            slot = holder / "NEW" / str(i)
            if slot.exists():
                path = slot
            elif tx["done"]:
                path = self.root / name
            else:
                continue  # Never copied or already removed during cleanup.
            for entry, value in contents(path, name).items():
                if entry in expected and value == expected[entry]:
                    continue
                require("discard" not in tx, f"Unexpected replacement {entry} at {path}")
                # Before the first rename a failed transfer may have left
                # partial files. Preserve them before retrying with a reader.
                dest = self.state / self.backup(self.backups())
                snapshot(holder, dest / "backup", self.fat)
                if self.fat:
                    require(volume(self.root)[0] == self.uuid, "Card changed during backup")
                return

    def undo(self, retire=False):
        """Resume rollback after a power loss, without clobbering an occupied name."""
        history = self.log["history"]
        if retire:
            require(not self.log["pending"] and not self.log.get("retiring"),
                    "Interrupted transfer. Use recover first.")
            require(history, "No installation to retire")
            require((self.root / MARK).read_text().strip() == history[-1]["marker"], "Wrong card marker")
            for tx in history:
                for _, dst in displaced(tx):
                    require((self.root / dst).exists(), f"Missing backup /{dst}")
            dest = self.state / self.backup(self.backups())
            backup = snapshot(self.root, dest / "backup", self.fat)
            if self.fat:
                require(volume(self.root)[0] == self.uuid, "Card changed during backup")
            # Guests can change the test disks between updates. Work backwards
            # from the final snapshot to identify each version we can remove.
            current = {p.casefold(): h for p, h in hashes(backup).items()}
            for tx in reversed(history):
                tx["discard"] = {p: current[p.casefold()] for p in tx["inputs"] if p.casefold() in current}
                for name, dst in displaced(tx):
                    current[name.casefold()] = current[dst.casefold()]
            self.log["retiring"] = True
        require(self.log["pending"] or self.log.get("retiring"), "No interrupted transfer")
        while self.log["pending"] or self.log.get("retiring") and history:
            if not self.log["pending"]:
                self.log["pending"] = history.pop()
                self.commit()
            tx = self.log["pending"]
            holder = self.root / tx["saved"]
            self.check_originals(tx)
            self.check_replacements(tx, holder)
            if tx["done"]:
                require(holder.is_dir(), f"Missing backup {holder}")
                (holder / "NEW").mkdir(exist_ok=True)
            while tx["done"]:
                src, dest = tx["swaps"][tx["done"] - 1]
                left, right = self.root / src, self.root / dest
                if right.exists():
                    move(right, left)
                else:
                    require(left.exists(), f"Missing both sides of {src} -> {dest}")
                tx["done"] -= 1
                self.commit()
            self.check_originals(tx)
            if holder.exists():
                # Never recursively erase a directory containing unplanned files.
                allowed = {"NEW", *parents(tx["install"])}
                if "created_backups" not in tx:
                    allowed.add("OLD")
                for i, name in enumerate(tx["install"]):
                    allowed.add(f"NEW/{i}")
                    for path in tx["inputs"]:
                        if path.startswith(name + "/"):
                            allowed.add(f"NEW/{i}/" + path[len(name) + 1:])
                paths = list(tree(holder))
                require(all(str(p.relative_to(holder)) in allowed for p in paths),
                        f"Unexpected files in {holder}. Keep the backup for inspection.")
                for p in reversed(paths):
                    if p.is_dir():
                        p.rmdir()
                    else:
                        p.unlink()
                holder.rmdir()
            if tx.get("created_backups") and holder.parent.is_dir() and not any(holder.parent.iterdir()):
                holder.parent.rmdir()
            self.log["pending"] = None
            self.commit()
        self.log.pop("retiring", None)
        self.commit()
