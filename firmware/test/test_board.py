"""Regression checks for the Rev 6 runner. No serial device or mounted card required."""

from contextlib import redirect_stdout
from datetime import datetime, timedelta
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import MagicMock, Mock, patch

from rev6 import media, update
from rev6.checks import Smoke, check_clock, check_hex
from rev6.console import Console, MONITOR, connect, identify, uart
from run_board import main, run, select_profile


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
        listing = b"20261216.001/20261216.002/\n20261216.003/\n3 item(s)\n"
        with patch.object(self.c, "monitor", return_value=listing):
            self.assertEqual(self.c.listing("/BACKUPS"),
                             {"20261216.001/", "20261216.002/", "20261216.003/"})

    def test_wrong_card_does_not_write(self):
        os.write(self.peer, b"type /TESTS/WORK/MARK.TXT\r\nWRONG\r\nz80ctrl:/>")
        with self.assertRaisesRegex(RuntimeError, "Wrong card"):
            identify(self.c, "OTHER")
        self.assertEqual(self.writer.getvalue(), b"type /TESTS/WORK/MARK.TXT\r")

    def test_setup_requires_startup_banner_and_marker(self):
        for banner, error in ((b"by J.B. Langston", "marker"), (b"TEST", "banner")):
            os.write(self.peer, banner + b"\r\nz80ctrl:/>")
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
        os.write(self.peer, b"rl:/TESTS>")
        self.assertEqual(self.c.expect(MONITOR), b"reply\n")
        self.assertEqual(self.c.cwd, "/TESTS")
        self.c.send("boot")
        with self.assertRaises(TimeoutError):
            self.c.expect(MONITOR, 0.01)
        self.assertIsNone(self.c.cwd)

    def test_bad_card_report_stops_before_writes(self):
        profile = {"marker": "TEST", "inputs": {}}
        with tempfile.TemporaryDirectory() as state, redirect_stdout(StringIO()):
            args = Mock(state=Path(state), repeat=2, upload=False)
            with patch("rev6.console.connect", side_effect=RuntimeError("Wrong card")):
                with self.assertRaisesRegex(RuntimeError, "Wrong card"):
                    run(args, profile)
            report, = (args.state / "runs").glob("*/report.json")
            result = json.loads(report.read_text())
            self.assertEqual(result["status"], "failed")
            self.assertEqual(set(result["checks"].values()), {"not run"})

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
        c.listing = Mock(side_effect=[{"_BDOSTST/"}, smoke.baseline | {"TMP/", "RAM.BIN"},
                                      {"COPY.TXT"}, smoke.baseline, {"TESTS/"}])
        smoke.cleanup()
        for line in ("unmount E", "rmdir /_BDOSTST", "del TMP/COPY.TXT", "rmdir TMP", "del RAM.BIN"):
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

        os.write(self.peer, b"ZMODEM transfer failed\r\nz80ctrl:/TESTS/WORK>")
        with patch("rev6.console.subprocess.run", side_effect=transfer):
            with self.assertRaisesRegex(RuntimeError, "sz returned"):
                self.c.transfer(".", ["TEST.BIN"], True)
        restore.assert_called_once()
        self.assertFalse(os.get_blocking(self.stream.fileno()))


if __name__ == "__main__":
    unittest.main()
