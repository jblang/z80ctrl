"""Verify monitor output and the resulting FAT image independently."""

from .fixtures import mtools


DIRECTORIES = ("/TESTS", "/TESTS/NEST", "/EMPTY", "/KEEPONE")
FIXTURES = {
    "/SAME.TXT": b"remove the root copy\n",
    "/WIPE1.BAK": b"remove first root match\n",
    "/WIPE2.BAK": b"remove second root match\n",
    "/ROOT.IMG": bytes(range(256)) * 4,
    "/TESTS/SAME.TXT": b"keep the nested copy\n",
    "/TESTS/WIPE1.BAK": b"keep the nested match\n",
    "/TESTS/COPY.BIN": bytes(range(256)) * 3 + b"\0\xff\0",
    "/TESTS/MOVE1.TXT": b"first file to move\n",
    "/TESTS/MOVE2.TXT": b"second file to move\n",
    "/TESTS/NEST/INNER.TXT": b"nested text\n",
    "/TESTS/NEST/HIDE.BIN": b"nested binary\n",
}

EXPECTED_OUTPUT = (
    ("cd /TESTS", ""),
    ("dir", ("NEST/", "SAME.TXT", "WIPE1.BAK", "COPY.BIN", "MOVE1.TXT", "MOVE2.TXT")),
    ("dir /", ("TESTS/", "EMPTY/", "KEEPONE/", "SAME.TXT", "WIPE1.BAK", "WIPE2.BAK", "ROOT.IMG")),
    ("dir /TESTS/NEST/", ("INNER.TXT", "HIDE.BIN")),
    ("dir /*.TXT", ("SAME.TXT",)),
    ("dir /TESTS/NEST/*.TXT", ("INNER.TXT",)),
    ("copy COPY.BIN /", ""),
    ("move /TESTS/MOVE?.TXT /", ""),
    ("del /SAME.TXT", ""),
    ("del /WIPE?.BAK", ""),
    ("rmdir /EMPTY/", ""),
    ("rmdir /COPY.BIN/", "error resolving directory '/COPY.BIN/': path not found"),
    ("rmdir /", "error resolving directory '/': invalid path name"),
    ("rmdir /KEEP*/", "error resolving directory '/KEEP*/': invalid path name"),
    ("mount 4 /ROOT.IMG", ""),
    ("mount", "E: ROOT.IMG (R/W)"),
    ("unmount 4", ""),
    ("mount", "no disk images mounted"),
    ("share B /COPY.BIN", "error mounting B: '/COPY.BIN' is a file. Specify a directory."),
    ("share B /MISSING", "error mounting B:: file not found"),
    ("share", "no network drives mounted"),
)


def _check_output(transcript):
    blocks = transcript.split("\n> ") if transcript.startswith("> ") else []
    if len(blocks) != len(EXPECTED_OUTPUT):
        raise AssertionError(f"Expected {len(EXPECTED_OUTPUT)} monitor commands\n{transcript}")
    blocks[0] = blocks[0][2:]
    for block, (expected_command, expected) in zip(blocks, EXPECTED_OUTPUT):
        command, _, output = block.partition("\n")
        actual = output.strip()
        if isinstance(expected, tuple):
            names, _, count = actual.rpartition("\n")
            actual = (sorted(names.split()), count)
            expected = (sorted(expected), f"{len(expected)} item(s)")
        if command != expected_command or actual != expected:
            raise AssertionError(
                f"{expected_command!r} expected {expected!r}, got {command!r} with {actual!r}\n"
                f"Monitor transcript\n{transcript}"
            )


def run(workdir, execute):
    """Run the absolute-path scenario on a fresh mtools image."""
    image = workdir / "monitor.img"
    mtools("mformat", image, "-C", "-f", "1440", "::")
    for directory in DIRECTORIES:
        mtools("mmd", image, f"::{directory}")
    payload_file = workdir / "payload.bin"
    for path, contents in FIXTURES.items():
        payload_file.write_bytes(contents)
        mtools("mcopy", image, str(payload_file), f"::{path}")

    transcript = execute(image, "monitor", *(line for line, _ in EXPECTED_OUTPUT))
    _check_output(transcript)

    removed = ("/SAME.TXT", "/WIPE1.BAK", "/WIPE2.BAK")
    moved = ("/TESTS/MOVE1.TXT", "/TESTS/MOVE2.TXT")
    remaining = {path: data for path, data in FIXTURES.items() if path not in removed + moved}
    remaining["/COPY.BIN"] = FIXTURES["/TESTS/COPY.BIN"]
    for path in moved:
        remaining[path.removeprefix("/TESTS")] = FIXTURES[path]
    try:
        for path, expected in remaining.items():
            actual = mtools("mtype", image, f"::{path}")
            if actual != expected:
                raise AssertionError(f"{path} expected {expected!r}, got {actual!r}")
        for path in (*removed, *moved, "/EMPTY", "/TESTS/ROOT.IMG"):
            mtools("mdir", image, f"::{path}", missing=True)
        mtools("mdir", image, "::/KEEPONE/")
    except (AssertionError, RuntimeError) as error:
        raise AssertionError(f"{error}\nMonitor transcript\n{transcript}") from error
