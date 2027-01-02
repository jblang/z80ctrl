"""Focused dependency tests for the changed-path classifier."""

import unittest
from unittest.mock import patch

import changes


def enabled(paths):
    return {name for name, value in changes.classify_paths(paths).items() if value}


class ClassifyPathsTests(unittest.TestCase):
    def test_empty_change_set_runs_nothing(self):
        self.assertEqual(enabled([]), set())

    def test_docs_only_does_not_run_builds(self):
        self.assertEqual(enabled(["docs/guides/host integration.md"]), {"docs"})

    def test_readmes_in_build_trees_only_run_pages(self):
        for path in ("guest/README.md", "firmware/test/README.md",
                     "firmware/lib/README"):
            with self.subTest(path=path):
                self.assertEqual(enabled([path]), {"docs"})

    def test_firmware_source_reaches_binary_and_runtime_consumers(self):
        self.assertEqual(enabled(["firmware/lib/bus/memory.c"]), {
            "firmware", "checks", "integration", "package", "test_package",
            "audit", "docs",
        })

    def test_platformio_entry_points_cover_both_environment_files(self):
        avr = enabled(["firmware/avr.ini"])
        host = enabled(["firmware/host.ini"])
        self.assertEqual(avr, enabled(["firmware/lib/bus/memory.c"]))
        self.assertEqual(host, enabled(["firmware/scripts/targets.py"]))
        self.assertTrue({"guest", "compare", "romwbw", "native_romwbw"} <= host)
        self.assertNotIn("firmware", host)
        for path in ("platformio.ini", "firmware/platformio.ini"):
            with self.subTest(path=path):
                self.assertEqual(enabled([path]), avr | host)

    def test_host_mock_change_is_not_an_integration_harness_change(self):
        for path in ("firmware/test/dma_mock_test.c", "firmware/test/host_cases.py"):
            with self.subTest(path=path):
                self.assertEqual(enabled([path]), {"checks"})

    def test_board_runner_runs_checks_without_hardware(self):
        for path in ("run_board.py", "test_board.py", "test_sd_catalog.py",
                     "rev6/media.py", "rev6/update.py"):
            with self.subTest(path=path):
                self.assertEqual(enabled(["firmware/test/" + path]), {"checks"})

    def test_disassembler_fixture_runs_without_rebuilding_the_package(self):
        for path in ("firmware/test/fixtures/z80ops.asm", "firmware/test/integration/disasm.py"):
            with self.subTest(path=path):
                self.assertEqual(enabled([path]), {"integration"})

    def test_harness_change_runs_native_and_packaged_integration(self):
        for name in ("board adapter.c", "build.py"):
            with self.subTest(name=name):
                self.assertEqual(enabled(["firmware/test/integration/" + name]), {
                    "integration", "test_package", "native_romwbw",
                })

    def test_catalog_and_sd_card_inputs_trigger_guest_and_package(self):
        for path in ("firmware/scripts/sd_catalog.py", "firmware/scripts/sd_catalog.json",
                     "guest/sd_card/autoexec.z8c"):
            with self.subTest(path=path):
                self.assertEqual(enabled([path]), {
                    "guest", "integration", "package", "test_package",
                })

    def test_guest_assembly_reaches_compare_staging_and_consumers(self):
        self.assertEqual(enabled(["guest/example with spaces.asm"]), {
            "compare", "guest", "integration", "package", "test_package",
        })

    def test_submodule_pointer_change_reaches_linux_and_native_romwbw_builds(self):
        self.assertEqual(enabled(["guest/RomWBW"]), {
            "romwbw", "native_romwbw", "package", "test_package", "guest",
        })
        self.assertEqual(enabled(["guest/bbcbasic"]), {
            "guest", "integration", "package", "test_package",
        })

    def test_primary_workflow_and_classifier_changes_run_everything(self):
        for path in (".github/workflows/ci.yml", ".github/ci/changes.py"):
            with self.subTest(path=path):
                self.assertEqual(enabled([path]), set(changes.OUTPUTS))

    def test_native_workflow_requests_only_native_job(self):
        self.assertEqual(enabled([".github/workflows/native.yml"]), {"native"})

    def test_package_format_change_rebuilds_firmware_record_and_zip(self):
        self.assertEqual(enabled([".github/ci/package.py"]), {"firmware", "package", "test_package"})

    def test_doxygen_and_pages_have_independent_inputs(self):
        self.assertEqual(enabled(["docs/audit_doxygen.py"]), {"audit"})
        self.assertEqual(enabled(["firmware/doxygen-main.dox"]), {"docs", "audit"})
        self.assertEqual(enabled(["hardware/board.pdf"]), {"docs"})
        self.assertEqual(enabled(["hardware/board.kicad_pcb"]), set())

    def test_shared_inputs(self):
        self.assertEqual(enabled(["firmware/scripts/python3.c"]), {"win_launcher"})
        self.assertEqual(enabled(["firmware/test/integration/romwbw.py"]),
                         {"native_romwbw", "test_package"})
        self.assertEqual(enabled(["guest/assets/SIMHBOOT.BIN"]), {
            "checks", "guest", "integration", "docs", "package", "test_package",
        })


class GitPathTests(unittest.TestCase):
    @patch("changes.subprocess.check_output", return_value=b"one path\0two\nlines\0")
    def test_git_diff_uses_nul_delimiters_and_no_rename_detection(self, run):
        self.assertEqual(changes.changed_paths("BASE"), ["one path", "two\nlines"])
        run.assert_called_once_with([
            "git", "diff", "--name-only", "--no-renames", "-z", "BASE", "HEAD",
        ])


if __name__ == "__main__":
    unittest.main()
