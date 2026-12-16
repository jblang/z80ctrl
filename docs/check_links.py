#!/usr/bin/env python3
"""Check relative Markdown links, images, and GitHub-style heading fragments."""

import re
import subprocess
import sys
import unicodedata
from collections import Counter
from functools import lru_cache
from pathlib import Path
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})(.*)")
LINK = re.compile(r"(?<!\\)\]\(\s*(?:<([^>\n]+)>|((?:[^\s()]|\([^\s()]*\))*))")
REFERENCE = re.compile(r"^ {0,3}\[[^\]]+\]:\s*(?:<([^>]+)>|(\S+))")
REFERENCE_LABEL = re.compile(r"^ {0,3}\[[^\]]+\]:[ \t]*$")
HEADING = re.compile(r"^ {0,3}#{1,6}\s+(.+?)\s*#*\s*$")
EXPLICIT_ANCHOR = re.compile(r'<a\s+[^>]*(?:id|name)=["\']([^"\']+)["\']')


def prose(path):
    return prose_lines(path.read_text(encoding="utf-8").splitlines())


def prose_lines(lines):
    """Yield numbered lines outside fenced and indented code blocks."""
    fence = ""
    for number, line in enumerate(lines, 1):
        marker = FENCE.match(line)
        if fence:
            if (marker and marker[1].startswith(fence)
                    and not marker[2].strip()):
                fence = ""
        elif marker:
            fence = marker[1]
        elif not line.startswith(("    ", "\t")):
            yield number, line


def destinations(lines):
    """Yield each Markdown destination's line number and column range."""
    label = ""
    label_line = 0
    for number, line in prose_lines(lines):
        if REFERENCE_LABEL.fullmatch(line):
            label, label_line = line, number
            continue
        prefix = label if number == label_line + 1 else ""
        label = ""
        reference = REFERENCE.match(prefix + line)
        matches = [reference] if reference else LINK.finditer(line)
        for match in matches:
            start, end = match.span(1 if match[1] is not None else 2)
            if start != end:
                yield number, start - len(prefix), end - len(prefix)


def slug(heading):
    heading = re.sub(r"!?\[([^\]]+)\]\([^)]*\)", r"\1", heading)
    heading = re.sub(r"<[^>]*>|[`*]", "", heading)
    return "".join(
        "-" if c == " " else c
        for c in heading.lower()
        if c in " -_" or unicodedata.category(c)[0] in "LMN"
    )


@lru_cache(maxsize=None)
def anchors(path):
    result = set()
    counts = Counter()
    previous = ""
    for _, line in prose(path):
        result.update(EXPLICIT_ANCHOR.findall(line))
        heading = HEADING.match(line)
        title = heading[1] if heading else ""
        if not title and previous.strip() and re.fullmatch(r" {0,3}(=+|-+) *", line):
            title = previous.strip()
        if title:
            base = slug(title)
            name = base
            while name in result:
                counts[base] += 1
                name = f"{base}-{counts[base]}"
            result.add(name)
        previous = line
    return result


def check(path, link):
    """Validate a single destination. External links are checked separately."""
    target = urlsplit(link)
    if target.scheme or target.netloc:
        return None
    local = unquote(target.path)
    destination = (path.parent / local).resolve() if local else path
    if not destination.exists():
        return "missing target"
    if target.fragment and destination.is_dir():
        destination /= "README.md"
    if target.fragment and destination.suffix.lower() == ".md":
        if not destination.is_file() or unquote(target.fragment) not in anchors(destination):
            return "missing heading or anchor"
    return None


def main():
    names = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard",
         "--", "*.md", "README", "*/README"],
        cwd=ROOT,
        text=True,
    ).split("\0")
    failures = 0
    for name in sorted(set(filter(None, names))):
        path = ROOT / name
        if not path.is_file():
            continue
        lines = path.read_text(encoding="utf-8").splitlines()
        for number, start, end in destinations(lines):
            link = lines[number - 1][start:end]
            if error := check(path, link):
                print(f"{name}:{number}: {error}: {link}", file=sys.stderr)
                failures += 1
    if failures:
        return 1
    print("Relative Markdown links, images, and heading fragments passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
