"""Manifest loading, staging, license generation, and compatibility table for the SD card."""

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import sys
import tempfile
import zipfile


DEFAULT_MANIFEST = Path(__file__).with_name("sd_catalog.json")
EMPTY_HARD_DISKS = ("i.dsk", "j.dsk", "k.dsk", "l.dsk")
RETIRED_FILES = (
    "simh/128sssd.imd",
    "simh/appleiicpm.dsk",
    "simh/hd.dsk",
    "tools/z80asm.com",
    "tools/slrnk.com",
    "tools/slrib.com",
    "tools/mac.com",
    "tools/rmac.com",
    "tools/link.com",
    "tools/lib.com",
    "tools/xref.com",
    "tools/lbrext36.cfg",
    "tools/unarcu11.cfg",
    "dev/asm/hello.asm",
    "dev/asm/hello.z80",
    "dev/asm/test.z80",
    "dev/z80asm/hello.asm",
    "zsdos/readme.txt",
    "zsdos/source/readme.txt",
    "zsdos/source/zsdos.asm",
    "zsdos/source/license.txt",
    "simhboot.txt",
    "dev/z80asm/z80ctrl.asm",
    "dev/z80asm/greet.prg",
    "dev/z80asm/greet.z80",
    "dev/z80asm/args.prg",
    "dev/z80asm/args.z80",
    "dev/z80asm/cat.prg",
    "dev/z80asm/cat.z80",
    "dev/z80asm/ticks.prg",
    "dev/z80asm/ticks.z80",
    "dev/z80asm/clock.prg",
    "dev/z80asm/clock.z80",
    "dev/z80asm/iox.prg",
    "dev/z80asm/iox.z80",
    "tools/m80.com",
    "tools/l80.com",
    "tools/lib80.com",
    "tools/cref80.com",
    "tools/asm.com",
    "tools/load.com",
)
# Legacy uppercase paths removed safely on case-sensitive filesystems without
# affecting lowercase files on case-insensitive macOS/Windows volumes.
LEGACY_UPPER_FILES = (
    "AUTOEXEC.Z8C",
    "README.TXT",
    "FONT.BIN",
    "SIMHBOOT.BIN",
    "SIMHBOOT.TXT",
    "SIMH/128SSSD.IMD",
    "SIMH/APPLEIICPM.DSK",
    "SIMH/HD.DSK",
    "SIMH/APP.DSK",
    "SIMH/CPM2.DSK",
    "SIMH/CPM3.DSK",
    "SIMH/README.TXT",
    "SIMH/SIMHBOOT.TXT",
    "ZSDOS/README.TXT",
    "ZSDOS/SOURCE/README.TXT",
    "ZSDOS/SOURCE/ZSDOS.ASM",
    "ZSDOS/SOURCE/LICENSE.TXT",
    "DOCS/LICENSES.TXT",
    "DOCS/README.TXT",
    "DOCS/ZSDOS/LICENSE.TXT",
    "DOCS/ZSDOS/README.TXT",
    "DOCS/ZSDOS/ZSDOS.ASM",
    "examples/README.TXT",
    "EXAMPLES/README.TXT",
    "tests/README.TXT",
    "romwbw/README.TXT",
    "TOOLS/Z80ASM.COM",
    "TOOLS/SLRNK.COM",
    "TOOLS/SLRIB.COM",
    "TOOLS/M80.COM",
    "TOOLS/L80.COM",
    "TOOLS/LIB80.COM",
    "TOOLS/CREF80.COM",
    "TOOLS/ASM.COM",
    "TOOLS/LOAD.COM",
    "TOOLS/MAC.COM",
    "TOOLS/RMAC.COM",
    "TOOLS/LINK.COM",
    "TOOLS/LIB.COM",
    "TOOLS/XREF.COM",
    "TOOLS/LBREXT36.CFG",
    "TOOLS/UNARCU11.CFG",
    "DEV/ASM/HELLO.ASM",
    "DEV/ASM/HELLO.Z80",
    "DEV/ASM/TEST.Z80",
    "DEV/Z80ASM/HELLO.ASM",
)
HARD_DISK_SIZE = 8 * 1024 * 1024
ENVIRONMENTS = ("standalone_zsdos", "romwbw_cpm22", "romwbw_cpm3", "altairz80")
VALID_STATUSES = {"passed", "limited", "failed", "untested"}
FAT_PART = re.compile(r"^[a-z0-9$!#%&'()@^_`{}~-]{1,8}(?:\.[a-z0-9$!#%&'()@^_`{}~-]{1,3})?$")
INCLUDE_QUOTED = re.compile(rb'^([ \t]*include[ \t]+)"([^"\r\n]+)"', re.I | re.M)
TABLE_BEGIN = "<!-- BEGIN GENERATED COMPATIBILITY TABLE -->"
TABLE_END = "<!-- END GENERATED COMPATIBILITY TABLE -->"


