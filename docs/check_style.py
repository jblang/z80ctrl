"""Mechanical checks from the documentation and coding style guides."""

from difflib import SequenceMatcher
import hashlib
import re

from check_links import LINK, REFERENCE, REFERENCE_LABEL, prose_lines


def guide_errors(lines, changed):
    definitions = None
    for number, line in prose_lines(lines):
        if not line.strip():
            continue
        if number > 1 and REFERENCE_LABEL.fullmatch(lines[number - 2]):
            continue
        if REFERENCE.match(line) or REFERENCE_LABEL.fullmatch(line):
            if definitions is None or number in changed:
                definitions = number
            continue
        if definitions and (number in changed or definitions in changed):
            yield number, "keep link definitions at the end of the guide"
            definitions = None
        if number not in changed or line.lstrip().startswith("|"):
            continue
        if len(line.expandtabs()) > 79 and not re.search(r"`[^`]{77,}`|https?://\S{70,}", line):
            yield number, "wrap guide prose and lists at 79 columns"
        if LINK.search(re.sub(r"`[^`]+`", "", line)):
            yield number, "use a reference-style link and put its definition at the end"


def assembly_errors(lines, changed, upstream):
    opening = None
    for number, line in enumerate(lines, 1):
        if number in changed and re.match(r"^ *\t", line):
            yield number, "indent assembly with spaces"
        fence = re.fullmatch(r"\s*; (BEGIN|END) z80ctrl: (.+?)\s*", line)
        if not fence:
            if upstream and number in changed and not opening and line.strip():
                yield number, "mark local adaptations with named z80ctrl fences"
            continue
        purpose = re.sub(r" +-+$", "", fence[2])
        if fence[1] == "BEGIN" and not opening:
            opening = number, purpose
        elif fence[1] == "END" and opening and opening[1] == purpose:
            opening = None
        else:
            yield number, "match BEGIN and END z80ctrl fences by purpose"
    if opening:
        yield opening[0], f"missing END z80ctrl fence for {opening[1]}"


def line_ids(lines):
    """Compare pre-existing edits without saving a copy of the user's text."""
    return [hashlib.sha256(line.encode()).hexdigest() for line in lines]


def errors(name, before, after, initial=None):
    old, new = (before or [], after) if initial is None else (initial, line_ids(after))
    changed = set()
    for op, _, _, start, end in SequenceMatcher(None, old, new, autojunk=False).get_opcodes():
        if op != "equal":
            changed.update(range(start + 1, end + 1))

    if name.endswith(".asm"):
        yield from assembly_errors(after, changed, name == "guest/zsdos.asm")
    elif name == "firmware/src/cli_commands.h":
        command = re.compile(r'^CMD\("([^"]+)",.*?,\s*"([^"]*)",\s*(\w+)\)')
        primary = {row[3] for line in after if (row := command.match(line))
                   and row[3] == "cli_" + row[1]}
        for number in sorted(changed):
            row = command.match(after[number - 1])
            if row and row[3] not in primary:
                yield number, f"name the primary command handler cli_{row[1]}"
    else:
        yield from guide_errors(after, changed)


def applies(name):
    return (name.endswith(".asm") or name == "firmware/src/cli_commands.h"
            or name in {"README.md", "docs/README.md", "docs/overview.md"}
            or (name.startswith(("docs/guides/", "docs/hardware/")) and name.endswith(".md")))
