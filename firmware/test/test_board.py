"""Regression checks for the Rev 6 runner. No serial device or mounted card required."""

from contextlib import redirect_stderr, redirect_stdout
from datetime import datetime, timedelta
from io import BytesIO, StringIO
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import MagicMock, Mock, call, patch

from rev6 import media, update
from integration.guests import ACIATEST, BDOSTEST, Z8CTEST
from rev6.apps import APP_DIR, CBENCH_CRC, HITECHC_COMMANDS, M80_COMMANDS, OUTPUT_FILES, Z80ASM_COMMANDS, Apps
from rev6.checks import (BDOS_BENCH_ROWS, BINARY_OUTPUTS, BOARD_BENCH_ROWS, GREET, GUEST_BENCH_ROWS,
                         MICRO_BENCH_ROWS, OUTPUTS, STANDALONE_TOOLS, Benchmark, Smoke, benchmark_rows,
                         check_clock, check_hex, record_rows)
from rev6.console import Console, MONITOR, connect, identify, uart
from rev6.simh import SimhWorkload, available as simh_available
from run_board import arguments, main, run, select_profile, summarize_benchmarks


class CardConsole:
    """Run the updater's file commands on a disposable directory."""

    def __init__(self, root):
        self.root = root
        self.cwd = "/"

    def path(self, name):
        return self.root / str(Path(self.cwd) / name).lstrip("/")

    def monitor(self, line, expected=None):
        if line == "type /" + media.MARK:
            return self.path("/" + media.MARK).read_bytes()
        if line in ("mount", "share"):
            return expected
        raise AssertionError(line)

    def listing(self, path=""):
        return {p.name + ("/" if p.is_dir() else "") for p in self.path(path).iterdir()}

    def quiet(self, *lines):
        for line in lines:
            cmd, name, *rest = line.split()
            path = self.path(name)
            if cmd == "mkdir":
                path.mkdir()
            elif cmd == "rmdir":
                path.rmdir()
            elif cmd == "cd" and path.is_dir():
                self.cwd = name
            elif cmd == "ren":
                media.move(path, self.path(rest[0]))
            else:
                raise AssertionError(line)

    def transfer(self, folder, names, upload, timeout):
        for name in names:
            host = folder / Path(name).name
            source, dest = (host, self.path(name)) if upload else (self.path(name), host)
            if dest.exists():
                raise AssertionError(f"Transfer to occupied name {dest}")
            shutil.copyfile(source, dest)