def load_manifest(path=DEFAULT_MANIFEST):
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    if data.get("schema_version") != 1:
        raise ValueError(f"Unsupported SD catalog schema_version: {data.get('schema_version')!r}")
    if not isinstance(data.get("packages"), list):
        raise ValueError("SD catalog must contain a 'packages' list")
    return data


def validate_fat_path(relative):
    path = PurePosixPath(relative)
    if path.is_absolute() or ".." in path.parts or not path.parts:
        raise ValueError(f"Invalid SD card path: {relative!r}")
    for part in path.parts:
        if not FAT_PART.fullmatch(part):
            raise ValueError(f"Non-8.3 lowercase FAT component {part!r} in {relative!r}")


def resolve_entry_source(entry, repo_root, romwbw_root):
    has_romwbw = "romwbw" in entry
    has_repo = "repo" in entry
    if has_romwbw == has_repo:
        raise ValueError(f"File entry {entry.get('dest')!r} must specify exactly one of 'romwbw' or 'repo'")
    if has_romwbw:
        return Path(romwbw_root) / entry["romwbw"]
    return Path(repo_root) / entry["repo"]


def iter_staged_entries(manifest, repo_root, romwbw_root):
    """Yield (dest_rel, src_path, mode) for all Priority 1 packages with validation."""
    seen = {}
    for pkg in manifest["packages"]:
        if pkg.get("priority") != 1:
            continue
        for entry in pkg.get("files", ()):
            dest = entry["dest"]
            validate_fat_path(dest)
            key = dest.upper()
            if key in seen:
                raise ValueError(f"Duplicate SD card destination {dest!r} (conflicts with {seen[key]!r})")
            src = resolve_entry_source(entry, repo_root, romwbw_root)
            if not src.is_file():
                raise ValueError(f"Missing catalog source for {dest!r}: {src}")
            seen[key] = dest
            if entry.get("z80asm"):
                mode = "z80asm"
            elif entry.get("crlf"):
                mode = "crlf"
            else:
                mode = "binary"
            yield dest, src, mode


def iter_staged_files(manifest, repo_root, romwbw_root):
    """Yield (dest_rel, src_path) for all Priority 1 packages with validation."""
    for dest, src, _ in iter_staged_entries(manifest, repo_root, romwbw_root):
        yield dest, src


