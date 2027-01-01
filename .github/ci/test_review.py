"""Regression checks for the developer review commands."""

from contextlib import chdir, redirect_stdout
import csv
from io import StringIO
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "docs"))
import review


class ReviewTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def report(self, name, seconds=1, **changes):
        data = dict(status="passed", checks={"cleanup": "passed"}, mode="UART0",
                    checkout_revision="27db328", command_seconds={"PIP": seconds},
                    benchmark={"read": {"total": 200, "count": 4, "unit": "cycles"}})
        data.update(changes)
        path = self.root / name
        path.write_text(json.dumps(data), encoding="utf-8")
        return path

    def test_summary_keeps_outliers_and_normalizes_counters(self):
        paths = [self.report(str(i), value) for i, value in enumerate([5, 2, 99])]
        csv_path = self.root / "runs.csv"
        with redirect_stdout(StringIO()) as log:
            review.reports(paths, csv_path)
        self.assertIn("3 5 2 99 s PIP", log.getvalue())
        self.assertIn("3 50 50 50 cycles/op read", log.getvalue())
        with csv_path.open(newline="", encoding="utf-8") as saved:
            self.assertIn(["3", "command_seconds.PIP", "99"], list(csv.reader(saved)))
        with self.assertRaises(FileExistsError):
            review.reports(paths, csv_path)

    def test_failed_cleanup_is_saved_and_excluded(self):
        output = self.root / "failed.csv"
        with self.assertRaisesRegex(ValueError, "cleanup"):
            review.reports([self.report("bad", checks={"cleanup": "failed"})], output)
        self.assertIn("checks.cleanup,failed", output.read_text(encoding="utf-8"))

    def test_reject_mixed_or_duplicate_samples(self):
        first = self.report("first")
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            review.reports([first, first], None)
        for change in (dict(mode="rehearsal"), dict(firmware_sha256="other"),
                       dict(command_seconds={"different": 1}), dict(marker="other")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                review.reports([first, self.report("second", **change)], None)

    def test_simulated_steps_only_in_rehearsal(self):
        path = self.report("host", mode="rehearsal", checks={"clock": "simulated read only",
                           "transfer": "image readback only", "cleanup": "passed"})
        report = json.loads(path.read_text(encoding="utf-8"))
        self.assertIn(("PIP", "s"), review.samples(report))
        report["mode"] = "UART0"
        with self.assertRaises(ValueError):
            review.samples(report)

    def test_register_incomplete_rows_and_pending_revision(self):
        path = self.root / "images.csv"
        path.write_text("z80ctrl_base,z80ctrl_next,sha256\n27db328,pending,bad\n,,\nshort\n",
                        encoding="utf-8")
        issues = list(review.csv_issues(path))
        self.assertEqual(len(issues), 4)
        self.assertIn("unresolved z80ctrl_next", issues[0])
        path.write_text("field,value\nz80ctrl_next,pending\n", encoding="utf-8")
        self.assertEqual(len(list(review.csv_issues(path))), 1)

    def test_plan_checks_index_sidebar_and_untracked_evidence(self):
        page = review.PLANS / "firmware-features/example.md"
        data = page.with_suffix("") / "images.csv"
        with chdir(self.root), patch.object(review, "ROOT", self.root.resolve()), \
                patch.object(review.check_links, "main", return_value=0), \
                patch.object(review, "git", return_value=str(page)) as git, redirect_stdout(StringIO()):
            data.parent.mkdir(parents=True)
            data.write_text("name,count\nsample,1\n", encoding="utf-8")
            page.write_text("[Results](example/images.csv)", encoding="utf-8")
            index = review.PLANS / "README.md"
            index.write_text("[Example](firmware-features/example.md)", encoding="utf-8")
            sidebar = Path("docs/mkdocs.yml")
            sidebar.write_text(f"- Example: {page.as_posix()}\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Missing from Git index: .*images.csv"):
                review.plan(page)
            git.return_value = f"{page.as_posix()}\n{data.as_posix()}"
            review.plan(page)
            index.write_text("", encoding="utf-8")
            sidebar.write_text("", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Missing plan link") as caught:
                review.plan(page)
            self.assertIn("Expected one plan entry", str(caught.exception))

    def test_library_client_extent(self):
        data = bytearray(256)
        data[14] = 1
        data[33:44] = b"SNIOS   SPR"
        struct.pack_into("<HH", data, 44, 1, 1)
        data[128:] = b"a" * 128
        self.assertEqual(review.library_member(data, "SNIOS.SPR"), b"a" * 128)
        with self.assertRaisesRegex(ValueError, "active"):
            review.library_member(data, "NDOS3.COM")
        data[46] = 2
        with self.assertRaisesRegex(ValueError, "extent"):
            review.library_member(data, "SNIOS.SPR")

    def test_comparison_checks_settings_and_signed_deltas(self):
        build = dict(compiler="gcc", flags="", avr_ini_sha256="abc", flash=100, static_sram=22)
        with redirect_stdout(StringIO()) as log:
            review.compare(build, dict(build, flash=80, static_sram=23))
        self.assertIn("(-20 bytes)", log.getvalue())
        self.assertIn("(+1 bytes)", log.getvalue())
        with self.assertRaisesRegex(ValueError, "flags"):
            review.compare(build, dict(build, flags="-O2"))

    def test_snapshot_supports_rev6_and_rev4(self):
        build_dir = self.root / "pio-build"
        for env, data in (("rev6", b"rev6 hex"), ("rev4", b"rev4 hex")):
            out = build_dir / env
            out.mkdir(parents=True)
            (out / "firmware.hex").write_bytes(data)
            (out / "firmware.elf").write_bytes(b"elf")
        with patch.dict("os.environ", {"PLATFORMIO_BUILD_DIR": str(build_dir)}), \
                patch.object(review, "pio") as pio, \
                patch.object(review, "measurement", return_value=(100, 20, "digest")), \
                patch.object(review.release_package, "firmware_record",
                             side_effect=lambda *args: {"changes": ""}) as record, \
                redirect_stdout(StringIO()):
            for env in ("rev6", "rev4"):
                size_dir = self.root / f"size-{env}"
                pio.reset_mock()
                review.snapshot(size_dir, env)
                self.assertEqual(pio.call_args_list, [((env,),)])
                self.assertEqual(record.call_args.args, ({env: size_dir / "firmware.hex"},))
                self.assertEqual((size_dir / "firmware.hex").read_bytes(), f"{env} hex".encode())

    def test_package_builds_rev6_and_rev4_into_z80ctrl_zip(self):
        build_dir = self.root / "pio-build"
        for env, data in (("rev6", b"rev6 hex"), ("rev4", b"rev4 hex")):
            out = build_dir / env
            out.mkdir(parents=True)
            (out / "firmware.hex").write_bytes(data)
        pkg_dir = self.root / "pkg"
        fork = self.root / "guest/RomWBW"
        (fork / ".git").mkdir(parents=True)
        with patch.dict("os.environ", {"PLATFORMIO_BUILD_DIR": str(build_dir)}), \
                patch.object(review, "FORK", fork), \
                patch.object(review, "git", side_effect=lambda *args, repo=".": (
                    "" if args[0] == "status" else "a" * 40)), \
                patch.object(review, "pio") as pio, \
                patch.object(review.release_package, "firmware_record",
                             return_value={"changes": ""}) as record, \
                patch.object(review.release_package, "write_package") as write_pkg, \
                patch.object(review.release_package, "verify"), \
                patch.object(review, "verify_clients"), \
                patch.object(review, "ZipFile"), \
                patch.object(review.release_package, "sha256", return_value="deadbeef"), \
                redirect_stdout(StringIO()):
            review.package(pkg_dir)
        expected = {env: pkg_dir / f"{env}.hex" for env in ("rev6", "rev4")}
        self.assertEqual(pio.call_args_list[:2], [(("rev6",),), (("rev4",),)])
        self.assertEqual(record.call_args.args, (expected,))
        self.assertEqual(write_pkg.call_args.args[0], pkg_dir / "z80ctrl.zip")
        self.assertEqual(write_pkg.call_args.args[1], expected)
        for env, path in expected.items():
            self.assertEqual(path.read_bytes(), f"{env} hex".encode())
