"""Exercise package records without building firmware or guest software."""

import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from zipfile import ZipFile

import package


class PackageTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.revision = "a" * 40
        self.fork = "b" * 40
        self.dirty = " M docs/README.md"
        self.rev6_hex = self.write("rev6.hex", b"rev6 hex bytes")
        self.rev4_hex = self.write("rev4.hex", b"rev4 hex bytes")
        self.hex_files = {"rev6": self.rev6_hex, "rev4": self.rev4_hex}
        self.card = self.root / "sd_card"
        self.write("sd_card/romwbw/source.txt", f"https://example.org/tree/{self.fork}\n".encode())
        self.write("sd_card/romwbw/romwbw.rom", b"rom bytes")
        self.write("sd_card/romwbw/simh.rom", b"simh rom bytes")
        self.write("sd_card/romwbw/hd0.img", b"disk bytes")
        self.write("sd_card/examples/greet.prg", b"program bytes")
        self.build = {"checkout_revision": self.revision, "changes": self.dirty,
                      "rev6_hex_sha256": package.sha256(self.rev6_hex),
                      "rev4_hex_sha256": package.sha256(self.rev4_hex), "ci_run_id": None}
        self.archive = self.root / "package.zip"
        self.extracted = self.root / "extracted"
        git = patch.object(package, "git", side_effect=self.git)
        git.start()
        self.addCleanup(git.stop)

    def write(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def git(self, *args):
        return self.dirty if args[0] == "status" else (
            self.fork if args[-1] == ":guest/RomWBW" else self.revision)

    def create(self, runs=None):
        manifest = package.write_package(self.archive, self.hex_files,
                                         self.card, self.build, runs)
        with ZipFile(self.archive) as source:
            source.extractall(self.extracted)
        return manifest

    def test_local_record_and_exact_payload(self):
        manifest = self.create()
        self.assertTrue(manifest["dirty"])
        self.assertTrue(manifest["firmware_build"]["dirty"])
        self.assertNotIn("docs/README.md", json.dumps(manifest))
        self.assertEqual(manifest, package.verify(self.extracted, self.fork, self.revision))
        self.assertEqual(set(manifest["sha256"]), package.REQUIRED | {"sd_card/examples/greet.prg"})
        for env in package.FIRMWARE_ENVS:
            self.assertEqual(manifest["firmware_build"][f"{env}_hex_sha256"],
                             manifest["sha256"][f"firmware/{env}.hex"])

    def test_reused_component_preserves_its_revision_and_run(self):
        self.dirty = ""
        old_revision = "c" * 40
        self.build.update(checkout_revision=old_revision, ci_run_id="100", changes="")
        runs = dict(firmware="100", guest="200", romwbw="150")
        with patch.dict("os.environ", {"GITHUB_RUN_ID": "200", "GITHUB_RUN_ATTEMPT": "1"}):
            manifest = self.create(runs)
        self.assertEqual(manifest["ci_run_id"], "200")
        self.assertEqual(manifest["component_runs"], runs)
        self.assertEqual(manifest["firmware_build"]["checkout_revision"], old_revision)
        self.assertEqual(manifest["checkout_revision"], self.revision)
        self.assertFalse(manifest["dirty"])
        self.assertEqual(manifest, package.verify(self.extracted, self.fork))
        with self.assertRaisesRegex(ValueError, "assembly revision"):
            package.verify(self.extracted, self.fork, "d" * 40)

    def test_detects_mismatched_producer_run(self):
        self.dirty = ""
        self.build.update(ci_run_id="99", changes="")
        with patch.dict("os.environ", {"GITHUB_RUN_ID": "200"}):
            with self.assertRaisesRegex(ValueError, "component run"):
                self.create(dict(firmware="100", guest="200", romwbw="200"))
        self.assertFalse(self.archive.exists())

    def test_detects_stale_firmware_record_and_empty_hex(self):
        for env, hex_file in self.hex_files.items():
            original = hex_file.read_bytes()
            key = f"{env}_hex_sha256"
            hex_file.write_bytes(b"other hex")
            with self.subTest(env=env, case="stale"), self.assertRaisesRegex(ValueError, "digest differs"):
                self.create()
            hex_file.write_bytes(b"")
            self.build[key] = package.sha256(hex_file)
            with self.subTest(env=env, case="empty"), self.assertRaisesRegex(ValueError, "Empty required"):
                self.create()
            hex_file.write_bytes(original)
            self.build[key] = package.sha256(hex_file)

    def test_detects_stale_romwbw_pin(self):
        (self.card / "romwbw/source.txt").write_text("https://example.org/tree/old\n")
        with self.assertRaisesRegex(ValueError, "source revision differs"):
            self.create()

    def test_detects_missing_extra_and_corrupted_payload(self):
        self.create()
        payload = self.extracted / "sd_card/examples/greet.prg"
        original = payload.read_bytes()
        payload.write_bytes(b"corrupt")
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch: sd_card/examples/greet.prg"):
            package.verify(self.extracted, self.fork)
        payload.unlink()
        with self.assertRaisesRegex(ValueError, "file list differs"):
            package.verify(self.extracted, self.fork)
        payload.write_bytes(original)
        (self.extracted / "unexpected").touch()
        with self.assertRaisesRegex(ValueError, "file list differs"):
            package.verify(self.extracted, self.fork)