def iter_staged_archives(manifest, repo_root):
    """Yield (src_path, members, expected_sha256) for Priority 1 ZIP archives."""
    seen = {}
    for pkg in manifest["packages"]:
        if pkg.get("priority") != 1:
            continue
        for entry in pkg.get("files", ()):
            dest = entry["dest"]
            seen[dest.upper()] = dest
    for pkg in manifest["packages"]:
        if pkg.get("priority") != 1:
            continue
        for archive in pkg.get("archives", ()):
            src = Path(repo_root) / archive["repo"]
            if not src.is_file():
                raise ValueError(f"Missing catalog archive: {src}")
            expected_sha = archive.get("sha256")
            if expected_sha:
                actual_sha = sha256_file(src)
                if actual_sha != expected_sha:
                    raise ValueError(
                        f"SHA-256 mismatch for archive {archive['repo']!r}: "
                        f"expected {expected_sha}, got {actual_sha}"
                    )
            prefix = archive.get("dest_prefix", "").strip("/")
            flatten = bool(archive.get("flatten", False))
            skip = {name.lower() for name in archive.get("skip", ())}
            rename = {key.lower(): val for key, val in archive.get("rename", {}).items()}
            members = []
            with zipfile.ZipFile(src, "r") as zf:
                for info in zf.infolist():
                    if info.is_dir():
                        continue
                    member = info.filename
                    if member.startswith("/") or ".." in PurePosixPath(member).parts:
                        raise ValueError(f"Invalid archive member path: {member!r} in {src}")
                    lower_member = member.lower()
                    if lower_member in skip:
                        continue
                    if lower_member in rename:
                        mapped = rename[lower_member]
                    elif flatten:
                        mapped = PurePosixPath(member).name
                    else:
                        mapped = member
                    dest = f"{prefix}/{mapped}".lower() if prefix else mapped.lower()
                    validate_fat_path(dest)
                    key = dest.upper()
                    if key in seen:
                        raise ValueError(
                            f"Duplicate SD card destination {dest!r} (conflicts with {seen[key]!r})"
                        )
                    seen[key] = dest
                    members.append((dest, member))
            members.sort(key=lambda item: item[0])
            yield src, members, expected_sha


def extract_archive(archive_path, card_dir, members, expected_sha256=None):
    """Verify and extract selected ZIP members into card_dir."""
    archive_path = Path(archive_path)
    if expected_sha256:
        actual_sha = sha256_file(archive_path)
        if actual_sha != expected_sha256:
            raise ValueError(
                f"SHA-256 mismatch for archive {archive_path!r}: "
                f"expected {expected_sha256}, got {actual_sha}"
            )
    card_dir = Path(card_dir)
    with zipfile.ZipFile(archive_path, "r") as zf:
        for dest, member in members:
            out = card_dir / dest
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(zf.read(member))


