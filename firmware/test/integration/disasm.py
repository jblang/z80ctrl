"""Compare the monitor's disassembly with the z80asm listing for z80ops.asm."""

from pathlib import Path
import re
import subprocess

from .fixtures import mtools


FIXTURE = Path(__file__).resolve().parents[1] / "fixtures/z80ops.asm"


def instruction(source, labels):
    """Translate the fixture's symbolic operands into the monitor's notation."""
    text = " ".join(source.lower().replace(",", ", ").split())
    text = text.replace("+ind", f"{labels['IND']:+d}")
    # JR and DJNZ measure the displacement from the end of the two-byte instruction.
    text = text.replace("$+dis", str(labels["DIS"] - 2))
    text = re.sub(r"\bnn\b", f"{labels['NN']:04x}h", text)
    text = re.sub(r"\bn\b", f"{labels['N']:02x}h", text)
    if text in ("rst 0", "rst 8"):
        return f"rst 0{text[-1]}h"
    return text


def check_listing(listing, labels, output):
    # z80asm emits a file header followed by one row per source line.
    # Each row starts with the address and bytes, then a tab and the source.
    lines = iter(output.splitlines())
    count = 0
    for number, row in enumerate(listing.splitlines()[1:], 1):
        encoded, _, source = row.partition("\t")
        address, _, data = encoded.partition(" ")
        address = int(address, 16)
        if address == labels["NN"]:
            break  # The trailing DEFS is data.
        if not data:
            continue
        source = source.partition(";")[0].strip()
        ascii_text = "".join(chr(b) if 32 <= b <= 126 else "." for b in bytes.fromhex(data))
        expected = f"{address:05x} {data:<11} {ascii_text:<4} {instruction(source, labels)}"
        actual = next(lines, None)
        if actual != expected:
            raise AssertionError(f"{FIXTURE.name}:{number}: {source}\n"
                                 f"expected {expected!r}\n     got {actual!r}")
        count += 1
    extra = next(lines, None)
    if not count:
        raise AssertionError(f"No instructions found in {FIXTURE.name}")
    if extra is not None:
        raise AssertionError(f"Unexpected monitor line after {count} instructions: {extra!r}")
    print(f"Matched {count} instructions from {FIXTURE.name}.")


def run(workdir, execute, assembler):
    binary = workdir / "z80ops.bin"
    listing = workdir / "z80ops.lst"
    symbols = workdir / "z80ops.labels"
    subprocess.run([assembler.resolve(), f"-l{listing}", f"-L{symbols}", "-o", binary, FIXTURE.name],
                   cwd=FIXTURE.parent, check=True, timeout=20)
    labels = {name: int(value, 16) for name, value in
              re.findall(r"^(\w+):\s+equ \$([0-9a-f]+)$", symbols.read_text(), re.M)}
    if not {"NN", "N", "IND", "DIS"} <= labels.keys():
        raise AssertionError(f"Missing fixture symbols in {symbols.read_text()!r}")

    image = workdir / "disasm.img"
    mtools("mformat", image, "-C", "-f", "1440", "::")
    mtools("mcopy", image, binary, "::/Z80OPS.BIN")
    command = f"disasm 0 {labels['NN'] - 1:x}"
    transcript = execute(image, "monitor", "loadbin 0 Z80OPS.BIN", command)
    header = f"> loadbin 0 Z80OPS.BIN\n> {command}\n"
    if not transcript.startswith(header):
        raise AssertionError(f"Could not load {FIXTURE.name}\n{transcript[:500]}")
    check_listing(listing.read_text(), labels, transcript[len(header):])
