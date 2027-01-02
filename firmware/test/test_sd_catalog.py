"""Unit tests for the declarative SD card catalog and compatibility table."""

import copy
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS = ROOT / "firmware/scripts"
sys.path.insert(0, str(SCRIPTS))

import guest_build
import sd_catalog


class SdCatalogTests(unittest.TestCase):
    def setUp(self):
        self.manifest = sd_catalog.load_manifest()
        self.romwbw = ROOT / "guest/RomWBW"

    def test_manifest_sources_exist_and_are_valid_8_3(self):
        entries = list(sd_catalog.iter_staged_entries(self.manifest, ROOT, self.romwbw))
        self.assertGreater(len(entries), 90)
        assembled = {name.upper() for name in guest_build.PROGRAMS}
        for dest, src, _ in entries:
            self.assertTrue(src.is_file(), f"Missing source for {dest}: {src}")
            sd_catalog.validate_fat_path(dest)
            # native.yml asserts each of the 13 assembled guest names is unique on the card.
            self.assertNotIn(Path(dest).name.upper(), assembled,
                             f"Catalog file {dest} collides with assembled guest binary")

    def test_validate_fat_path_rejects_bad_names(self):
        for bad in ("/abs/file.com", "../escape.com", "TOOLS/ED.COM", "longfilename.com", "file.toolong"):
            with self.subTest(path=bad), self.assertRaises(ValueError):
                sd_catalog.validate_fat_path(bad)

    def test_licenses_cover_every_priority_1_package(self):
        text = sd_catalog.render_licenses(self.manifest)
        for pkg in self.manifest["packages"]:
            if pkg["priority"] == 1:
                self.assertIn(pkg["id"], text)
                self.assertIn(pkg["name"], text)
                self.assertIn(pkg["license"], text)

    def test_compat_table_matches_recorded_milestone_tools_and_shows_untested(self):
        rows = {row["dest"]: row for row in sd_catalog.evaluate_compat(self.manifest, ROOT, self.romwbw)}
        for tool in ("tools/zde.com", "dev/drasm/asm.com", "dev/drasm/load.com",
                     "games/infocom/zork1.com"):
            self.assertIn(tool, rows)
            self.assertEqual(rows[tool]["compat"]["standalone_zsdos"]["status"], "passed")
            for env in ("romwbw_cpm22", "romwbw_cpm3", "altairz80"):
                self.assertEqual(rows[tool]["compat"][env]["status"], "untested")
        staged_dests = {dest for dest, _, _ in sd_catalog.iter_staged_entries(self.manifest, ROOT, self.romwbw)}
        for moved in (
            "dev/z80asm/z80asm.com",
            "dev/z80asm/slrnk.com",
            "dev/z80asm/slrib.com",
            "dev/z80asm/hello.z80",
            "dev/z80asm/test.z80",
            "dev/m80/m80.com",
            "dev/m80/l80.com",
            "dev/m80/lib80.com",
            "dev/m80/cref80.com",
            "dev/m80/hello.mac",
            "dev/m80/readme.txt",
            "dev/drasm/asm.com",
            "dev/drasm/load.com",
            "dev/drasm/mac.com",
            "dev/drasm/rmac.com",
            "dev/drasm/link.com",
            "dev/drasm/lib.com",
            "dev/drasm/xref.com",
            "dev/drasm/hello.asm",
            "games/infocom/zork1.com",
            "games/infocom/zork1.dat",
            "games/infocom/zork2.com",
            "games/infocom/zork2.dat",
            "games/infocom/zork3.com",
            "games/infocom/zork3.dat",
            "games/infocom/planet.com",
            "games/infocom/planetfa.dat",
            "games/infocom/hitch.com",
            "games/infocom/hitchhik.dat",
            "games/infocom/readme.txt",
            "dev/bbcbasic/readme.txt",
            "dev/bbcbasic/licence.txt",
            "dev/bbcbasic/whatsnew.txt",
            "dev/bbcbasic/filetest.bbc",
            "dev/bbcbasic/byreftst.bbc",
        ):
            self.assertIn(moved, staged_dests)
        for old_loc in ("tools/z80asm.com", "tools/slrnk.com", "tools/slrib.com",
                        "tools/m80.com", "tools/l80.com", "tools/lib80.com",
                        "tools/cref80.com", "tools/asm.com", "tools/load.com",
                        "tools/mac.com", "tools/rmac.com", "tools/link.com",
                        "tools/lib.com", "tools/xref.com",
                        "dev/asm/hello.asm", "dev/asm/hello.z80", "dev/asm/test.z80",
                        "dev/z80asm/hello.asm"):
            self.assertNotIn(old_loc, staged_dests)
        for deferred in (
            "tools/ed.com",
            "tools/zxd.com",
            "tools/fileattr.com",
            "tools/zcal.com",
            "tools/zcnfg.com",
            "tools/pip.com",
            "tools/copy.com",
            "tools/lsweep.com",
            "tools/compare.com",
            "tools/find.com",
            "tools/nulu.com",
            "tools/crunch.com",
            "tools/lbrext36.cfg",
            "tools/unarcu11.cfg",
            "dev/fortran/f80.com",
            "games/adv/col-cave.com",
            "games/adv/vezza.com",
            "games/arcade/nemesis.com",
            "games/arcade/sargon.com",
        ):
            self.assertNotIn(deferred, staged_dests)
            self.assertNotIn(deferred, rows)
        table = sd_catalog.render_compat_table(self.manifest, ROOT, self.romwbw)
        self.assertIn("`TOOLS/ZDE.COM`", table)
        self.assertIn("`DEV/DRASM/ASM.COM`", table)
        self.assertIn("`DEV/DRASM/LOAD.COM`", table)
        self.assertIn("`DEV/M80/M80.COM`", table)
        self.assertIn("`DEV/M80/L80.COM`", table)
        self.assertIn("`GAMES/INFOCOM/ZORK1.COM`", table)
        self.assertNotIn("`DEV/BBCBASIC/BBCBASIC.COM`", table)
        self.assertIn("untested", table)

    def test_replaced_binary_resets_compat_to_untested(self):
        with tempfile.TemporaryDirectory() as td:
            repo = Path(td)
            fake_bin = repo / "ZDE.COM"
            fake_bin.write_bytes(b"replacement-zde-binary")
            fake_manifest = copy.deepcopy(self.manifest)
            zde_pkg = next(p for p in fake_manifest["packages"] if p["id"] == "zde")
            zde_pkg["files"] = [{"dest": "tools/zde.com", "repo": "ZDE.COM"}]
            fake_manifest["packages"] = [zde_pkg]
            rows = sd_catalog.evaluate_compat(fake_manifest, repo, repo)
            self.assertEqual(len(rows), 1)
            for env in sd_catalog.ENVIRONMENTS:
                self.assertEqual(rows[0]["compat"][env]["status"], "untested")
            table = sd_catalog.render_compat_table(fake_manifest, repo, repo)
            self.assertIn("| untested | untested | untested | untested |", table)

    def test_create_empty_hard_disk_preserves_existing(self):
        with tempfile.TemporaryDirectory() as td:
            disk = Path(td) / "i.dsk"
            self.assertTrue(sd_catalog.create_empty_hard_disk(disk))
            self.assertEqual(disk.stat().st_size, sd_catalog.HARD_DISK_SIZE)
            self.assertEqual(disk.read_bytes()[:16], b"\xe5" * 16)
            disk.write_bytes(b"user-data")
            self.assertFalse(sd_catalog.create_empty_hard_disk(disk))
            self.assertEqual(disk.read_bytes(), b"user-data")

    def test_prune_inactive_removes_deferred_and_retired_files(self):
        with tempfile.TemporaryDirectory() as td:
            card = Path(td)
            for rel in (
                "games/adv/col-cave.com",
                "games/adv/vezza.com",
                "games/arcade/nemesis.com",
                "dev/fortran/f80.com",
                "tools/z80asm.com",
                "tools/m80.com",
                "tools/asm.com",
                "tools/mac.com",
                "tools/ed.com",
                "tools/zxd.com",
                "tools/lbrext36.cfg",
                "dev/asm/hello.asm",
                "dev/z80asm/hello.asm",
                "dev/z80asm/greet.prg",
                "dev/z80asm/z80ctrl.asm",
                "zsdos/readme.txt",
                "zsdos/source/zsdos.asm",
                "simhboot.txt",
                "simh/128sssd.imd",
                "simh/appleiicpm.dsk",
                "simh/hd.dsk",
                "TOOLS/ZDE.COM",
                "AUTOEXEC.Z8C",
                "simh/i.dsk",
                "romwbw/hd0.img",
                "tools/zde.com",
            ):
                p = card / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(b"data")

            removed = sd_catalog.prune_inactive(card, self.manifest)
            self.assertEqual(len(removed), 23)
            self.assertFalse((card / "games").exists())
            self.assertFalse((card / "dev/asm").exists())
            self.assertFalse((card / "dev/z80asm/greet.prg").exists())
            self.assertFalse((card / "dev/z80asm/z80ctrl.asm").exists())
            self.assertFalse((card / "zsdos").exists())
            self.assertFalse((card / "dev/fortran").exists())
            self.assertFalse((card / "tools/z80asm.com").exists())
            self.assertFalse((card / "tools/m80.com").exists())
            self.assertFalse((card / "tools/asm.com").exists())
            self.assertFalse((card / "tools/mac.com").exists())
            self.assertFalse((card / "tools/ed.com").exists())
            self.assertFalse((card / "tools/zxd.com").exists())
            self.assertFalse((card / "tools/lbrext36.cfg").exists())
            self.assertFalse((card / "TOOLS/ZDE.COM").exists())
            self.assertFalse((card / "AUTOEXEC.Z8C").exists())
            for retired in sd_catalog.RETIRED_FILES:
                self.assertFalse((card / retired).exists())
            self.assertTrue((card / "simh/i.dsk").is_file())
            self.assertTrue((card / "romwbw/hd0.img").is_file())
            self.assertTrue((card / "tools/zde.com").is_file())

    def test_sd_card_guide_compat_table_is_up_to_date(self):
        doc = ROOT / "docs/guides/sd-card.md"
        table = sd_catalog.render_compat_table(self.manifest, ROOT, self.romwbw)
        self.assertTrue(sd_catalog.check_doc_table(doc, table),
                        "Run: python3 -B firmware/scripts/sd_catalog.py --update-doc docs/guides/sd-card.md")

    def test_guest_build_preserves_dollar_filenames_in_scons(self):
        import types
        from unittest.mock import patch

        commands = []

        class FakeFS:
            def File(self, path):
                return ("FS_FILE", path)

        class FakeEnv:
            fs = FakeFS()

            def Scanner(self, **kwargs):
                return kwargs

            def Command(self, target, source, action, **kwargs):
                targets = target if isinstance(target, list) else [target]
                for t_node in targets:
                    commands.append((t_node, source))
                return list(targets)

            def Precious(self, nodes):
                pass

        fake_scons = types.ModuleType("SCons")
        fake_action_mod = types.ModuleType("SCons.Action")
        fake_action_mod.Action = lambda fn, desc=None: (fn, desc)
        with tempfile.TemporaryDirectory() as td, patch.dict(
            sys.modules, {"SCons": fake_scons, "SCons.Action": fake_action_mod}
        ):
            card = Path(td) / "sd-card"
            guest_build.register(FakeEnv(), ROOT / "firmware", "z80asm", card, zxcc="zxcc")

        exec_matches = [
            (target, source) for target, source in commands
            if isinstance(target, tuple) and target[1].endswith("$exec.com")
        ]
        self.assertEqual(len(exec_matches), 1)
        target, source = exec_matches[0]
        self.assertEqual(target, ("FS_FILE", str(card / "dev/hitechc/$exec.com")))
        self.assertEqual(source, ("FS_FILE", str(ROOT / "guest/RomWBW/Source/Images/d_hitechc/u0/$EXEC.COM")))

    def test_every_staged_directory_has_ascii_crlf_readme(self):
        import types
        from unittest.mock import patch

        staged = {}

        class FakeFS:
            def File(self, path):
                return ("FS_FILE", path)

        class FakeEnv:
            fs = FakeFS()

            def Scanner(self, **kwargs):
                return kwargs

            def Command(self, target, source, action, **kwargs):
                targets = target if isinstance(target, list) else [target]
                sources = source if isinstance(source, list) else [source]
                s_node = sources[0] if sources else None
                s_path = s_node[1] if isinstance(s_node, tuple) else s_node
                for t_node in targets:
                    t_path = t_node[1] if isinstance(t_node, tuple) else t_node
                    staged[Path(t_path)] = (s_path, action)
                return list(targets)

            def Precious(self, nodes):
                pass

        fake_scons = types.ModuleType("SCons")
        fake_action_mod = types.ModuleType("SCons.Action")
        fake_action_mod.Action = lambda fn, desc=None: (fn, desc)
        with tempfile.TemporaryDirectory() as td, patch.dict(
            sys.modules, {"SCons": fake_scons, "SCons.Action": fake_action_mod}
        ):
            card = Path(td) / "sd-card"
            guest_build.register(FakeEnv(), ROOT / "firmware", "z80asm", card, zxcc="zxcc")

        card_files = [p.relative_to(card) for p in staged if card in p.parents]
        self.assertIn(Path("dev/bbcbasic/bbcbasic.prg"), card_files)
        dirs = {Path(".")}
        for rel in card_files:
            self.assertEqual(rel.as_posix(), rel.as_posix().lower(),
                             f"Expected lowercase staged path: {rel}")
            dirs.update(rel.parents)
        self.assertGreaterEqual(len(dirs), 19)
        for rel_dir in sorted(dirs):
            readme = card / rel_dir / "readme.txt"
            self.assertIn(readme, staged, f"Missing readme.txt for {rel_dir}")
            src_path, action = staged[readme]
            self.assertIs(action[0], guest_build.copy_text_crlf,
                          f"{rel_dir}/readme.txt must be staged with CRLF")
            text = Path(src_path).read_text(encoding="ascii")
            self.assertTrue(text.strip(), f"Empty readme.txt: {src_path}")
            self.assertNotIn("\r", text, f"Expected LF in repo source: {src_path}")
            with tempfile.TemporaryDirectory() as out_dir:
                out = Path(out_dir) / "readme.txt"
                sd_catalog.copy_with_eol(src_path, out, crlf=True)
                raw = out.read_bytes()
                self.assertIn(b"\r\n", raw, f"Expected CRLF output: {rel_dir}")
                self.assertNotIn(b"\n", raw.replace(b"\r\n", b""), f"Lone LF in output: {rel_dir}")

    def test_guest_program_sources_and_include_scanner(self):
        import types
        from unittest.mock import patch

        guest = ROOT / "guest"
        for name in guest_build.EXAMPLES:
            self.assertEqual(guest_build.PROGRAM_SOURCES[name], Path("examples") / Path(name).with_suffix(".asm"))
            self.assertTrue((guest / guest_build.PROGRAM_SOURCES[name]).is_file())
        for name in guest_build.TESTS:
            self.assertEqual(guest_build.PROGRAM_SOURCES[name], Path("test") / Path(name).with_suffix(".asm"))
            self.assertTrue((guest / guest_build.PROGRAM_SOURCES[name]).is_file())
        self.assertEqual(guest_build.PROGRAM_SOURCES[guest_build.RUNTIME], Path("zsdos.asm"))
        self.assertTrue((guest / "zsdos.asm").is_file())

        scanners = []
        commands = []

        class FakeFS:
            def File(self, path):
                return ("FS_FILE", path)

        class FakeDir:
            def __init__(self, path):
                self.path = Path(path)

            def get_abspath(self):
                return str(self.path)

            def File(self, name):
                return ("DIR_FILE", str(self.path / name))

        class FakeNode:
            def __init__(self, path):
                self.path = Path(path)
                self.name = self.path.name
                self.dir = FakeDir(self.path.parent)

            def get_text_contents(self):
                return self.path.read_text(encoding="utf-8")

        class FakeEnv:
            fs = FakeFS()

            def Scanner(self, **kwargs):
                scanners.append(kwargs)
                return kwargs

            def Command(self, target, source, action, **kwargs):
                commands.append((target, source, action))
                return target if isinstance(target, list) else [target]

            def Precious(self, nodes):
                pass

        fake_scons = types.ModuleType("SCons")
        fake_action_mod = types.ModuleType("SCons.Action")
        fake_action_mod.Action = lambda fn, desc=None: (fn, desc)
        with tempfile.TemporaryDirectory() as td, patch.dict(
            sys.modules, {"SCons": fake_scons, "SCons.Action": fake_action_mod}
        ):
            card = Path(td) / "sd-card"
            guest_build.register(FakeEnv(), ROOT / "firmware", "z80asm", card, zxcc="zxcc")

        self.assertEqual(len(scanners), 1)
        self.assertEqual(scanners[0]["skeys"], [".asm"])
        scan = scanners[0]["function"]
        deps = scan(FakeNode(guest / "test/bdostest.asm"), FakeEnv(), ())
        self.assertEqual(deps, [
            ("FS_FILE", str(guest / "lib/z80ctrl.asm")),
            ("DIR_FILE", str(guest / "test/test_fixture.asm")),
        ])
        example_deps = scan(FakeNode(guest / "examples/greet.asm"), FakeEnv(), ())
        self.assertEqual(example_deps, [("FS_FILE", str(guest / "lib/z80ctrl.asm"))])

        bbc_out = str(guest / "build/bbcbasic/bbcbasic.prg")
        bbc_cmd = next(cmd for cmd in commands if cmd[0] == bbc_out)
        expected_sources = [
            *[("FS_FILE", str(guest / "bbcbasic/src" / f"{mod}.Z80"))
              for mod in guest_build.BBCBASIC_MODULES],
            "zxcc",
            ("FS_FILE", str(guest / "RomWBW/Tools/cpm/bin80/Z80ASM.COM")),
            ("FS_FILE", str(guest / "RomWBW/Tools/cpm/bin80/SLRNK.COM")),
        ]
        self.assertEqual(bbc_cmd[1], expected_sources)
        self.assertEqual(bbc_cmd[2][0], guest_build.assemble_bbcbasic)
        staged_bbc = next(cmd for cmd in commands if cmd[0] == str(card / "dev/bbcbasic/bbcbasic.prg"))
        self.assertEqual(staged_bbc[1], bbc_out)

    def test_z80ctrl_examples_staged_for_slr_z80asm(self):
        expected = {
            "examples/z80ctrl.asm",
            "examples/greet.z80",
            "examples/args.z80",
            "examples/cat.z80",
            "examples/ticks.z80",
            "examples/clock.z80",
            "examples/iox.z80",
        }
        entries = {dest: (src, mode) for dest, src, mode in
                   sd_catalog.iter_staged_entries(self.manifest, ROOT, self.romwbw)}
        self.assertTrue(expected <= entries.keys())
        for dest in expected:
            src, mode = entries[dest]
            self.assertEqual(mode, "z80asm", f"{dest} should use z80asm mode")
            with tempfile.TemporaryDirectory() as td:
                out = Path(td) / Path(dest).name
                sd_catalog.copy_with_eol(src, out, crlf=True, unquote_include=True)
                raw = out.read_bytes()
                self.assertIn(b"\r\n", raw, f"Expected CRLF in {dest}")
                self.assertNotIn(b"\n", raw.replace(b"\r\n", b""), f"Lone LF in {dest}")
                self.assertNotIn(b'include "z80ctrl.asm"', raw.lower())
                if dest != "examples/z80ctrl.asm":
                    self.assertIn(b"include z80ctrl.asm", raw.lower())

    def test_build_scripts_staged_with_crlf_and_trailing_newline(self):
        expected = {
            "examples/prgmake.z8c",
            "dev/z80asm/z80make.z8c",
            "dev/m80/m80make.z8c",
            "dev/drasm/asmmake.z8c",
            "dev/drasm/macmake.z8c",
            "dev/drasm/rmacmake.z8c",
            "dev/bascom/basmake.z8c",
            "dev/hitechc/cmake.z8c",
            "dev/hitechc/z8clib.z8c",
        }
        entries = {dest: (src, mode) for dest, src, mode in
                   sd_catalog.iter_staged_entries(self.manifest, ROOT, self.romwbw)}
        self.assertTrue(expected <= entries.keys())
        for dest in sorted(expected):
            src, mode = entries[dest]
            self.assertEqual(mode, "crlf", f"{dest} should use crlf mode")
            text = Path(src).read_text(encoding="ascii")
            self.assertTrue(text.endswith("\n"), f"{dest} must end with newline")
            self.assertNotIn("\r", text, f"Expected LF in repo source: {dest}")
            with tempfile.TemporaryDirectory() as td:
                out = Path(td) / Path(dest).name
                sd_catalog.copy_with_eol(src, out, crlf=True)
                raw = out.read_bytes()
                self.assertIn(b"\r\n", raw, f"Expected CRLF in {dest}")
                self.assertNotIn(b"\n", raw.replace(b"\r\n", b""), f"Lone LF in {dest}")

    def test_vendored_ccgames_archive_stages_and_rejects_bad_sha256(self):
        archives = list(sd_catalog.iter_staged_archives(self.manifest, ROOT))
        self.assertEqual(len(archives), 1)
        src, members, expected_sha = archives[0]
        self.assertEqual(src, ROOT / "guest/assets/ccgames.zip")
        self.assertEqual(len(members), 105)
        dests = {dest for dest, _ in members}
        self.assertNotIn("games/ccgames/file_id.diz", dests)
        self.assertFalse(any(d.startswith("games/ccgames/disk1/") or d.startswith("games/ccgames/disk2/")
                             for d in dests))
        self.assertIn("games/ccgames/ccgames.txt", dests)
        self.assertIn("games/ccgames/menu1.bas", dests)
        self.assertIn("games/ccgames/menu2.bas", dests)
        self.assertIn("games/ccgames/bagels.bas", dests)
        self.assertIn("games/ccgames/yahtzee.bas", dests)
        for dest in dests:
            sd_catalog.validate_fat_path(dest)
            self.assertEqual(dest, dest.lower())
        with tempfile.TemporaryDirectory() as td:
            card = Path(td)
            sd_catalog.stage_card(card, ROOT, self.romwbw, self.manifest, generated_disks=False)
            for dest in (
                "games/readme.txt",
                "games/ccgames/readme.txt",
                "games/ccgames/menu.bas",
                "games/ccgames/menu1.bas",
                "games/ccgames/menu2.bas",
                "games/ccgames/ccgames.txt",
                "games/ccgames/bagels.bas",
                "games/ccgames/yahtzee.bas",
                "dev/bbcbasic/licence.txt",
                "dev/bbcbasic/whatsnew.txt",
                "dev/bbcbasic/filetest.bbc",
                "dev/bbcbasic/readme.txt",
            ):
                self.assertTrue((card / dest).is_file(), f"Missing staged file: {dest}")
            menu_raw = (card / "games/ccgames/menu.bas").read_bytes()
            self.assertIn(b"\r\n", menu_raw)
            self.assertNotIn(b"\n", menu_raw.replace(b"\r\n", b""))
            bbc_readme = (card / "dev/bbcbasic/readme.txt").read_bytes()
            self.assertIn(b"\r\n", bbc_readme)
            self.assertNotIn(b"\n", bbc_readme.replace(b"\r\n", b""))
            self.assertFalse((card / "games/ccgames/file_id.diz").exists())
            self.assertFalse((card / "games/ccgames/disk1").exists())
            self.assertFalse((card / "games/ccgames/disk2").exists())
        bad_manifest = copy.deepcopy(self.manifest)
        cc_pkg = next(p for p in bad_manifest["packages"] if p["id"] == "ccgames")
        cc_pkg["archives"][0]["sha256"] = "0" * 64
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            list(sd_catalog.iter_staged_archives(bad_manifest, ROOT))
        with tempfile.TemporaryDirectory() as td, self.assertRaisesRegex(ValueError, "SHA-256"):
            sd_catalog.extract_archive(src, Path(td), members, expected_sha256="0" * 64)
        self.assertIsNotNone(expected_sha)

    def test_guest_build_register_without_stage_card_skips_catalog(self):
        import types
        from unittest.mock import patch

        class FakeEnv:
            def Scanner(self, **kwargs):
                return kwargs

            def Command(self, target, source, action, **kwargs):
                return target if isinstance(target, list) else [target]

            def Precious(self, nodes):
                pass

        def fail_catalog(*args, **kwargs):
            raise AssertionError("should not read catalog")

        fake_scons = types.ModuleType("SCons")
        fake_action_mod = types.ModuleType("SCons.Action")
        fake_action_mod.Action = lambda fn, desc=None: (fn, desc)
        with tempfile.TemporaryDirectory() as td, patch.dict(
            sys.modules, {"SCons": fake_scons, "SCons.Action": fake_action_mod}
        ), patch.object(sd_catalog, "iter_staged_entries", fail_catalog), patch.object(
            sd_catalog, "iter_staged_archives", fail_catalog
        ):
            binaries, staged = guest_build.register(
                FakeEnv(), ROOT / "firmware", "z80asm", Path(td) / "sd-card", stage_card=False
            )
        self.assertEqual(len(binaries), len(guest_build.PROGRAMS))
        self.assertEqual(staged, [])

    def test_native_language_bindings_staged_and_valid(self):
        import re

        expected = {
            "dev/tpascal/z80ctrl.inc": "crlf",
            "dev/hitechc/z80ctrl.h": "crlf",
            "dev/hitechc/z80ctrl.c": "crlf",
            "dev/hitechc/sysinfo.c": "crlf",
            "dev/hitechc/libz8c.lib": "binary",
            "dev/hitechc/z8clib.z8c": "crlf",
            "dev/z80asm/z80ctrl.inc": "crlf",
            "dev/z80asm/clock.z80": "crlf",
            "dev/m80/z80ctrl.mac": "crlf",
            "dev/m80/clock.mac": "crlf",
            "dev/drasm/z80ctrl.lib": "crlf",
            "dev/drasm/clock.asm": "crlf",
        }
        entries = {dest: (src, mode) for dest, src, mode in
                   sd_catalog.iter_staged_entries(self.manifest, ROOT, self.romwbw)}
        for dest, mode in expected.items():
            self.assertIn(dest, entries, f"Missing binding entry: {dest}")
            src, actual_mode = entries[dest]
            self.assertEqual(actual_mode, mode, f"Wrong mode for {dest}")
            self.assertGreater(src.stat().st_size, 0, f"Empty binding file: {dest}")

        # M80 truncates symbols to 6 characters and rejects colons on EQU.
        mac_text = (ROOT / "guest/sd_card/dev/m80/z80ctrl.mac").read_text(encoding="ascii")
        seen = {}
        for line in mac_text.splitlines():
            match = re.match(r"^([A-Za-z0-9_:$]+)\s+EQU\b", line, re.I)
            if not match:
                continue
            sym = match.group(1)
            self.assertNotIn(":", sym, f"Colon on M80 EQU: {sym}")
            self.assertLessEqual(len(sym), 6, f"M80 symbol > 6 chars: {sym}")
            key = sym[:6].upper()
            self.assertNotIn(key, seen, f"M80 6-char collision: {sym} vs {seen.get(key)}")
            seen[key] = sym
        self.assertGreater(len(seen), 50)


if __name__ == "__main__":
    unittest.main()
