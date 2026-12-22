"""Regression cases for AVR symbol attribution without a toolchain."""

from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import module_sizes as sizes


class ModuleSizes(unittest.TestCase):
    def test_fatfs_outside_ranking(self):
        rows = {"lib/fatfs/ff.c": (100, 5), "lib/fatfs/diskio.c": (10, 0),
                "lib/emulation/fat/fat.c": (30, 2), "src/cli.c": (20, 0)}
        with redirect_stdout(StringIO()) as output:
            sizes.print_rows(rows, 160, 7)
        ranked, excluded = output.getvalue().split("Excluded from optimization")
        self.assertNotIn("lib/fatfs/", ranked)
        self.assertLess(ranked.index("lib/emulation/fat/fat.c"), ranked.index("src/cli.c"))
        self.assertIn("lib/fatfs/ff.c", excluded)
        self.assertIn("lib/fatfs/diskio.c", excluded)
        self.assertEqual(excluded.splitlines()[-1].split(), ["160", "7", "Total"])

    def test_linked_bytes(self):
        sections = {".text": (0, 24), ".data": (256, 4), ".bss": (260, 8)}
        symbols = [
            "000004 08 T helper.constprop.3.lto_priv.4",
            "000004 08 t helper.constprop.3.lto_priv.5",
            "00000c 04 t shared",
            "000010 06 t runtime",
            "000100 04 d table.100",
            "000104 08 B buffer",
        ]
        owners = {"helper": {"lib/a.c"}, "shared": {"lib/a.c", "src/b.c"},
                  "table.100": {"src/b.c"}, "buffer": {"lib/a.c"}}
        rows = sizes.linked_sizes(sections, symbols, owners)
        # Shared aliases count once. Vectors, runtime and padding have no owner.
        self.assertEqual(rows, {"lib/a.c": (8, 8), "src/b.c": (4, 4),
                                sizes.SHARED: (4, 0), sizes.UNKNOWN: (12, 0)})

    def test_overlapping_or_oversize_symbols(self):
        for second in ("04 08 t overlap", "08 09 t past_end"):
            with self.subTest(second=second), self.assertRaises(ValueError):
                sizes.linked_sizes({".text": (0, 16)}, ["00 08 T first", second], {})

    def test_module_names(self):
        with TemporaryDirectory() as tmp:
            build = Path(tmp)
            lines = []
            for name in ("src/z80.o", "lib123/bus/z80.o", "lib456/emulation/bdos/bdos.o",
                         "lib456/emulation/bdos/cache.o"):
                obj = build / name
                obj.parent.mkdir(parents=True, exist_ok=True)
                obj.touch()
                lines.append(f"{obj}:00000000 00000010 t fn.isra.1")
            with patch.object(sizes, "tool", return_value=lines) as nm:
                self.assertEqual(sizes.definitions(build)["fn"],
                                 {"src/z80.c", "lib/bus/z80.c", "lib/emulation/bdos/bdos.c",
                                  "lib/emulation/bdos/cache.c"})
                self.assertIn(build / "lib456/emulation/bdos/cache.o", nm.call_args.args)

    def test_reject_different_firmware(self):
        with TemporaryDirectory() as tmp:
            stock = Path(tmp)
            fat = stock / "fat"
            fat.mkdir()
            (stock / "firmware.hex").write_bytes(b"abc")
            (fat / "firmware.hex").write_bytes(b"def")
            with self.assertRaisesRegex(ValueError, "HEX"):
                sizes.report(stock, fat, False)


if __name__ == "__main__":
    unittest.main()