def sha256_file(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def copy_with_eol(src, dest, crlf=False, unquote_include=False):
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    if crlf or unquote_include:
        raw = Path(src).read_bytes()
        if unquote_include:
            raw = INCLUDE_QUOTED.sub(rb"\1\2", raw)
        if crlf:
            raw = raw.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
        dest.write_bytes(raw)
    else:
        shutil.copyfile(src, dest)


def create_empty_hard_disk(output):
    """Atomically create an empty 8 MiB E5h-filled disk without replacing existing data."""
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        return False
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        tmp = Path(scratch) / output.name
        # CP/M marks unused directory entries with E5h.
        tmp.write_bytes(b"\xe5" * HARD_DISK_SIZE)
        tmp.replace(output)
    return True


def render_licenses(manifest):
    """Render deterministic /docs/licenses.txt covering every Priority 1 package."""
    lines = [
        "z80ctrl SD Card Distribution - Provenance and Third-Party Notices",
        "=================================================================",
        "",
        f"RomWBW submodule baseline: {manifest.get('romwbw_pin', 'unknown')}",
        "",
        "Each Priority 1 package staged from this manifest is listed below",
        "with its card location, source provenance, and license notice.",
        "",
    ]
    for pkg in manifest["packages"]:
        if pkg.get("priority") != 1:
            continue
        lines.extend([
            f"{pkg['name']} ({pkg.get('version', 'unversioned')})",
            f"  ID:         {pkg['id']}",
            f"  Location:   {pkg['dest_dir']}",
            f"  Source:     {pkg['provenance']}",
            f"  License:    {pkg['license']}",
        ])
        if pkg.get("notes"):
            lines.append(f"  Notes:      {pkg['notes']}")
        lines.append("")
    return "\n".join(lines)


def _find_primary_source(pkg, repo_root, romwbw_root):
    primary = pkg.get("primary")
    if not primary:
        return None
    for entry in pkg.get("files", ()):
        if entry["dest"] == primary:
            return resolve_entry_source(entry, repo_root, romwbw_root)
    raise ValueError(f"Primary binary {primary!r} not found in package {pkg['id']!r} files")


def evaluate_compat(manifest, repo_root, romwbw_root):
    """Match recorded compatibility results against the live SHA-256 of each primary binary."""
    rows = []
    for pkg in manifest["packages"]:
        if pkg.get("priority") != 1 or not pkg.get("primary"):
            continue
        src = _find_primary_source(pkg, repo_root, romwbw_root)
        actual_sha = sha256_file(src)
        recorded = pkg.get("compat", {})
        results = {}
        for env in ENVIRONMENTS:
            rec = recorded.get(env)
            if isinstance(rec, dict) and rec.get("sha256") == actual_sha:
                status = rec.get("status", "untested")
                if status not in VALID_STATUSES:
                    raise ValueError(f"Invalid status {status!r} in {pkg['id']}.{env}")
                results[env] = dict(rec, status=status)
            else:
                results[env] = {"status": "untested"}
        rows.append({
            "id": pkg["id"],
            "name": pkg["name"],
            "dest": pkg["primary"],
            "version": pkg.get("version", ""),
            "sha256": actual_sha,
            "notes": pkg.get("notes", ""),
            "compat": results,
        })
    return rows


def _format_cell(result, env):
    status = result.get("status", "untested")
    if status == "untested":
        return "untested"
    details = []
    if env == "altairz80" and result.get("disk"):
        details.append(result["disk"])
    if result.get("target"):
        details.append(result["target"])
    return f"{status} ({', '.join(details)})" if details else status


def render_compat_table(manifest, repo_root, romwbw_root):
    """Render the generated Markdown software compatibility table."""
    rows = evaluate_compat(manifest, repo_root, romwbw_root)
    lines = [
        "| Program | Version / Digest | Standalone ZSDOS | RomWBW CP/M 2.2 | RomWBW CP/M 3 | AltairZ80 | Notes |",
        "| --- | --- | --- | --- | --- | --- | --- |",
    ]
    for row in rows:
        label = f"`{row['dest'].upper()}`"
        ver = f"{row['version']} (`{row['sha256'][:8]}`)" if row["version"] else f"`{row['sha256'][:8]}`"
        notes = []
        for env in ENVIRONMENTS:
            setup = row["compat"][env].get("setup")
            if setup and setup not in notes:
                notes.append(setup)
        note_text = "; ".join(notes) if notes else row["notes"]
        cells = [_format_cell(row["compat"][env], env) for env in ENVIRONMENTS]
        lines.append(f"| {label} | {ver} | {' | '.join(cells)} | {note_text} |")
    return "\n".join(lines) + "\n"


def update_doc_table(doc_path, table_md):
    doc_path = Path(doc_path)
    text = doc_path.read_text(encoding="utf-8")
    begin = text.find(TABLE_BEGIN)
    end = text.find(TABLE_END)
    if begin == -1 or end == -1 or end <= begin:
        raise ValueError(f"Missing compatibility table markers in {doc_path}")
    updated = text[:begin + len(TABLE_BEGIN)] + "\n\n" + table_md + "\n" + text[end:]
    doc_path.write_text(updated, encoding="utf-8")


def check_doc_table(doc_path, table_md):
    text = Path(doc_path).read_text(encoding="utf-8")
    begin = text.find(TABLE_BEGIN)
    end = text.find(TABLE_END)
    if begin == -1 or end == -1 or end <= begin:
        raise ValueError(f"Missing compatibility table markers in {doc_path}")
    current = text[begin + len(TABLE_BEGIN):end].strip()
    expected = table_md.strip()
    return current == expected


def _exact_case_file(card_dir, rel):
    """Return Path only if every component matches its on-disk case exactly."""
    current = card_dir
    for part in PurePosixPath(rel).parts:
        try:
            entries = os.listdir(current)
        except OSError:
            return None
        if part not in entries:
            return None
        current = current / part
    return current if current.is_file() else None


def prune_inactive(card_dir, manifest):
    """Remove files from deferred packages, retired assets, and legacy uppercase copies."""
    card_dir = Path(card_dir).resolve()
    active_exact = {
        entry["dest"]
        for pkg in manifest["packages"]
        if pkg.get("priority") == 1
        for entry in pkg.get("files", ())
    }
    candidates = list(RETIRED_FILES) + list(LEGACY_UPPER_FILES)
    for pkg in manifest["packages"]:
        for entry in pkg.get("files", ()):
            dest = entry["dest"]
            upper = dest.upper()
            if upper != dest and upper not in active_exact:
                candidates.append(upper)
            if pkg.get("priority") != 1 and dest not in active_exact:
                candidates.append(dest)
    seen = set()
    removed = []
    dirs = set()
    for rel in candidates:
        if rel in seen:
            continue
        seen.add(rel)
        path = _exact_case_file(card_dir, rel)
        if path is not None:
            path.unlink()
            removed.append(path)
            parent = path.parent
            while parent != card_dir and card_dir in parent.parents:
                dirs.add(parent)
                parent = parent.parent
    for directory in sorted(dirs, key=lambda p: len(p.parts), reverse=True):
        try:
            directory.rmdir()
        except OSError:
            pass
    return removed


def stage_card(card_dir, repo_root, romwbw_root, manifest=None, generated_disks=True):
    """Stage all Priority 1 catalog files, docs/licenses.txt, and empty simh hard disks."""
    card_dir = Path(card_dir)
    if manifest is None:
        manifest = load_manifest()
    prune_inactive(card_dir, manifest)
    staged = []
    for dest, src, mode in iter_staged_entries(manifest, repo_root, romwbw_root):
        out = card_dir / dest
        copy_with_eol(src, out, crlf=mode in ("crlf", "z80asm"), unquote_include=(mode == "z80asm"))
        staged.append(out)
    for src, members, expected_sha in iter_staged_archives(manifest, repo_root):
        extract_archive(src, card_dir, members, expected_sha)
        staged.extend(card_dir / dest for dest, _ in members)
    licenses = card_dir / "docs/licenses.txt"
    licenses.parent.mkdir(parents=True, exist_ok=True)
    licenses.write_text(render_licenses(manifest), encoding="utf-8")
    staged.append(licenses)
    if generated_disks:
        for disk in EMPTY_HARD_DISKS:
            out = card_dir / "simh" / disk
            create_empty_hard_disk(out)
            staged.append(out)
    return staged


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--romwbw-root", type=Path)
    parser.add_argument("--stage", type=Path, help="stage Priority 1 catalog files into DIR")
    parser.add_argument("--no-disks", action="store_true", help="skip generating empty SIMH I-L.DSK")
    parser.add_argument("--licenses", type=Path, help="write generated LICENSES.TXT to PATH")
    parser.add_argument("--compat-table", action="store_true", help="print generated compatibility table")
    parser.add_argument("--update-doc", type=Path, help="update compatibility table block in PATH")
    parser.add_argument("--check-doc", type=Path, help="verify compatibility table block in PATH")
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    romwbw_root = (args.romwbw_root or (repo_root / "guest/RomWBW")).resolve()
    manifest = load_manifest(args.manifest)

    if args.stage:
        staged = stage_card(args.stage, repo_root, romwbw_root, manifest, generated_disks=not args.no_disks)
        print(f"Staged {len(staged)} catalog outputs into {args.stage}")
    if args.licenses:
        args.licenses.parent.mkdir(parents=True, exist_ok=True)
        args.licenses.write_text(render_licenses(manifest), encoding="utf-8")
    if args.compat_table or args.update_doc or args.check_doc:
        table = render_compat_table(manifest, repo_root, romwbw_root)
        if args.compat_table:
            sys.stdout.write(table)
        if args.update_doc:
            update_doc_table(args.update_doc, table)
            print(f"Updated compatibility table in {args.update_doc}")
        if args.check_doc and not check_doc_table(args.check_doc, table):
            print(f"Compatibility table out of date in {args.check_doc}", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
