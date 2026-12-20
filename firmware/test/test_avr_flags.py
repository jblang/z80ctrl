"""Check Rev 6 flag selection and validation without an AVR toolchain."""

from contextlib import redirect_stdout
import csv
from io import StringIO
from pathlib import Path
import shlex
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import avr_flags


BUILD = Path("/tmp/stock build/rev6")
OUTPUT = Path("/tmp/candidate build")
MATRIX = avr_flags.candidates()


def compile_command(source):
    obj = BUILD / Path(source).with_suffix(".o").name
    return [
        "avr-gcc", "-o", str(obj), "-c", "-mmcu=atmega1284p", "-Os",
        "-mcall-prologues", "-mrelax", "-DF_CPU=20000000L", "-Ifirmware/include", source,
    ]


def link_command():
    return [
        "avr-gcc", "-o", str(BUILD / "firmware.elf"), "-mmcu=atmega1284p",
        "-Os", "-Wl,--relax", "-L" + str(BUILD), str(BUILD / "memory.o"),
    ]


class AvrFlags(unittest.TestCase):
    def test_stock_commands_validate(self):
        compile_commands = [
            compile_command(f"firmware/lib/{module}.c") for module in avr_flags.HOT_MODULES
        ]
        archive = str(BUILD / "libbus.a")
        link_and_hex = [
            link_command(),
            ["avr-objcopy", "-O", "ihex", "-R", ".eeprom",
             str(BUILD / "firmware.elf"), str(BUILD / "firmware.hex")],
        ]
        commands = [
            *compile_commands,
            ["avr-gcc-ar", "rc", archive, str(BUILD / "memory.o")],
            ["avr-gcc-ranlib", archive],
            *link_and_hex,
        ]
        log = "\n".join([*(shlex.join(command) for command in commands), "Build successful"])
        self.assertEqual(avr_flags.read_commands(log, BUILD), commands)

    def test_reject_unexpected_command_options(self):
        compile_args = compile_command("firmware/lib/bus/memory.c")
        for argument in ("-fplugin=plugin.so", "@flags", "-MF/tmp/file", "-I/tmp"):
            with self.subTest(argument=argument):
                command = [*compile_args[:-1], argument, compile_args[-1]]
                with self.assertRaisesRegex(ValueError, "Unexpected Rev 6 build command"):
                    avr_flags.read_commands(shlex.join(command), BUILD)
        self.assertFalse(avr_flags.validate_command(
            [*link_command(), "-Wl,-Map,/tmp/map"], BUILD
        ))
        self.assertFalse(avr_flags.validate_command(
            ["avr-gcc-ar", "rc", str(BUILD / "../outside.a"), str(BUILD / "memory.o")], BUILD
        ))

    def test_selective_optimization_distinguishes_module_and_monitor(self):
        selection = MATRIX["O2-bus-memory"]
        for command, level in [
            (compile_command("firmware/lib/bus/memory.c"), "-O2"),
            (compile_command("firmware/src/memory.c"), "-Os"),
            (link_command(), "-Os"),
        ]:
            with self.subTest(source=command[-1]):
                updated = avr_flags.candidate_command(command, BUILD, OUTPUT, selection, False)
                self.assertIn(level, updated)
                self.assertEqual(Path(updated[2]).parent, OUTPUT)
                self.assertIn("-Os", command)

    def test_stock_replays_local_flags_without_leaking_them_into_trials(self):
        command = compile_command("firmware/lib/bus/z80.c")
        command[command.index("-Os")] = "-O2"
        self.assertTrue(avr_flags.validate_command(command, BUILD))
        self.assertFalse(avr_flags.validate_command(command[:4] + ["-Os"] + command[4:], BUILD))
        for name, level in (("stock", "-O2"), ("Os", "-Os"), ("O2-bus-io", "-Os"),
                            ("O2-bus-io+O2-bus-z80", "-O2"), ("O3", "-O3")):
            with self.subTest(name=name):
                args = avr_flags.candidate_command(command, BUILD, OUTPUT, MATRIX[name], False)
                self.assertEqual([arg for arg in args if arg.startswith("-O")], [level])

    def test_combined_switches_and_benchmark(self):
        selection = MATRIX["no-prologues-no-relax"]
        for command in [compile_command("firmware/src/benchmark.c"), link_command()]:
            with self.subTest(source=command[-1]):
                updated = avr_flags.candidate_command(command, BUILD, OUTPUT, selection, True)
                for flag in selection.remove:
                    self.assertNotIn(flag, updated)
                self.assertEqual("-DFEAT_BENCHMARK=1" in updated, "-c" in command)

    def test_all_size_flags_on_compile_and_link(self):
        selection = MATRIX["strict-x+partition-1to1+no-loop-invariants"]
        for command in [compile_command("firmware/src/cli.c"), link_command()]:
            updated = avr_flags.candidate_command(command, BUILD, OUTPUT, selection, False)
            self.assertEqual(updated[-3:], list(avr_flags.SIZE_FLAGS.values()))

    def test_extended_screen(self):
        matrix = avr_flags.candidates(extended=True)
        self.assertEqual({name: matrix[name] for name in MATRIX}, MATRIX)
        self.assertNotIn("no-lto", MATRIX)
        compile_args = compile_command("firmware/src/cli.c")
        compile_args[4:4] = ["-flto", "-fno-fat-lto-objects"]
        for command in [compile_args, [*link_command(), "-flto", "-fuse-linker-plugin"]]:
            updated = avr_flags.candidate_command(command, BUILD, OUTPUT, matrix["no-lto"], False)
            self.assertIn("-fno-lto", updated)
            self.assertFalse(set(matrix["no-lto"].remove).intersection(updated))
            ordered = avr_flags.candidate_command(command, BUILD, OUTPUT, matrix["sort-section"], False)
            self.assertEqual("-Wl,--sort-section=name" in ordered, "-c" not in command)

    def test_local_speed_with_global_size_flags(self):
        for base in ("strict-x", "strict-x+no-loop-invariants",
                     "strict-x+partition-1to1", "strict-x+partition-1to1+no-loop-invariants"):
            candidate = MATRIX[base + "+O2-bus-io"]
            for command in (compile_command("firmware/lib/bus/io.c"),
                            compile_command("firmware/src/io.c"), link_command()):
                with self.subTest(base=base, command=command[-1]):
                    updated = avr_flags.candidate_command(command, BUILD, OUTPUT, candidate, False)
                    self.assertEqual("-O2" in updated, command[-1] == "firmware/lib/bus/io.c")
                    flags = set(avr_flags.SIZE_FLAGS.values()).intersection(updated)
                    self.assertEqual(flags, set(MATRIX[base].flags))

    def test_debugger_comparison_changes_only_bus_z80(self):
        for base in ("O2-bus-io", "strict-x+O2-bus-io", "strict-x+no-loop-invariants+O2-bus-io"):
            candidate = MATRIX[base + "+O2-bus-z80"]
            for command in (compile_command("firmware/lib/bus/io.c"),
                            compile_command("firmware/lib/bus/z80.c"),
                            compile_command("firmware/src/z80.c"), link_command()):
                with self.subTest(base=base, command=command[-1]):
                    expected = avr_flags.candidate_command(command, BUILD, OUTPUT, MATRIX[base], False)
                    if command[-1] == "firmware/lib/bus/z80.c":
                        expected[expected.index("-Os")] = "-O2"
                    updated = avr_flags.candidate_command(command, BUILD, OUTPUT, candidate, False)
                    self.assertEqual(updated, expected)

    def test_results_use_stock_deltas_and_match_duplicate_images(self):
        stock = (82314, 3867, "stock-checksum")
        candidate = (81976, 3867, "candidate-checksum")
        names = ["stock", "strict-x", "strict-x+partition-1to1"]
        with TemporaryDirectory() as temporary:
            output = Path(temporary) / "report"
            with (
                patch.object(avr_flags.subprocess, "run"),
                patch.object(avr_flags, "read_commands"),
                patch.object(avr_flags, "replay"),
                patch.object(avr_flags, "measurement", side_effect=[stock, stock, candidate, candidate]),
                redirect_stdout(StringIO()),
            ):
                avr_flags.screen(output, names, MATRIX, False, Path(temporary))
            with (output / "results.csv").open(newline="") as report:
                rows = list(csv.DictReader(report))
        self.assertEqual([row["flash_delta"] for row in rows], ["+0", "-338", "-338"])
        self.assertEqual([row["sram_delta"] for row in rows], ["+0", "+0", "+0"])
        self.assertEqual([row["duplicate_of"] for row in rows], ["", "", "strict-x"])


if __name__ == "__main__":
    unittest.main()