class CardTests(unittest.TestCase):
    def setUp(self):
        self.enterContext(redirect_stdout(StringIO()))
        self.clock = self.enterContext(patch("rev6.update.check_clock"))
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        base = Path(directory.name)
        self.root = base / "volume"
        self.state = base / "ABCD-1234"
        self.source = base / "package"
        self.floppy = base / "cpm2.dsk"
        self.floppy.write_bytes(bytes(32 * 137))
        for d in (self.root, self.state, self.source):
            d.mkdir()
        for name in media.PROGRAMS:
            path = self.source / name
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(bytes(256))
        for name in ("ROMWBW/HD0.IMG", "TESTS/OLD.COM", "EXAMPLES/GREET.PRG",
                     "AUTOEXEC.Z8C", "_BDOSTST/MINE.TXT", "long file name", ".private"):
            path = self.root / name
            path.parent.mkdir(exist_ok=True)
            path.write_bytes(os.urandom(120))
        (self.root / "EMPTY").mkdir()
        self.original = media.hashes(media.inventory(self.root))

    def card(self):
        return media.Card(self.root, self.state, "ABCD-1234", fat=False)

    def install(self, update=False):
        return self.card().install(self.source, self.floppy, "/dev/test", update)

    def verify(self):
        self.assertEqual(self.original, media.hashes(media.inventory(self.root)))

    def serial_update(self, console):
        update.replace(console, self.card(), self.source, self.floppy, "/dev/test")

    @patch("rev6.media.time.strftime", return_value="20261216")
    def test_dated_backups(self, date):
        old = self.root / "BACKUPS/20261216.007"
        old.mkdir(parents=True)
        (old / "KEEP").write_bytes(b"other backup")
        self.original = media.hashes(media.inventory(self.root))
        first = self.install()
        self.assertEqual(first["saved"], "BACKUPS/20261216.008")
        path = self.root / first["saved"]
        self.assertEqual(media.digest(path / "TESTS/OLD.COM"), self.original["TESTS/OLD.COM"])
        self.assertFalse((path / "NEW").exists())
        (self.source / "ZSDOS.BIN").write_bytes(b"replacement")
        self.assertEqual(self.install(True)["saved"], "BACKUPS/20261216.009")
        date.return_value = "20261217"
        self.assertEqual(media.backup_name({"20261216.999"}), "BACKUPS/20261217.001")
        with self.assertRaisesRegex(RuntimeError, "numbers"):
            media.backup_name({"20261217.999"})
        self.card().undo(retire=True)
        self.verify()

    def test_serial_update_preserves_unrelated_files_and_retires(self):
        setup = self.install()
        console = CardConsole(self.root)
        disk = self.root / "ROMWBW/HD0.IMG"
        disk.write_bytes(b"guest data")
        name = "EXAMPLES/GREET.PRG"
        (self.source / name).write_bytes(b"replacement")
        self.serial_update(console)
        tx = self.card().log["history"][-1]
        self.assertEqual(tx["install"], [name, media.MARK])
        self.assertEqual(tx["saved"][-4:], ".002")
        self.assertEqual(self.state / tx["saved"] / "inputs", Path(tx["stage"]))
        for path in (self.root / tx["saved"], self.state / tx["saved"] / "backup"):
            self.assertEqual(media.digest(path / name), setup["inputs"][name])
            self.assertEqual((path / media.MARK).read_text().strip(), setup["marker"])
        self.assertEqual((self.root / name).read_bytes(), b"replacement")
        self.assertEqual(disk.read_bytes(), b"guest data")
        with patch.object(console, "transfer") as transfer:
            self.serial_update(console)
            transfer.assert_not_called()
        self.assertEqual(len(self.card().log["history"]), 2)
        self.card().undo(retire=True)
        self.verify()

    def test_serial_backup_failure_does_not_touch_card(self):
        self.install()
        baseline = media.hashes(media.inventory(self.root))
        (self.source / "ZSDOS.BIN").write_bytes(b"replacement")
        console = CardConsole(self.root)
        with patch.object(console, "transfer", side_effect=TimeoutError), self.assertRaises(TimeoutError):
            self.serial_update(console)
        self.assertIsNone(self.card().log["pending"])
        self.assertEqual(media.hashes(media.inventory(self.root)), baseline)

    def test_serial_update_requires_a_working_clock_before_transfer(self):
        self.install()
        baseline = media.hashes(media.inventory(self.root))
        (self.source / "ZSDOS.BIN").write_bytes(b"replacement")
        self.clock.side_effect = RuntimeError("RTC stopped")
        console = CardConsole(self.root)
        with patch.object(console, "transfer") as transfer, self.assertRaisesRegex(RuntimeError, "RTC"):
            self.serial_update(console)
        transfer.assert_not_called()
        self.assertEqual(media.hashes(media.inventory(self.root)), baseline)

    def test_bad_readback_then_mounted_update_without_zmodem(self):
        first = self.install()
        name = "TESTS/CPMTEST.COM"
        (self.source / name).write_bytes(b"replacement")
        console = CardConsole(self.root)
        transfer = console.transfer

        def corrupt(folder, names, upload, timeout):
            transfer(folder, names, upload, timeout)
            if upload:
                console.path(names[0]).write_bytes(b"corrupt")

        with patch.object(console, "transfer", corrupt), self.assertRaisesRegex(RuntimeError, "Readback"):
            self.serial_update(console)
        slot = self.card().log["pending"]["saved"] + "/NEW/0"
        self.assertEqual(media.digest(self.root / name), first["inputs"][name])
        argv = ["runner", "update", "--volume", str(self.root), "--prepare-only",
                "--state", str(self.state.parent), "--card", str(self.source)]
        with patch("sys.argv", argv), patch("run_board.volume", return_value=("ABCD-1234", "/dev/test")), \
                patch("run_board.Card", return_value=self.card()), patch("run_board.subprocess.run") as unmount, \
                patch("run_board.shutil.which", side_effect=lambda tool: tool == "udisksctl"):
            main()
            unmount.assert_called_once()
        self.assertIsNone(self.card().log["pending"])
        self.assertEqual((self.root / name).read_bytes(), b"replacement")
        partial = list((self.state / "BACKUPS").glob("*/backup/NEW/0"))
        self.assertEqual([p.read_bytes() for p in partial], [b"corrupt"])
        self.assertFalse((self.root / slot).exists())
        self.card().undo(retire=True)
        self.verify()

    def test_recover_after_moving_old_marker(self):
        self.install()
        baseline = media.hashes(media.inventory(self.root))
        (self.source / "ROMWBW/HD0.IMG").write_bytes(b"new disk")
        rename = update.rename

        def interrupted(console, src, dest):
            rename(console, src, dest)
            if src == media.MARK:
                raise OSError("power loss")

        with patch.object(update, "rename", interrupted), self.assertRaises(OSError):
            self.serial_update(CardConsole(self.root))
        saved = self.root / self.card().log["pending"]["saved"] / media.MARK
        marker = saved.read_bytes()
        saved.write_bytes(b"wrong card")
        wrong = media.hashes(media.inventory(self.root))
        with self.assertRaisesRegex(RuntimeError, "modified original"):
            self.card().undo()
        self.assertEqual(media.hashes(media.inventory(self.root)), wrong)
        saved.write_bytes(marker)
        self.card().undo()
        self.assertEqual(media.hashes(media.inventory(self.root)), baseline)

    def test_missing_backup_stops_retirement_before_any_moves(self):
        tx = self.install()
        (self.root / tx["saved"] / "AUTOEXEC.Z8C").unlink()
        baseline = media.hashes(media.inventory(self.root))
        with self.assertRaisesRegex(RuntimeError, "Missing backup"):
            self.card().undo(retire=True)
        self.assertEqual(media.hashes(media.inventory(self.root)), baseline)

    def test_snapshot_preserves_originals_and_update(self):
        initial = self.install()
        backup = Path(initial["stage"]).parent / "backup"
        self.assertEqual(self.original, media.hashes(media.inventory(backup)))
        disk = self.root / "ROMWBW/HD0.IMG"
        disk.write_bytes(b"modified by the guest")
        (self.source / "ZSDOS.BIN").write_bytes(b"new runtime")
        changed = self.install(update=True)
        self.assertNotEqual(initial["marker"], changed["marker"])
        self.assertEqual(disk.read_bytes(), b"modified by the guest")
        self.assertEqual((self.root / "ZSDOS.BIN").read_bytes(), b"new runtime")
        disk.write_bytes(b"another test after the update")
        with self.assertRaisesRegex(RuntimeError, "Wrong card"):
            media.Card(self.root, self.state, "OTHER", fat=False)
        self.card().undo(retire=True)
        self.verify()

    def test_empty_card(self):
        shutil.rmtree(self.root)
        self.root.mkdir()
        self.install()
        self.card().undo(retire=True)
        self.assertFalse(list(self.root.iterdir()))

    def test_interrupted_swap_and_recovery(self):
        move = media.move

        def interrupted(src, dst):
            move(src, dst)
            if dst.name == "TESTS":
                raise OSError("power loss")

        with patch.object(media, "move", interrupted), self.assertRaises(OSError):
            self.install()
        with self.assertRaisesRegex(RuntimeError, "Interrupted"):
            self.install()
        with patch.object(media, "move", side_effect=OSError), self.assertRaises(OSError):
            self.card().undo()
        self.card().undo()
        self.verify()

    def test_recovery_checks_replacements_before_removing_them(self):
        self.install()
        baseline = media.hashes(media.inventory(self.root))
        name = "ZSDOS.BIN"
        live = self.root / name
        (self.source / name).write_bytes(b"new runtime")
        move = media.move

        def interrupt(src, dst):
            move(src, dst)
            if live in (src, dst) and "NEW" in (src.parent.name, dst.parent.name):
                raise OSError("power loss")

        with patch.object(media, "move", interrupt), self.assertRaises(OSError):
            self.install(update=True)
        tx = self.card().log["pending"]
        slot = self.root / tx["saved"] / "NEW/0"

        def check_refusal(path):
            self.assertEqual(path.read_bytes(), b"new runtime")
            path.write_bytes(b"manual replacement")
            before = media.hashes(media.inventory(self.root))
            with self.assertRaisesRegex(RuntimeError, "Unexpected replacement ZSDOS.BIN"):
                self.card().undo()
            self.assertEqual(media.hashes(media.inventory(self.root)), before)
            path.write_bytes(b"new runtime")

        check_refusal(live)
        with patch.object(media, "move", interrupt), self.assertRaises(OSError):
            self.card().undo()
        check_refusal(slot)
        with patch.object(Path, "unlink", side_effect=OSError), self.assertRaises(OSError):
            self.card().undo()
        self.assertEqual(self.card().log["pending"]["done"], 0)
        check_refusal(slot)
        self.card().undo()
        self.assertEqual(media.hashes(media.inventory(self.root)), baseline)

    def test_recovery_checks_files_in_replaced_directories(self):
        move = media.move

        def interrupt(src, dst):
            move(src, dst)
            if dst == self.root / "TESTS":
                raise OSError("power loss")

        with patch.object(media, "move", interrupt), self.assertRaises(OSError):
            self.install()
        path = self.root / media.DATA
        path.write_bytes(b"manual replacement")
        before = media.hashes(media.inventory(self.root))
        with self.assertRaisesRegex(RuntimeError, "Unexpected replacement"):
            self.card().undo()
        self.assertEqual(media.hashes(media.inventory(self.root)), before)
        path.write_bytes(media.test_data())
        self.card().undo()
        self.verify()

    def test_retire_preserves_unrelated_changes(self):
        self.install()
        for name in ("OTHER.TXT", "long file name"):
            path = self.root / name
            path.write_bytes(b"user data")
            self.original[name] = media.digest(path)
        self.card().undo(retire=True)
        self.verify()
        self.assertIsNone(self.card().log["pending"])
        self.assertFalse(self.card().log["history"])

    def test_retire_checks_each_version_of_a_writable_image(self):
        self.install()
        name = "ROMWBW/HD0.IMG"
        disk = self.root / name
        disk.write_bytes(b"first guest writes")
        (self.source / name).write_bytes(b"updated disk")
        self.serial_update(CardConsole(self.root))
        disk.write_bytes(b"second guest writes")
        (self.source / name).write_bytes(b"another updated disk")
        self.install(update=True)
        disk.write_bytes(b"final guest writes")
        self.card().undo(retire=True)
        self.verify()

    def test_full_and_failed_backup(self):
        with patch.object(shutil, "disk_usage") as usage:
            usage.return_value.free = 0
            with self.assertRaisesRegex(RuntimeError, "space"):
                self.install()
        self.verify()
        with patch.object(shutil, "copy2", side_effect=OSError), self.assertRaises(OSError):
            self.install()
        self.verify()

    def test_interrupted_staging(self):
        with patch.object(shutil, "copytree", side_effect=OSError), self.assertRaises(OSError):
            self.install()
        self.card().undo()
        self.verify()

    def test_interrupted_retirement(self):
        self.install()
        (self.source / "EXAMPLES/GREET.PRG").write_bytes(b"replacement")
        self.install(update=True)
        disk = self.root / "ROMWBW/HD0.IMG"
        disk.write_bytes(b"guest writes before the final backup")
        move = media.move

        def interrupted(src, dst):
            move(src, dst)
            if src.name == "TESTS":
                raise OSError("interrupted retirement")

        with patch.object(media, "move", interrupted), self.assertRaises(OSError):
            self.card().undo(retire=True)
        disk.write_bytes(b"new data after the interruption")
        before = media.hashes(media.inventory(self.root))
        with self.assertRaisesRegex(RuntimeError, "Unexpected replacement"):
            self.card().undo()
        self.assertEqual(media.hashes(media.inventory(self.root)), before)
        disk.write_bytes(b"guest writes before the final backup")
        self.card().undo()
        self.verify()

    def test_recovery_preserves_an_unexpected_file(self):
        with patch.object(shutil, "copytree", side_effect=OSError), self.assertRaises(OSError):
            self.install()
        card = self.card()
        extra = self.root / card.log["pending"]["saved"] / "NEW/MINE.BIN"
        extra.write_bytes(b"keep")
        with self.assertRaisesRegex(RuntimeError, "Unexpected files"):
            card.undo()
        self.assertEqual(extra.read_bytes(), b"keep")
        extra.unlink()
        self.card().undo()
        self.verify()

    def test_refuse_overlapping_paths(self):
        with self.assertRaisesRegex(RuntimeError, "outside"):
            media.Card(self.root, self.root / "backups", "ABCD", fat=False)

    def test_multiple_volumes(self):
        opts = Mock(volume=self.root, state=self.state, profile=None)
        with patch("run_board.volume", return_value=("OTHER", "/dev/test")):
            self.assertEqual(select_profile(opts), self.state / "OTHER")
            opts.profile = "FIRST"
            with self.assertRaisesRegex(RuntimeError, "Wrong card"):
                select_profile(opts)
        opts.volume = None
        self.assertEqual(select_profile(opts), self.state / "FIRST")
        opts.profile = None
        media.save(self.state / "active.json", {"profile": "OTHER"})
        self.assertEqual(select_profile(opts), self.state / "OTHER")


