"""Check the scope of a local task or the style of changes since a commit."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "docs"))
import check_style


def git(*args):
    return subprocess.check_output(["git", *args])


def names(*args):
    return {os.fsdecode(item) for item in git(*args).split(b"\0") if item}


def changes(base):
    diff = ("diff", "-z", "--name-only", "--no-renames", "--ignore-submodules=none")
    return (names(*diff, base, "--") | names(*diff, "--cached", base, "--")
            | names("ls-files", "-z", "--others", "--exclude-standard"))


def task_path(value):
    path = Path(value)
    if (path.is_absolute() or not path.parts or ".." in path.parts
            or ".git" in path.parts or any(p.is_symlink() for p in path.parents)):
        raise argparse.ArgumentTypeError(f"expected a repository-relative filename: {value}")
    return path.as_posix()


def fingerprint(name):
    """Include the index even when an unstaged edit cancels a staged one."""
    path = Path(name)
    digest = hashlib.sha256(git("--literal-pathspecs", "ls-files", "-s", "-z", "--", name))
    if path.is_symlink():
        digest.update(os.fsencode(os.readlink(path)))
    elif path.is_file():
        digest.update(str(path.stat().st_mode).encode())
        with path.open("rb") as file:
            for chunk in iter(lambda: file.read(65536), b""):
                digest.update(chunk)
    elif path.is_dir():
        digest.update(git("diff", "--submodule=diff", "HEAD", "--", name))
    return digest.hexdigest()


def lines(name):
    path = Path(name)
    if path.is_file() and not path.is_symlink():
        return path.read_text(encoding="utf-8").splitlines()
    return []


def read_scope(filename):
    state = json.loads(Path(filename).read_text(encoding="utf-8"))
    if state["root"] != os.getcwd():
        sys.exit("Run the task check from its original checkout.")
    return state


def blog_post(name):
    """Match the posts included in the blog sidebar by docs/build_pages.py."""
    path = Path(name)
    return path.parent == Path("docs/blog") and path.match("*.md") and path.name != "README.md"


def start(paths, approved, previous):
    base = git("rev-parse", "HEAD").decode().strip()
    dirty = {name: fingerprint(name) for name in changes(base)}
    carried = []
    if previous:
        state = read_scope(previous)
        if state["base"] != base or "verified" not in state:
            sys.exit("Use a successfully checked task from the same revision.")
        carried = [name for name, digest in state["verified"].items()
                   if dirty.get(name) == digest]
    for name in paths:
        if (name == "docs/developer/writing-samples.md" or blog_post(name)
                or (name in dirty and name not in carried)) and name not in approved:
            sys.exit(f"{name}: get explicit permission before editing this file")
    initial = {name: check_style.line_ids(lines(name)) for name in dirty
               if check_style.applies(name)}
    with tempfile.NamedTemporaryFile(mode="w", prefix="z80ctrl-", suffix=".json",
                                     delete=False) as file:
        json.dump(dict(root=os.getcwd(), base=base, paths=paths + approved, initial=initial,
                       dirty=dirty, carried=carried), file)
    print(file.name)


def check(base, task, approved):
    initial = {}
    if task:
        state = read_scope(task)
        base = state["base"]
        initial = state["initial"]
    changed = changes(base)
    if task:
        for name, original in state["dirty"].items():
            if name in changed and fingerprint(name) == original:
                changed.remove(name)
            else:
                changed.add(name)
        unexpected = changed.difference(state["paths"], approved)
        if unexpected:
            sys.exit("Outside task scope: " + ", ".join(sorted(unexpected)))

    tracked = names("ls-tree", "-r", "-z", "--name-only", base)
    failed = False
    for name in sorted(changed):
        if not check_style.applies(name):
            continue
        before = None
        if name in tracked and name not in initial:
            before = git("show", f"{base}:{name}").decode().splitlines()
        for number, message in check_style.errors(name, before, lines(name), initial.get(name)):
            print(f"{name}:{number}: {message}", file=sys.stderr)
            failed = True
    if task and not failed and "verified" not in state:
        # Freeze the first successful result. Never pass on permission to
        # touch user edits, even if the user approved them for this task.
        eligible = changed.difference(state["dirty"]).union(state.get("carried", []))
        state["verified"] = {name: fingerprint(name) for name in eligible
                             if Path(name).is_file() and not Path(name).is_symlink()}
        Path(task).write_text(json.dumps(state), encoding="utf-8")
    return int(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--start", nargs="+", type=task_path, metavar="PATH",
                       help="record the files needed for a task")
    group.add_argument("--task", metavar="FILE", help="check against the scope printed by --start")
    group.add_argument("--base", default="HEAD", help="check style since this commit (default HEAD)")
    parser.add_argument("--previous", metavar="FILE",
                        help="recognize unchanged work from a checked task when starting another")
    parser.add_argument("--approved", action="append", type=task_path, default=[], metavar="PATH",
                        help="exact path the user explicitly approved")
    args = parser.parse_args()
    if git("rev-parse", "--show-prefix").strip():
        parser.error("run from the repository root")
    if args.approved and not (args.start or args.task):
        parser.error("--approved requires --start or --task")
    if args.previous and not args.start:
        parser.error("--previous requires --start")
    if args.start:
        return start(args.start, args.approved, args.previous)
    return check(args.base, args.task, args.approved)


if __name__ == "__main__":
    sys.exit(main())