class SimhTests(unittest.TestCase):
    def test_pseudo_device_survey(self):
        disabled = "I/O wait: 00-FF\n  08-0A floppy\n"
        enabled = disabled + "  FD    hdsk\n  FE    simh\n"
        self.assertFalse(simh_available(disabled))
        self.assertTrue(simh_available(enabled))
        for survey in (enabled.replace("00-FF", "00-3F"),
                       enabled.replace("simh\n", "simh (disabled)\n"),
                       enabled + "  FE    extern\n"):
            with self.subTest(survey=survey), self.assertRaisesRegex(RuntimeError, "SIMH needs"):
                simh_available(survey)
        console = Mock()
        report = {"settings": {"survey": disabled}}
        smoke = Smoke(console, {"marker": "TEST"}, report, None, None)
        with patch("rev6.checks.SimhWorkload") as workload, redirect_stdout(StringIO()):
            self.assertFalse(smoke.simh_pseudo())
            workload.assert_not_called()
            report["settings"]["survey"] = enabled
            self.assertTrue(smoke.simh_pseudo())
            workload.return_value.run.assert_called_once()
        self.assertLess(Smoke.steps.index("simh_pseudo"), Smoke.steps.index("romwbw"))

    def test_hdsk_without_native_fat_skips_cpm_copy(self):
        console = Mock()
        report = {"settings": {"survey": "  FD    hdsk\n", "about features": "simh_hdsk\n"}}
        smoke = Smoke(console, {"marker": "TEST"}, report, Path("."), None)
        workload = SimhWorkload(smoke)
        workload.check_hdsk()
        console.send.assert_not_called()
        console.monitor.assert_not_called()
        console.quiet.assert_not_called()
        self.assertFalse(workload.hdsk_mounted)
        self.assertIn("skipped", workload.report["hdsk"])

    def test_occupied_scratch_stops_before_writes(self):
        for name in ("SHELLO.TXT", "SIMHTST/", "SIMHTST"):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as temp:
                console = Mock(cwd="/TESTS")
                console.listing.return_value = {name}
                smoke = Smoke(console, {"marker": "TEST"}, {}, Path(temp), None)
                workload = SimhWorkload(smoke)
                with self.assertRaisesRegex(RuntimeError, "scratch destinations in use"):
                    workload.run()
                console.quiet.assert_not_called()
                console.send.assert_not_called()
                self.assertFalse(workload.created)

    def test_rehearsal_readback_compares_contents(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            image = root / "card.img"
            image.write_bytes(b"image")
            folder = root / "run"
            folder.mkdir()
            smoke = Smoke(Mock(), {"marker": "TEST"}, {}, folder, image)
            workload = SimhWorkload(smoke)
            with patch("rev6.simh.mtools", return_value=b"expected"):
                workload.readback({"/SIMHTST/OUT/FILE.BIN": b"expected"}, "good")
            self.assertEqual(workload.report["received_sha256"]["good/SIMHTST/OUT/FILE.BIN"],
                             hashlib.sha256(b"expected").hexdigest())
            with patch("rev6.simh.mtools", return_value=b"wrong"), \
                    self.assertRaisesRegex(RuntimeError, "SIMH readback mismatch"):
                workload.readback({"/SIMHTST/OUT/FILE.BIN": b"expected"}, "bad")


class ConsoleTests(unittest.TestCase):
    def setUp(self):
        reader, self.peer = os.pipe()
        self.stream = os.fdopen(reader, "rb", buffering=0)
        self.addCleanup(self.stream.close)
        self.addCleanup(os.close, self.peer)
        self.writer = BytesIO()
        self.c = Console(self.stream, self.writer, BytesIO(), StringIO())
        self.c.cwd = "/"

    def test_full_width_directory_names_touch(self):
        listing = b"20261216.001\\20261216.002\\\n20261216.003\\\n3 item(s)\n"
        with patch.object(self.c, "monitor", return_value=listing):
            self.assertEqual(self.c.listing("/BACKUPS"),
                             {"20261216.001/", "20261216.002/", "20261216.003/"})

    def test_wrong_card_does_not_write(self):
        os.write(self.peer, b"type /TESTS/WORK/MARK.TXT\r\nWRONG\r\nz80ctrl:\\>")
        with self.assertRaisesRegex(RuntimeError, "Wrong card"):
            identify(self.c, "OTHER")
        self.assertEqual(self.writer.getvalue(), b"type /TESTS/WORK/MARK.TXT\r")

    def test_setup_requires_startup_banner_and_marker(self):
        for banner, error in ((b"by J.B. Langston", "marker"), (b"TEST", "banner")):
            os.write(self.peer, banner + b"\r\nz80ctrl:\\>")
            serial = MagicMock()
            device = serial.Serial.return_value
            device.fileno.return_value = self.stream.fileno()
            with patch.dict("sys.modules", serial=serial), self.assertRaisesRegex(RuntimeError, error):
                with uart("/dev/null", BytesIO(), StringIO(), 1, "TEST"):
                    self.fail("Missing startup evidence was accepted")
            device.write.assert_not_called()

    def test_upload_releases_and_checks_uart_again(self):
        args = Mock(action="run", port=None, upload=True)
        profile = {"marker": "TEST", "port": "/dev/test"}
        with tempfile.TemporaryDirectory() as temp, patch("rev6.console.uart") as serial:
            session = serial.return_value
            console = session.__enter__.return_value
            console.monitor.side_effect = [b"TEST", b"WRONG"]

            def upload(command, **kwargs):
                session.__exit__.assert_called_once()
                self.assertEqual(command[-3:], ["upload", "--upload-port", "/dev/test"])

            with patch("rev6.console.subprocess.run", side_effect=upload) as flash:
                with self.assertRaisesRegex(RuntimeError, "Wrong card"):
                    with connect(args, profile, Path(temp), None, 0):
                        self.fail("The card changed after upload")
                flash.assert_called_once()
            self.assertEqual(serial.call_count, 2)

    def test_split_prompt_and_timeout(self):
        self.c.pending = b"reply\r\nz80ct"
        os.write(self.peer, b"rl:\\TESTS>")
        self.assertEqual(self.c.expect(MONITOR), b"reply\n")
        self.assertEqual(self.c.cwd, "/TESTS")
        self.c.send("boot")
        with self.assertRaises(TimeoutError):
            self.c.expect(MONITOR, 0.01)
        self.assertIsNone(self.c.cwd)

    def test_bad_card_report_stops_before_writes(self):
        profile = {"marker": "TEST", "inputs": {}}
        with tempfile.TemporaryDirectory() as state, redirect_stdout(StringIO()):
            args = Mock(state=Path(state), repeat=2, upload=False, benchmark=False, timed_smoke=False, apps=False)
            with patch("rev6.console.connect", side_effect=RuntimeError("Wrong card")):
                with self.assertRaisesRegex(RuntimeError, "Wrong card"):
                    run(args, profile)
            report, = (args.state / "runs").glob("*/report.json")
            result = json.loads(report.read_text())
            self.assertEqual(result["status"], "failed")
            self.assertEqual(set(result["checks"].values()), {"not run"})

    def benchmark_console(self, unit, total, selector=b"PASS: SELECTOR 4096"):
        def rows(expected):
            return "\n".join(f"BENCH {unit} {name} {count} {total}"
                             for name, count in expected.items()).encode()

        console = Mock(cwd="/")
        console.monitor.side_effect = [
            b"current base address is 00000", b"(clkdiv=2)", b"no disk images mounted",
            b"no directories shared", b"^] (1D)\nhalt enabled\nreset enabled\n" + b"disabled\n" * 8,
            b"watch status\n" + b"disabled\n" * 10,
            rows(BOARD_BENCH_ROWS), selector, b"PASS: FGETFREE 4096", rows(GUEST_BENCH_ROWS),
        ]
        return console

    def test_benchmark_reports_successful_repetitions(self):
        profile = {"marker": "TEST", "inputs": {}}
        with tempfile.TemporaryDirectory() as state, redirect_stdout(StringIO()):
            args = Mock(state=Path(state), repeat=3, upload=False, benchmark=True, apps=False)
            consoles = [self.benchmark_console("ns", total) for total in (9, 12, 15)]
            with patch("rev6.console.connect") as connect:
                sessions = [MagicMock() for _ in consoles]
                for session, console in zip(sessions, consoles):
                    session.__enter__.return_value = console
                connect.side_effect = sessions
                run(args, profile, image=Path("test.img"))
            reports = [json.loads(p.read_text()) for p in (args.state / "runs").glob("*/report.json")]
            report = max(reports, key=lambda result: result["benchmark_summary"]["samples"])
            self.assertEqual(len(reports), 3)
            self.assertEqual(report["mode"], "rehearsal")
            self.assertEqual(report["status"], "passed")
            self.assertEqual(report["benchmark"]["timer"], {"unit": "ns", "count": 1, "total": 15})

    def test_smoke_monitor_accepts_rev6_and_rev4_survey(self):
        def make_smoke(board_line):
            survey = (
                f"{board_line}\n"
                "I/O wait: 00-FF\n"
                "Memory: 512K RAM (banked)\n"
                "  05-06 z80ctrl\n"
                "  08-0A floppy\n"
                "  10-11 acia0\n"
                "  12-13 acia1 (unattached)\n"
                "  14-15 acia2 (unattached)\n"
                "  16-17 acia3 (unattached)\n"
                "  78    512k ram\n"
            ).encode()
            replies = {
                "about": b"by J.B. Langston\n",
                "clkdiv": b"current speed is 10.000 MHz (clkdiv=2)\n",
                "survey": survey,
                "about features": b"banking\nsimh_hdsk\n",
                "attach": b"acia0 read uart0 write uart0\nacia1 read none write none\n",
                "base": b"current base address is 00000\n",
                "mount": b"no disk images mounted\n",
                "share": b"no directories shared\n",
                "break": b"^] (1D)\nhalt enabled\nreset enabled\n" + b"disabled\n" * 8,
                "watch": b"watch status\n" + b"disabled\n" * 10,
            }
            console = Mock(cwd="/")
            console.monitor.side_effect = lambda cmd, *args: replies[cmd]
            console.listing.side_effect = lambda path="": {"MARK.TXT", "DATA.BIN"} if path == "/TESTS/WORK" else set()
            smoke = Smoke(console, {"marker": "TEST"}, {}, None, None)
            smoke.monitor()
            return smoke

        for line in ("Board: z80ctrl REV6 (20 MHz)", "Board: z80ctrl REV4 (20 MHz)"):
            with self.subTest(line=line):
                smoke = make_smoke(line)
                self.assertTrue(smoke.ready)
        with self.assertRaisesRegex(RuntimeError, "Expected stock survey output"):
            make_smoke("Board: z80ctrl REV3 (20 MHz)")
            for name in ("write-block-4064", "write-block-406c"):
                self.assertEqual(report["benchmark"][name]["count"], 256)
            self.assertEqual(report["benchmark_summary"]["rows"]["fgetfree"],
                             {"unit": "ns", "count": 4096, "total": {"mean": 12, "range": [9, 15]}})
            commands = ["bench", "/TESTS/Z8CTEST.PRG benchio", "/TESTS/Z8CTEST.PRG bench", "bench report"]
            self.assertEqual(set(report["command_seconds"]), set(commands))
            self.assertEqual([call.args[0] for call in consoles[-1].monitor.call_args_list[6:]], commands)

    def test_failed_guest_still_disarms_and_excludes_batch(self):
        c = self.benchmark_console("cycles", 123, b"PASS: SELECTOR 4096\nUnexpected text")
        replies = list(c.monitor.side_effect)
        c.monitor.side_effect = replies[:8] + [b"BENCH cycles selector-out 4096 123"]
        profile = {"marker": "TEST", "inputs": {}}
        with tempfile.TemporaryDirectory() as state, redirect_stdout(StringIO()):
            args = Mock(state=Path(state), repeat=3, upload=False, benchmark=True, apps=False)
            first, second = MagicMock(), MagicMock()
            first.__enter__.return_value = self.benchmark_console("cycles", 12)
            second.__enter__.return_value = c
            with patch("rev6.console.connect", side_effect=[first, second]) as connect:
                with self.assertRaisesRegex(RuntimeError, "Z8CTEST benchio"):
                    run(args, profile)
                self.assertEqual(connect.call_count, 2)
            reports = [json.loads(p.read_text()) for p in (args.state / "runs").glob("*/report.json")]
        report, = [result for result in reports if result["status"] == "failed"]
        c.monitor.assert_called_with("bench report")
        self.assertNotIn("benchmark", report)
        self.assertEqual(report["benchmark_summary"]["samples"], 1)
        self.assertEqual(report["benchmark_summary"]["rows"]["timer"]["total"]["mean"], 12)
        self.assertIn("Missing benchmark rows", report["benchmark_report_error"])

    def test_bad_benchmark_rows_disarm_without_running_guests(self):
        c = self.benchmark_console("cycles", 123)
        replies = list(c.monitor.side_effect)
        c.monitor.side_effect = replies[:6] + [replies[6] + b"\nBENCH cycles timer 1 123", replies[-1]]
        report = {"checks": {}}
        with self.assertRaisesRegex(RuntimeError, "Unexpected benchmark row"):
            Benchmark(c, report, None).run()
        self.assertEqual([call.args[0] for call in c.monitor.call_args_list[6:]], ["bench", "bench report"])
        self.assertNotIn("benchmark", report)

    def test_timed_smoke_arguments(self):
        for options in (["--timed-smoke"], ["rehearse", "--cpm2", "test.dsk", "--timed-smoke"]):
            with patch("sys.argv", ["run_board.py", *options]):
                self.assertTrue(arguments().timed_smoke)
        for options in (["--benchmark"], ["--upload"], ["update"]):
            with patch("sys.argv", ["run_board.py", "--timed-smoke", *options]), \
                    redirect_stderr(StringIO()), self.assertRaises(SystemExit):
                arguments()

    def test_timed_debugger_checks_listing_stop_and_samples(self):
        bench = b"\n".join(f"{addr:05X} 00          .    NOP".encode() for addr in range(0x1091, 0x10A1))
        bench += (b"\nopfetch break at 10a0\nBENCH ns debug-step 16 32\n"
                  b"BENCH ns debug-break 128 64\nBENCH ns debug-watch 16 96\n")
        listing = b"01000 31 text\n01003 21 text"
        c = Mock()
        c.monitor.side_effect = [bench, b"", listing, *listing.splitlines(), b"Hello from my program!"]
        report = {}
        smoke = Smoke(c, {"marker": "TEST"}, report, None, Path("test.img"), timed=True)
        with patch.object(smoke, "debugger_modes") as modes:
            smoke.debugger()
        modes.assert_called_once_with()
        self.assertEqual(report["benchmark"]["debug-watch"], {"unit": "ns", "count": 16, "total": 96})
        self.assertEqual(c.monitor.call_args_list[1], call("loadbin 1000 /EXAMPLES/GREET.PRG 6"))

        for wrong in (bench.replace(b"01091", b"01090"), bench.replace(b"NOP", b"NOP8"),
                      bench.replace(b"at 10a0", b"at 10a1"), bench.replace(b"16 96", b"16 0"),
                      bench.replace(b"128 64", b"127 64")):
            c = Mock()
            c.monitor.return_value = wrong
            with self.assertRaises(RuntimeError):
                Smoke(c, {"marker": "TEST"}, {}, None, Path("test.img"), timed=True).debugger()
            c.monitor.assert_called_once_with("bench debug")

    def test_debugger_modes_checks_and_restores_settings(self):
        c = Mock()
        c.monitor.side_effect = [
            b"01000 dd 21 34 12 ld ix, 1234h\nopfetch break at 1000",
            b"01004 dd cb 05 46 bit 0, (ix+5)\nopfetch break at 1004",
            b"01008 fd cb 80 bc ld h, res 7, (iy-128)\nopfetch break at 1008",
            b"0100c 01 02 00 ld bc, 0002h\nopfetch break at 100c",
            b"0100f 11 00 31 ld de, 3100h\nopfetch break at 100f",
            b"01012 21 00 32 ld hl, 3200h\nopfetch break at 1012",
            b"01015 ed b0 ldir\nopfetch break at 1015",
            b"01015 ed b0 ldir\nopfetch break at 1015",
            b"01017 dd dd 00 nop\nopfetch break at 1017",
            b"1001 21 memrd break at 1001",
            b"opfetch break at 1004",
            b"",
            b"opfetch break at 10f8",
            b"opfetch break at 1104",
            b"5a00 5a iowr break at 5a00",
            b"5a00 ff iorq  rd iord break at 5a00",
            b"",
            b"breaking due to halt signal",
        ]
        Smoke(c, {"marker": "TEST"}, {}, None, None).debugger_modes()
        restore = call("break off", "watch off", "break halt on", "break reset on", "base 0")
        self.assertEqual(c.quiet.call_args_list[-1], restore)

        failing = Mock()
        failing.monitor.return_value = b"wrong stop"
        with self.assertRaises(RuntimeError):
            Smoke(failing, {"marker": "TEST"}, {}, None, None).debugger_modes()
        self.assertEqual(failing.quiet.call_args_list[-1], restore)

    def test_timed_romwbw_reports_each_slice(self):
        c = Mock(cwd="/TESTS")
        c.monitor.return_value = self.record_report
        c.guest.return_value = (b"Disk 0 HDSK0:", 0.25)
        report = {}
        smoke = Smoke(c, {"marker": "TEST"}, report, None, None, timed=True)
        with patch.object(smoke, "no_local"), patch("rev6.checks.time.sleep"):
            smoke.romwbw()
        rows = report["benchmark"]
        self.assertEqual(len(rows), 48)
        for n in (0, 3):
            self.assertEqual(rows[f"slice-{n}-dma-read"]["total"], 200)
            self.assertEqual(rows[f"slice-{n}-ka-sync"]["count"], 5)
            self.assertEqual(rows[f"slice-{n}-ak-write"], {"unit": "cycles", "count": 0, "total": 0})
            self.assertEqual(rows[f"slice-{n}-rpt-dma-read"]["total"], 200)
            self.assertEqual(rows[f"slice-{n}-rpt-ka-sync"]["count"], 5)
            self.assertEqual(rows[f"slice-{n}-rpt-ak-write"], {"unit": "cycles", "count": 0, "total": 0})
        self.assertEqual([entry[0] for entry in c.mock_calls if entry[1] == ("bench records",)
                          or entry[1] == ("bench report",)], ["quiet", "monitor", "quiet", "monitor"])
        self.assertEqual(len(report["command_seconds"]), 8)
        self.assertEqual(len(report["repeat_copies"]), 4)
        c.guest.assert_any_call("PIP K:PIP.COM=A:PIP.COM[O]")

    record_report = (b"BENCH cycles dma-read 130 200\nBENCH cycles dma-write 130 300\n"
                     b"BENCH cycles rpt-dma-read 130 200\nBENCH cycles rpt-dma-write 130 300\n"
                     b"BENCH cycles ka-read 130 3000\nBENCH cycles ka-write 5 500\n"
                     b"BENCH cycles ka-back 3 150\nBENCH cycles ka-forward 2 100\nBENCH cycles ka-sync 5 300\n"
                     b"BENCH cycles ak-read 5 300\nBENCH cycles ak-write 0 0\n"
                     b"BENCH cycles ak-back 2 100\nBENCH cycles ak-forward 0 0\nBENCH cycles ak-sync 0 0\n"
                     b"BENCH cycles rpt-ka-read 130 3000\nBENCH cycles rpt-ka-write 5 500\n"
                     b"BENCH cycles rpt-ka-back 3 150\nBENCH cycles rpt-ka-forward 2 100\nBENCH cycles rpt-ka-sync 5 300\n"
                     b"BENCH cycles rpt-ak-read 5 300\nBENCH cycles rpt-ak-write 0 0\n"
                     b"BENCH cycles rpt-ak-back 2 100\nBENCH cycles rpt-ak-forward 0 0\nBENCH cycles rpt-ak-sync 0 0")

    def test_record_report_rejects_missing_and_inconsistent_operations(self):
        for original, invalid in ((b"\nBENCH cycles ak-sync 0 0", b""),
                                  (b"\nBENCH cycles rpt-ak-sync 0 0", b""),
                                  (b"ka-write 5 500", b"ka-write 0 0"),
                                  (b"rpt-ka-write 5 500", b"rpt-ka-write 0 0"),
                                  (b"ka-sync 5 300", b"ka-sync 4 300"),
                                  (b"ka-sync 5 300", b"ka-sync 5 4000"),
                                  (b"ak-read 5 300", b"ak-read 0 0"),
                                  (b"rpt-ak-read 5 300", b"rpt-ak-read 0 0"),
                                  (b"ak-back 2 100", b"ak-back 6 100"),
                                  (b"ak-forward 0 0", b"ak-forward 0 10"),
                                  (b"ak-forward 0 0", b"ak-forward 1 0"),
                                  (b"dma-read 130 200", b"dma-read 129 200"),
                                  (b"rpt-dma-write 130 300", b"rpt-dma-write 129 300")):
            with self.subTest(invalid=invalid), self.assertRaises(RuntimeError):
                record_rows(self.record_report.replace(original, invalid), "cycles")

    def test_variable_rows_require_positive_counts_and_totals(self):
        for count, total in ((0, 0), (0, 123), (1, 0)):
            with self.subTest(count=count, total=total), self.assertRaises(RuntimeError):
                benchmark_rows(f"BENCH ns floppy-read {count} {total}".encode(),
                               {"floppy-read": None}, "ns", positive=True)

    def test_timed_micro_requires_all_rows_and_restores_work_directory(self):
        valid = b"\n".join(f"BENCH ns {name} {count} 24".encode() for name, count in MICRO_BENCH_ROWS.items())
        c = Mock()
        c.monitor.return_value = valid
        c.listing.return_value = {"MARK.TXT", "DATA.BIN"}
        report = {}
        smoke = Smoke(c, {"marker": "TEST"}, report, None, Path("test.img"), timed=True)
        smoke.micro()
        self.assertEqual(len(report["benchmark"]), 36)
        self.assertEqual(smoke.steps[:4], ("clock", "monitor", "micro", "files"))
        c.listing.assert_called_once_with("/TESTS/WORK")
        c.listing.return_value.add("TEMP.BIN")
        with self.assertRaisesRegex(RuntimeError, "Scratch files remain"):
            smoke.micro()
        c.monitor.return_value = valid.rpartition(b"\n")[0]
        with self.assertRaisesRegex(RuntimeError, "Missing benchmark rows"):
            smoke.micro()

    def test_timed_bdos_measures_only_the_guest_suite(self):
        c = Mock(cwd="/TESTS")

        def suite(names):
            return b"\n".join(f"{'SKIP' if name == 'acia_loopback' else 'PASS'}: {name}".encode()
                              for name in names) + b"\n0 failed"

        rows = b"\n".join(f"BENCH cycles {name} 2 24".encode() for name in BDOS_BENCH_ROWS)
        replies = {"z8ctest block 4": suite(Z8CTEST), "aciatest": suite(ACIATEST),
                   "bdostest": suite(BDOSTEST), "bench report": rows}
        c.monitor.side_effect = lambda command, *args: replies.get(command)
        report = {}
        Smoke(c, {"marker": "TEST"}, report, None, None, timed=True).guests()
        acia = c.mock_calls.index(call.monitor("aciatest", b"[ACIA0 TX OK]"))
        self.assertEqual(c.mock_calls[acia - 1:acia + 2], [call.quiet("attach 1 rw uart1"),
                         call.monitor("aciatest", b"[ACIA0 TX OK]"), call.quiet("attach 1 rw none")])
        self.assertEqual(c.mock_calls[-5:], [call.quiet("bench bdos"), call.monitor("bdostest"),
                         call.monitor("bench report"), call.monitor("unshare B", b"unmounted B:"),
                         call.quiet("rmdir /_BDOSTST")])
        self.assertEqual(report["benchmark"].keys(), BDOS_BENCH_ROWS.keys())
        self.assertIn("bdostest", report["command_seconds"])

    def test_timed_simh_measures_first_boot_through_leave(self):
        c = Mock(cwd="/TESTS")
        c.listing.return_value = {"CPMTEST.DSK", "SECOND.DSK"}
        c.guest.return_value = (b"echo\nEX8080", 0.125)
        c.monitor.return_value = (b"BENCH cycles floppy-read 12 123\nBENCH cycles floppy-write 2 120\n"
                                  b"BENCH cycles floppy-control 8 200")
        report = {}
        Smoke(c, {"marker": "TEST"}, report, None, None, timed=True).simh()
        boot = call.guest("boot CPMTEST.DSK", b"CP/M Version 2.2")
        end = c.mock_calls.index(call.monitor("bench report"))
        self.assertEqual(c.mock_calls[1:4], [call.quiet("mount B: SECOND.DSK"), call.quiet("bench floppy"), boot])
        self.assertEqual(c.mock_calls[end - 1], call.expect(MONITOR))
        self.assertEqual(c.mock_calls[end + 2], boot)
        self.assertEqual(report["benchmark"]["floppy-read"]["count"], 12)
        self.assertEqual(report["command_seconds"]["PIP B:CHECK.TXT=A:EX.SUB"], 0.125)

    def test_variable_count_summary_uses_per_run_means(self):
        def sample(count, total):
            return {"benchmark": {"ak-write": {"unit": "ns", "count": count, "total": total},
                                  "ak-sync": {"unit": "ns", "count": 0, "total": 0}},
                    "command_seconds": {}}

        rows = summarize_benchmarks([sample(0, 0), sample(2, 8), sample(6, 120)], per_operation=True)["rows"]
        self.assertEqual(rows["ak-write"]["count_range"], [0, 6])
        self.assertEqual(rows["ak-write"]["per_operation"], {"mean": 12, "range": [4, 20]})
        self.assertNotIn("per_operation", rows["ak-sync"])

    def test_failed_romwbw_disarms_only_at_monitor(self):
        for cwd in (None, "/TESTS"):
            with self.subTest(cwd=cwd):
                c = Mock(cwd=cwd)
                smoke = Smoke(c, {"marker": "TEST"}, {}, None, None, timed=True)
                with patch.object(smoke, "romwbw_slice", side_effect=RuntimeError("Copy failed")):
                    with self.assertRaisesRegex(RuntimeError, "Copy failed"):
                        smoke.romwbw()
                self.assertEqual(call("bench report") in c.monitor.call_args_list, bool(cwd))

    def test_timed_smoke_summary_excludes_failed_repetition(self):
        profile = {"marker": "TEST", "inputs": {}}

        def smoke(console, profile, report, folder, image, *, timed):
            self.assertTrue(timed)
            total = next(totals)
            report["benchmark"] = {"debug-step": {"unit": "ns", "count": 16, "total": total}}
            report["command_seconds"] = {"bench debug": total / 10}
            test = Mock()
            if total == 30:
                test.run.side_effect = RuntimeError("Cleanup failed")
            return test

        totals = iter((10, 20, 30))
        with tempfile.TemporaryDirectory() as state, redirect_stdout(StringIO()):
            args = Mock(state=Path(state), repeat=3, upload=False, benchmark=False, timed_smoke=True, apps=False)
            with patch("rev6.console.connect"), patch("rev6.checks.Smoke", side_effect=smoke) as test:
                test.timed_steps = Smoke.timed_steps
                with self.assertRaisesRegex(RuntimeError, "Cleanup failed"):
                    run(args, profile, image=Path("test.img"))
            reports = [json.loads(p.read_text()) for p in (args.state / "runs").glob("*/report.json")]
        failed, = [result for result in reports if result["status"] == "failed"]
        summary = failed["benchmark_summary"]
        self.assertEqual(summary["samples"], 2)
        self.assertEqual(summary["rows"]["debug-step"]["total"], {"mean": 15, "range": [10, 20]})
        self.assertEqual(summary["command_seconds"]["bench debug"], {"mean": 1.5, "range": [1, 2]})

    def test_timeout_cannot_send_cleanup_commands(self):
        report = {"checks": dict.fromkeys((*Smoke.steps, "cleanup"), "not run")}
        smoke = Smoke(self.c, {"marker": "TEST"}, report, None, None)
        smoke.ready = True
        self.c.cwd = None
        with patch.object(smoke, "clock"), patch.object(smoke, "monitor", side_effect=TimeoutError), \
                redirect_stdout(StringIO()):
            with self.assertRaises(TimeoutError):
                smoke.run()
        self.assertEqual(self.writer.getvalue(), b"")
        self.assertEqual(report["checks"]["monitor"], "failed")
        self.assertIn("incomplete", report["checks"]["cleanup"])
        self.assertEqual(report["checks"]["memory"], "not run")

    def test_cleanup_after_file_copy(self):
        c = Mock()
        smoke = Smoke(c, {"marker": "TEST"}, {}, None, None)
        c.monitor.side_effect = [b"TEST", b"E: BLKTEST.IMG (R/W)\n", b"B: /_BDOSTST (R/W)\n",
                                 b"unmounted B:", b"TEST", b"no disk images mounted", b"no directories shared"]
        c.listing = Mock(side_effect=[{"_BDOSTST/"}, smoke.baseline | {"TMP/", "COPY.BIN", "RAM.BIN"},
                                      {"COPY.TXT"}, smoke.baseline, {"TESTS/"}])
        smoke.cleanup()
        for line in ("unmount E", "rmdir /_BDOSTST", "del TMP/COPY.TXT", "rmdir TMP", "del COPY.BIN RAM.BIN"):
            c.quiet.assert_any_call(line)
        c.monitor.assert_any_call("unshare B")

    def test_hex_integrity(self):
        data = b":022000000102DB\r\n:00000001FF\r\n"
        check_hex(data, b"\1\2")
        for changed in (data[:-4], data.replace(b"DB", b"DA"), data.replace(b"2000", b"0020")):
            with self.assertRaises(RuntimeError):
                check_hex(changed, b"\1\2")

    @patch("rev6.checks.time.sleep")
    def test_clock_correction_and_stuck_clock(self, sleep):
        for stuck in (False, True):
            with self.subTest(stuck=stuck):
                c = Mock()
                now = datetime.now().replace(microsecond=0)
                later = now + timedelta(seconds=3)
                readings = [(None, now, 1), (now, now, 5), (now if stuck else later, later, 8)]
                with patch("rev6.checks.read_clock", side_effect=readings):
                    if stuck:
                        with self.assertRaisesRegex(RuntimeError, "RTC"):
                            check_clock(c, {})
                    else:
                        check_clock(c, {})
                self.assertEqual(c.quiet.call_count, 1)
                self.assertTrue(c.quiet.call_args.args[0].startswith("date "))

    def test_clock_is_first_before_board_writes(self):
        report = {"checks": dict.fromkeys((*Smoke.steps, "cleanup"), "not run")}
        c = Mock(cwd="/")
        c.monitor.side_effect = TimeoutError
        with redirect_stdout(StringIO()), self.assertRaises(TimeoutError):
            Smoke(c, {"marker": "TEST"}, report, None, None).run()
        c.monitor.assert_called_once_with("date")
        c.quiet.assert_not_called()
        self.assertEqual(report["checks"]["clock"], "failed")
        self.assertEqual(report["checks"]["files"], "not run")

    @patch("rev6.checks.time.sleep")
    def test_correct_clock_is_left_alone(self, sleep):
        c = Mock()
        now = datetime.now()
        later = now + timedelta(seconds=3)
        with patch("rev6.checks.read_clock", side_effect=[(now, now, 1), (later, later, 4)]):
            check_clock(c, {})
        c.quiet.assert_not_called()

    @patch("rev6.console.termios.tcgetattr")
    @patch("rev6.console.termios.tcsetattr")
    def test_failed_transfer(self, restore, read_settings):
        self.c.serial = True
        self.c.cwd = "/TESTS/WORK"
        os.set_blocking(self.stream.fileno(), False)

        def transfer(args, stdin, **kwargs):
            self.assertTrue(os.get_blocking(stdin.fileno()))
            return Mock(returncode=1)

        os.write(self.peer, b"ZMODEM transfer failed\r\nz80ctrl:\\TESTS\\WORK>")
        with patch("rev6.console.subprocess.run", side_effect=transfer):
            with self.assertRaisesRegex(RuntimeError, "sz returned"):
                self.c.transfer(".", ["TEST.BIN"], True)
        restore.assert_called_once()
        self.assertFalse(os.get_blocking(self.stream.fileno()))

    def test_md0_clears_copies_verifies_and_unmounts(self):
        for label in (b"Disk 1      Z8CDSK0:", b"Disk 0 HDSK0:"):
            with self.subTest(label=label):
                c = Mock(cwd="/TESTS")
                c.guest.return_value = (label, 0.5)
                c.expect.side_effect = [b"", b"Directory cleared\n", b"", b"", b"Directory cleared\n", b""]
                report = {}
                smoke = Smoke(c, {"marker": "TEST"}, report, None, None)
                with patch("rev6.checks.time.sleep"), redirect_stdout(StringIO()):
                    smoke.md0()
                self.assertEqual(report["md0"], [
                    {"slice": 0, "direction": "B to B", "seconds": 0.5},
                    {"slice": 3, "direction": "B to B", "seconds": 0.5},
                ])
                self.assertEqual(set(report["command_seconds"]), {
                    "md0 slice-0 PIP COPY.BIN=SRC.BIN[O]",
                    "md0 slice-3 PIP COPY.BIN=SRC.BIN[O]",
                })
                c.send.assert_any_call("B:CLRDIR B:", guest=True)
                c.send.assert_any_call(b"Y")
                c.guest.assert_any_call("PIP B:PIP.COM=A:PIP.COM[O]")
                c.guest.assert_any_call("PIP COPY.BIN=SRC.BIN[O]", prompt=rb"(?:^|[\r\n])B[0-9]*>")
                c.quiet.assert_called_with("reset", "unmount 0")

        bad = Mock(cwd="/TESTS")
        bad.guest.return_value = (b"Disk 0 HDSK0:", 0.5)
        bad.expect.side_effect = [b"", b"Aborted\n"]
        with patch("rev6.checks.time.sleep"), self.assertRaisesRegex(RuntimeError, "CLRDIR failed"):
            Smoke(bad, {"marker": "TEST"}, {}, None, None).md0()

    def test_regular_smoke_records_command_seconds_and_summary(self):
        c = Mock(cwd="/TESTS")
        c.listing.return_value = {"CPMTEST.DSK", "SECOND.DSK"}

        def suite(names):
            return b"\n".join(f"{'SKIP' if name == 'acia_loopback' else 'PASS'}: {name}".encode()
                              for name in names) + b"\n0 failed"

        replies = {"z8ctest block 4": suite(Z8CTEST), "aciatest": suite(ACIATEST), "bdostest": suite(BDOSTEST)}
        c.monitor.side_effect = lambda command, *args: replies.get(command)
        c.guest.return_value = (b"line\nEX8080 Disk 0 HDSK0:", 0.4)
        report = {}
        smoke = Smoke(c, {"marker": "TEST"}, report, None, None)
        with patch("rev6.checks.time.sleep"), patch.object(smoke, "no_local"):
            smoke.guests()
            smoke.simh()
            smoke.romwbw()
        self.assertEqual(set(report["command_seconds"]), {
            "bdostest", "boot CPMTEST.DSK", "PIP B:CHECK.TXT=A:EX.SUB", "TYPE B:CHECK.TXT",
            "slice-0 PIP A:LOCAL.BIN=K:DATA.BIN[O]", "slice-0 PIP K:NET0.BIN=A:LOCAL.BIN[O]",
            "slice-0 repeat PIP A:LOCAL.BIN=K:DATA.BIN[O]", "slice-0 PIP K:RPT0.BIN=A:LOCAL.BIN[O]",
            "slice-3 PIP A:LOCAL.BIN=K:DATA.BIN[O]", "slice-3 PIP K:NET3.BIN=A:LOCAL.BIN[O]",
            "slice-3 repeat PIP A:LOCAL.BIN=K:DATA.BIN[O]", "slice-3 PIP K:RPT3.BIN=A:LOCAL.BIN[O]",
        })
        self.assertEqual(len(report["repeat_copies"]), 4)
        self.assertEqual([item["slice"] for item in report["romwbw"]], [0, 3])
        for item in report["romwbw"]:
            self.assertEqual(set(item), {"slice", "menu_seconds", "prompt_seconds", "session_seconds"})

        profile = {"marker": "TEST", "inputs": {}}

        def fake_smoke(console, profile, rep, folder, image, *, timed):
            self.assertFalse(timed)
            val = next(vals)
            rep["command_seconds"] = {"bdostest": val, "copy DATA.BIN COPY.BIN": val / 2}
            test = Mock()
            if val == 3.0:
                test.run.side_effect = RuntimeError("Cleanup failed")
            return test

        vals = iter((1.0, 2.0, 3.0))
        with tempfile.TemporaryDirectory() as state, redirect_stdout(StringIO()):
            args = Mock(state=Path(state), repeat=3, upload=False, benchmark=False, timed_smoke=False, apps=False)
            with patch("rev6.console.connect"), patch("rev6.checks.Smoke", side_effect=fake_smoke) as cls:
                cls.steps = Smoke.steps
                with self.assertRaisesRegex(RuntimeError, "Cleanup failed"):
                    run(args, profile, image=Path("test.img"))
            reports = [json.loads(p.read_text()) for p in (args.state / "runs").glob("*/report.json")]
        failed, = [result for result in reports if result["status"] == "failed"]
        self.assertEqual(failed["command_summary"], {
            "samples": 2,
            "command_seconds": {
                "bdostest": {"mean": 1.5, "range": [1.0, 2.0]},
                "copy DATA.BIN COPY.BIN": {"mean": 0.75, "range": [0.5, 1.0]},
            },
        })

    def test_files_copies_verifies_and_times_data_bin(self):
        c = Mock(cwd="/TESTS")
        c.listing.side_effect = [{"COPY.TXT"}, {"MARK.TXT", "DATA.BIN"}, {"MARK.TXT", "DATA.BIN", "COPY.BIN"}]
        c.monitor.return_value = b""
        report = {}
        Smoke(c, {"marker": "TEST"}, report, None, None).files()
        self.assertEqual(c.monitor.call_args_list[-1], call("copy DATA.BIN COPY.BIN"))
        self.assertIn("copy DATA.BIN COPY.BIN", report["command_seconds"])
        self.assertGreaterEqual(report["command_seconds"]["copy DATA.BIN COPY.BIN"], 0.0)

        noisy = Mock(cwd="/TESTS")
        noisy.listing.side_effect = [{"COPY.TXT"}, {"MARK.TXT", "DATA.BIN"}]
        noisy.monitor.side_effect = [b"", b"error copying"]
        noisy_report = {}
        with self.assertRaisesRegex(RuntimeError, "copy DATA.BIN COPY.BIN"):
            Smoke(noisy, {"marker": "TEST"}, noisy_report, None, None).files()
        self.assertIn("copy DATA.BIN COPY.BIN", noisy_report["command_seconds"])

        missing = Mock(cwd="/TESTS")
        missing.listing.side_effect = [{"COPY.TXT"}, {"MARK.TXT", "DATA.BIN"}, {"MARK.TXT", "DATA.BIN"}]
        missing.monitor.return_value = b""
        with self.assertRaisesRegex(RuntimeError, "Monitor copy output missing"):
            Smoke(missing, {"marker": "TEST"}, {}, None, None).files()

    def test_memory_times_binary_and_hex_commands(self):
        data = media.test_data()

        def row(addr, payload, base=0):
            return f"{base + addr:05x} " + " ".join(f"{b:02x}" for b in payload)

        def make_console(savehex=b"", loadhex=b"loaded 16640 bytes total from 02000-060ff\n", savebin=b""):
            c = Mock(cwd="/TESTS/WORK")
            replies = {
                "loadbin 2000 DATA.BIN": [b""],
                "dump 2000 200f": [
                    row(0x2000, data[:16]).encode(),
                    row(0x2000, bytes(16)).encode(),
                    row(0x2000, data[:16]).encode(),
                    row(0x2000, b"\xaa\x55" + data[2:16], 0x20000).encode(),
                    row(0x2000, b"\xaa\x55" + data[2:16], 0x20000).encode(),
                    row(0x2000, data[:16]).encode(),
                ],
                "dump 60f0 60ff": [row(0x60f0, data[-16:]).encode(), row(0x60f0, data[-16:]).encode()],
                "savehex 2000 60ff RAM.HEX": [savehex],
                "loadhex RAM.HEX": [loadhex],
                "savebin 2000 60ff RAM.BIN": [savebin],
                "/EXAMPLES/GREET.PRG": [GREET + b"\n"],
            }
            c.monitor.side_effect = lambda command: replies[command].pop(0)
            return c

        report = {}
        smoke = Smoke(make_console(), {"marker": "TEST"}, report, None, None)
        smoke.memory()
        self.assertEqual(smoke.data, data)
        self.assertEqual(set(report["command_seconds"]), {
            "loadbin 2000 DATA.BIN", "savehex 2000 60ff RAM.HEX",
            "loadhex RAM.HEX", "savebin 2000 60ff RAM.BIN",
        })

        with self.assertRaisesRegex(RuntimeError, "savehex 2000 60ff RAM.HEX"):
            Smoke(make_console(savehex=b"error"), {"marker": "TEST"}, {}, None, None).memory()
        with self.assertRaises(RuntimeError):
            Smoke(make_console(loadhex=b"loaded 16639 bytes total from 02000-060fe\n"),
                  {"marker": "TEST"}, {}, None, None).memory()
        with self.assertRaisesRegex(RuntimeError, "savebin 2000 60ff RAM.BIN"):
            Smoke(make_console(savebin=b"error"), {"marker": "TEST"}, {}, None, None).memory()

    def test_transfer_verifies_all_outputs_and_records_hashes_and_copies(self):
        data = media.test_data()
        hex_lines = []
        for offset in range(0, len(data), 32):
            chunk = data[offset:offset + 32]
            addr = 0x2000 + offset
            rec = bytes([len(chunk), addr >> 8, addr & 0xff, 0]) + chunk
            hex_lines.append(f":{rec.hex()}{(-sum(rec)) & 0xff:02x}")
        hex_lines.append(":00000001FF")
        hex_bytes = ("\r\n".join(hex_lines) + "\r\n").encode("ascii")

        timings = [
            {"slice": 0, "direction": "K to A", "seconds": 2.9, "bytes_per_second": 5738},
            {"slice": 0, "direction": "A to K", "seconds": 2.3, "bytes_per_second": 7235},
            {"slice": 3, "direction": "K to A", "seconds": 2.1, "bytes_per_second": 7924},
            {"slice": 3, "direction": "A to K", "seconds": 1.2, "bytes_per_second": 13867},
        ]
        files = {name: data for name in BINARY_OUTPUTS} | {"RAM.HEX": hex_bytes}

        with tempfile.TemporaryDirectory() as tmpdir, redirect_stdout(StringIO()):
            root = Path(tmpdir)
            image = root / "disk.img"
            image.write_bytes(b"img")
            folder = root / "run1"
            folder.mkdir()
            c = Mock()
            c.listing.return_value = {"MARK.TXT", "DATA.BIN", *OUTPUTS, *STANDALONE_TOOLS}
            report = {}
            smoke = Smoke(c, {"marker": "TEST"}, report, folder, image)
            smoke.data = data
            smoke.timings = list(timings)

            def fake_mtools(cmd, snap, spec):
                self.assertEqual(cmd, "mtype")
                return files[spec.rsplit("/", 1)[-1]]

            with patch("rev6.checks.mtools", side_effect=fake_mtools):
                smoke.transfer()

            self.assertEqual(set(report["received_sha256"]), set(OUTPUTS))
            for name, content in files.items():
                self.assertEqual(report["received_sha256"][name], hashlib.sha256(content).hexdigest())
            self.assertEqual(report["copies"], timings)

            files["COPY.BIN"] = bytes([data[0] ^ 1]) + data[1:]
            bad_folder = root / "run2"
            bad_folder.mkdir()
            bad = Smoke(c, {"marker": "TEST"}, {}, bad_folder, image)
            bad.data = data
            bad.timings = list(timings)
            with patch("rev6.checks.mtools", side_effect=fake_mtools), \
                    self.assertRaisesRegex(RuntimeError, "COPY.BIN mismatch"):
                bad.transfer()

            files["COPY.BIN"] = data
            short_folder = root / "run3"
            short_folder.mkdir()
            short = Smoke(c, {"marker": "TEST"}, {}, short_folder, image)
            short.data = data
            short.timings = timings[:3]
            with patch("rev6.checks.mtools", side_effect=fake_mtools), \
                    self.assertRaisesRegex(RuntimeError, "Missing copy timings"):
                short.transfer()

    def test_smoke_run_records_check_seconds_for_all_steps(self):
        for timed in (False, True):
            with self.subTest(timed=timed):
                c = Mock(cwd="/")
                report = {"checks": dict.fromkeys((*(Smoke.timed_steps if timed else Smoke.steps), "cleanup"), "not run")}
                smoke = Smoke(c, {"marker": "TEST"}, report, None, None, timed=timed)

                def mark_ready():
                    smoke.ready = True

                with patch.object(smoke, "monitor", side_effect=mark_ready), \
                        patch.object(smoke, "cleanup"), \
                        redirect_stdout(StringIO()):
                    for step in smoke.steps:
                        if step != "monitor":
                            patch.object(smoke, step, return_value=False if step == "simh_pseudo" else None).start()
                    try:
                        smoke.run()
                    finally:
                        patch.stopall()
                self.assertEqual(set(report["check_seconds"]), set(smoke.steps))
                self.assertEqual(report["checks"]["simh_pseudo"], "skipped: FEAT_SIMH_PSEUDO=0")
                for val in report["check_seconds"].values():
                    self.assertIsInstance(val, float)
                    self.assertGreaterEqual(val, 0.0)
                self.assertEqual(report["checks"]["cleanup"], "passed")

    def test_standalone_verifies_seqread_pip_stat_and_altcopy(self):
        now = datetime.now().replace(microsecond=0)
        now = now.replace(second=now.second - (now.second % 2))
        fdate = ((now.year - 1980) << 9) | (now.month << 5) | now.day
        ftime = (now.hour << 11) | (now.minute << 5) | (now.second // 2)
        date_reply = now.strftime("The time is %H:%M:%S on %m/%d/%y\n").encode()
        bdos_rows = b"\n".join(f"BENCH cycles {name} 2 24".encode() for name in BDOS_BENCH_ROWS)

        def make_stat_dumps(status=0, size=media.SIZE, d=fdate, t=ftime):
            mb = bytes([status]) + bytes(11)
            stat = size.to_bytes(4, "little") + d.to_bytes(2, "little") + t.to_bytes(2, "little") + bytes([0x20])
            stat += b"PIPCOPY.BIN\0\0"
            row0 = "02140  " + " ".join(f"{b:02X}" for b in stat[:16])
            row1 = "02150  " + " ".join(f"{b:02X}" for b in stat[16:] + bytes(10))
            mb_row = "02110  " + " ".join(f"{b:02X}" for b in mb + bytes(4))
            return f"ADDR\n{mb_row}\n".encode(), f"ADDR\n{row0}\n{row1}\n".encode()

        def make_console(listing=None, seq=b"OK\r\n", alt=b"OK\r\n", status=0, size=media.SIZE, d=fdate, t=ftime):
            c = Mock(cwd="/TESTS")
            c.listing.return_value = listing if listing is not None else {"MARK.TXT", "DATA.BIN", "PIP.COM"}
            mb_dump, stat_dump = make_stat_dumps(status, size, d, t)
            replies = {
                "seqread.com DATA.BIN": seq,
                "date": date_reply,
                "pip.com PIPCOPY.BIN=DATA.BIN[O]": b"",
                "run 2000": b"",
                "dump 2110 2110": mb_dump,
                "dump 2140 2155": stat_dump,
                "altcopy.com DATA.BIN ALTCOPY.BIN": alt,
                "bench report": bdos_rows,
            }
            c.monitor.side_effect = lambda command: replies[command]
            return c

        for timed in (False, True):
            report = {}
            c = make_console()
            Smoke(c, {"marker": "TEST"}, report, None, None, timed=timed).standalone()
            self.assertEqual(report["standalone_stat"]["fsize"], media.SIZE)
            self.assertEqual(set(report["command_seconds"]), {
                "seqread.com DATA.BIN", "pip.com PIPCOPY.BIN=DATA.BIN[O]", "altcopy.com DATA.BIN ALTCOPY.BIN",
            })
            c.quiet.assert_any_call("cd /TESTS")
            if timed:
                self.assertEqual(len(report["benchmark"]), 15)
                self.assertIn("pip-bdos-write", report["benchmark"])

        with self.assertRaisesRegex(RuntimeError, "PIP.COM missing"):
            Smoke(make_console(listing={"MARK.TXT", "DATA.BIN"}), {"marker": "TEST"}, {}, None, None).standalone()
        with self.assertRaisesRegex(RuntimeError, "scratch files"):
            Smoke(make_console(listing={"MARK.TXT", "DATA.BIN", "PIP.COM", "PIPCOPY.BIN"}),
                  {"marker": "TEST"}, {}, None, None).standalone()
        with self.assertRaisesRegex(RuntimeError, "SEQREAD failed"):
            Smoke(make_console(seq=b"FAIL\r\n"), {"marker": "TEST"}, {}, None, None).standalone()
        with self.assertRaisesRegex(RuntimeError, "FAT_CMD_STAT failed"):
            Smoke(make_console(status=4), {"marker": "TEST"}, {}, None, None).standalone()
        with self.assertRaisesRegex(RuntimeError, "size mismatch"):
            Smoke(make_console(size=128), {"marker": "TEST"}, {}, None, None).standalone()
        stale_date = ((2020 - 1980) << 9) | (1 << 5) | 1
        with self.assertRaisesRegex(RuntimeError, "outside RTC window"):
            Smoke(make_console(d=stale_date, t=0), {"marker": "TEST"}, {}, None, None).standalone()
        # Host rehearsal skips the wall-clock window check.
        Smoke(make_console(d=stale_date, t=0), {"marker": "TEST"}, {}, None, Path("card.img")).standalone()
        with self.assertRaisesRegex(RuntimeError, "ALTCOPY failed"):
            Smoke(make_console(alt=b"FAIL\r\n"), {"marker": "TEST"}, {}, None, None).standalone()

    def test_apps_arguments_and_workflow(self):
        with patch("sys.argv", ["runner", "run", "--apps", "--upload"]):
            args = arguments()
        self.assertTrue(args.apps and args.upload)
        with patch("sys.argv", ["runner", "run", "--apps", "--benchmark"]), \
                redirect_stderr(StringIO()), self.assertRaises(SystemExit):
            arguments()

        names = ("M80.COM", "L80.COM", "MBENCH.MAC", "Z80ASM.COM", "SLRNK.COM", "SBENCH.Z80", "CB.C")

        def make_console(hitech_reply=b"", cb_reply=f"CBENCH OK {CBENCH_CRC}\r\n".encode()):
            c = Mock(cwd="/TESTS/APPS")
            last = [""]
            replies = {
                "about": b"by J.B. Langston\n",
                "m80.com mbench,mbench=mbench": b"No Fatal error(s)\n",
                "l80.com mbench,mbench/n/e": b"50472 Bytes Free\n",
                "mbench.com": b"M80 OK\r\n",
                "z80asm.com sbench/rf": b"0 Error(s) Detected.\n",
                "slrnk.com /p:100,sbench,sbench/n/e": b"C105 Left\n",
                "sbench.com": b"Z80ASM OK\r\n",
                "cb.com": cb_reply,
                "mount": b"no disk images mounted\n",
                "share": b"no directories shared\n",
            } | {cmd: hitech_reply for cmd in HITECHC_COMMANDS}
            c.cwd = "/"
            c.monitor.side_effect = lambda command, *args: replies[command]
            c.send.side_effect = lambda command: last.__setitem__(0, command)
            c.expect.side_effect = lambda pattern, timeout=15: f"{last[0]}\n".encode() + replies[last[0]]
            c.listing.side_effect = lambda path="": (
                set() if path == "/TESTS" else set(names) | {"MBENCH.COM"}
            )
            return c

        report = {"checks": dict.fromkeys((*Apps.steps, "cleanup"), "not run")}
        c = make_console()
        with redirect_stdout(StringIO()):
            Apps(c, report, names, cleanup_all=True).run()
        self.assertEqual(report["checks"]["cleanup"], "passed")
        self.assertEqual(set(report["app_totals"]), {
            "m80_l80", "z80asm_slrnk", "hitechc_build", "hitechc_run", "all_builds",
        })
        c.quiet.assert_any_call("cd /", "rmdir " + APP_DIR)
        for command, _ in (*M80_COMMANDS, *Z80ASM_COMMANDS):
            self.assertIn(command, report["command_seconds"])
        for command in HITECHC_COMMANDS:
            self.assertIn(command, report["command_seconds"])
        self.assertLessEqual(max(len(cmd) for cmd in (*HITECHC_COMMANDS,
                                                      *(c for c, _ in M80_COMMANDS),
                                                      *(c for c, _ in Z80ASM_COMMANDS))), 79)

        # Compiler error aborts and still triggers full cleanup.
        bad_report = {"checks": dict.fromkeys((*Apps.steps, "cleanup"), "not run")}
        bad = make_console(hitech_reply=b"error: bad syntax\n")
        with redirect_stdout(StringIO()), self.assertRaisesRegex(RuntimeError, "error: bad syntax"):
            Apps(bad, bad_report, names, cleanup_all=False).run()
        self.assertEqual(bad_report["checks"]["cleanup"], "passed")
        bad.quiet.assert_any_call("cd /", "rmdir " + APP_DIR)

        # Output CRC mismatch fails verification.
        wrong_report = {"checks": dict.fromkeys((*Apps.steps, "cleanup"), "not run")}
        wrong = make_console(cb_reply=b"CBENCH OK 00000000\r\n")
        with redirect_stdout(StringIO()), self.assertRaisesRegex(RuntimeError, "CBENCH OK"):
            Apps(wrong, wrong_report, names, cleanup_all=False).run()
        self.assertEqual(wrong_report["checks"]["cleanup"], "passed")
        self.assertTrue(all(len(name) <= 12 for name in OUTPUT_FILES))


if __name__ == "__main__":
    unittest.main()
