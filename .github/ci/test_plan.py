"""Dependency selection tests for the CI planner."""

import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import changes
import plan


def changed(**values):
    result = dict.fromkeys(changes.OUTPUTS, False)
    result.update(values)
    return result


class SelectTests(unittest.TestCase):
    def select(self, changed_paths, push=False, artifacts=None):
        calls = []
        artifacts = artifacts or {}

        def find(key):
            calls.append(key)
            return artifacts.get(key)

        selected = plan.select(changed_paths, push, find)
        return selected, calls

    def test_unrelated_change_selects_nothing(self):
        selected, calls = self.select(changed())
        self.assertFalse(selected["publish"])
        self.assertEqual({key for key in changes.OUTPUTS if selected[key]}, set())
        self.assertEqual(selected["reuse"], {})
        self.assertEqual(calls, [])

    def test_docs_change_on_pull_request_does_not_publish(self):
        selected, calls = self.select(changed(docs=True))
        self.assertTrue(selected["docs"])
        self.assertFalse(selected["publish"])
        self.assertFalse(selected["package"])
        self.assertEqual(calls, [])

    def test_docs_push_reuses_unchanged_package(self):
        selected, calls = self.select(changed(docs=True), push=True,
                                     artifacts={"package": 31})
        self.assertTrue(selected["docs"])
        self.assertTrue(selected["publish"])
        self.assertFalse(selected["package"])
        self.assertEqual(selected["reuse"], {"package": 31})
        self.assertEqual(calls, ["package"])

    def test_package_build_reuses_unchanged_components(self):
        changeset = changed(firmware=True, package=True, test_package=True)
        selected, calls = self.select(changeset, artifacts={"guest": 41, "romwbw": 42})
        self.assertTrue(selected["firmware"])
        self.assertFalse(selected["guest"])
        self.assertFalse(selected["romwbw"])
        self.assertTrue(selected["package"])
        self.assertTrue(selected["test_package"])
        self.assertEqual(selected["reuse"], {"guest": 41, "romwbw": 42})
        self.assertEqual(calls, ["guest", "romwbw"])

    def test_avr_flags_reuse_guest_and_romwbw_on_push(self):
        changeset = changes.classify_paths(["firmware/avr.ini"])
        artifacts = {"guest": 41, "romwbw": 42}
        selected, _ = self.select(changeset, push=True, artifacts=artifacts)
        self.assertEqual(selected["components"], ["firmware"])
        self.assertEqual(selected["reuse"], artifacts)
        self.assertFalse(selected["compare"])
        self.assertTrue(selected["test_package"])
        self.assertTrue(selected["publish"])
        self.assertEqual({job["task"] for job in selected["hosts"]},
                         {"firmware", "checks", "integration"})

    def test_missing_unchanged_components_rebuild_without_selecting_checks(self):
        changeset = changed(guest=True, package=True, test_package=True)
        selected, calls = self.select(changeset, artifacts={"romwbw": 7})
        self.assertTrue(selected["guest"])
        self.assertTrue(selected["firmware"])
        self.assertFalse(selected["checks"])
        self.assertFalse(selected["integration"])
        self.assertEqual({job["task"] for job in selected["hosts"]}, {"guest"})
        self.assertEqual(selected["reuse"], {"romwbw": 7})
        self.assertEqual(calls, ["firmware", "romwbw"])

    def test_harness_only_test_reuses_package_without_rebuilding_it(self):
        selected, calls = self.select(changed(integration=True, test_package=True),
                                      artifacts={"package": 55})
        self.assertTrue(selected["integration"])
        self.assertTrue(selected["test_package"])
        self.assertFalse(selected["package"])
        self.assertEqual(selected["reuse"], {"package": 55})
        self.assertEqual(calls, ["package"])

    def test_missing_harness_package_requests_package_build_and_test(self):
        selected, calls = self.select(changed(integration=True, test_package=True))
        self.assertTrue(selected["package"])
        self.assertTrue(selected["test_package"])
        self.assertTrue(selected["firmware"])
        self.assertTrue(selected["guest"])
        self.assertTrue(selected["romwbw"])
        self.assertFalse(selected["checks"])
        self.assertEqual(calls, ["package", "firmware", "guest", "romwbw"])

    def test_missing_docs_for_push_publication_requests_docs_build(self):
        selected, calls = self.select(changed(package=True, firmware=True,
                                             test_package=True), push=True,
                                      artifacts={"guest": 21, "romwbw": 22})
        self.assertTrue(selected["publish"])
        self.assertTrue(selected["docs"])
        self.assertTrue(selected["package"])
        self.assertEqual(selected["reuse"], {"guest": 21, "romwbw": 22})
        self.assertEqual(calls, ["docs", "guest", "romwbw"])

    def test_push_package_change_reuses_docs_or_rebuilds_if_missing(self):
        changed_package = changed(romwbw=True, package=True, test_package=True)
        selected, calls = self.select(changed_package, push=True,
                                      artifacts={"docs": 63, "guest": 64, "firmware": 65})
        self.assertTrue(selected["publish"])
        self.assertFalse(selected["docs"])
        self.assertTrue(selected["package"])
        self.assertEqual(selected["reuse"], {"docs": 63, "guest": 64, "firmware": 65})
        self.assertEqual(calls, ["docs", "firmware", "guest"])

        selected, calls = self.select(changed_package, push=True,
                                      artifacts={"firmware": 65, "guest": 64})
        self.assertTrue(selected["docs"])
        self.assertTrue(selected["publish"])
        self.assertEqual(selected["reuse"], {"firmware": 65, "guest": 64})
        self.assertEqual(calls, ["docs", "firmware", "guest"])

    def test_push_is_the_only_way_to_publish_docs_or_package(self):
        for paths in (changed(docs=True), changed(package=True, firmware=True)):
            with self.subTest(paths=paths):
                selected, _ = self.select(paths, push=False,
                                          artifacts={"guest": 1, "romwbw": 2, "docs": 3})
                self.assertFalse(selected["publish"])


class NativeRomWBWTests(unittest.TestCase):
    def test_build_and_boot_inputs_run_on_both_platforms(self):
        for path in ("guest/RomWBW", "firmware/scripts/romwbw.py",
                     "firmware/test/integration/romwbw.py"):
            with self.subTest(path=path):
                jobs = plan.native_jobs(changes.classify_paths([path]))
                self.assertEqual({(j["os"], j["env"], j["checkout"])
                                  for j in jobs if j["task"] == "romwbw"}, {
                    ("macos-latest", "host", "z80ctrl"),
                    ("windows-latest", "host-win", "z80ctrl checkout"),
                })

    def test_windows_specific_inputs_skip_macos(self):
        for path in ("firmware/scripts/python3.c", "firmware/scripts/mingw/config.h"):
            with self.subTest(path=path):
                jobs = plan.native_jobs(changes.classify_paths([path]))
                self.assertEqual([j["os"] for j in jobs if j["task"] == "romwbw"],
                                 ["windows-latest"])


class HistoryTests(unittest.TestCase):
    @patch("plan.api", return_value={"workflow_runs": []})
    def test_no_baseline_runs_full_suite(self, api):
        tasks = plan.resolve(True, 1)
        self.assertEqual(tasks["components"], ["firmware", "guest", "romwbw"])
        self.assertEqual(len(tasks["hosts"]), 9)
        self.assertTrue(tasks["publish"])
        api.assert_called_once()

    @patch("plan.changes_since")
    @patch("plan.api")
    def test_skip_expired_untrusted_and_stale_artifacts(self, api, since):
        runs = [{"id": n, "head_sha": str(n), "run_number": n} for n in (9, 5, 4, 3)]
        artifacts = [{"workflow_run": {"id": n}, "expired": n == 5}
                     for n in (9, 7, 5, 4, 3)]
        api.side_effect = [{"workflow_runs": runs}, {"artifacts": artifacts}]
        since.side_effect = {"5": changed(docs=True), "4": changed(package=True),
                             "3": changed(docs=True)}.__getitem__
        tasks = plan.resolve(True, 8)
        self.assertEqual(tasks["reuse"], {"package": 3})
        self.assertEqual(tasks["components"], [])
        self.assertEqual(tasks["hosts"], [])
        history = api.call_args_list[0].args[0]
        for query in ("branch=master", "event=push", "status=success"):
            self.assertIn(query, history)


class ManualNativeTests(unittest.TestCase):
    def test_select_native_defaults_return_all_nine_jobs(self):
        for runner, task in (("all", "all"), ("", "")):
            with self.subTest(runner=runner, task=task):
                jobs = plan.select_native(runner, task)
                self.assertEqual(len(jobs), 9)
                self.assertEqual(sum(1 for j in jobs if j["os"] == "windows-latest"), 5)
                self.assertEqual(sum(1 for j in jobs if j["os"] == "macos-latest"), 4)
                self.assertEqual(
                    [j for j in jobs if j["checkout"] == "z80ctrl"],
                    [{"task": "romwbw", "os": "macos-latest", "env": "host", "checkout": "z80ctrl"}],
                )

    def test_select_native_filters_by_os_and_task(self):
        win = plan.select_native("windows-latest", "all")
        self.assertEqual(len(win), 5)
        self.assertTrue(all(j["os"] == "windows-latest" for j in win))

        mac = plan.select_native("macos-latest", "all")
        self.assertEqual(len(mac), 4)
        self.assertTrue(all(j["os"] == "macos-latest" for j in mac))

        romwbw = plan.select_native("all", "romwbw")
        self.assertEqual({j["os"] for j in romwbw}, {"windows-latest", "macos-latest"})

        self.assertEqual(plan.select_native("macos-latest", "firmware"), [])

    def test_main_native_writes_jobs_to_github_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            output_file = Path(tmp) / "github_output"
            with patch.dict(os.environ, {"GITHUB_OUTPUT": str(output_file)}):
                plan.main(["--native", "--os", "macos-latest", "--task", "integration"])
            text = output_file.read_text(encoding="utf-8")
            self.assertTrue(text.startswith("jobs="))
            jobs = json.loads(text[len("jobs="):])
            self.assertEqual(jobs, [{
                "task": "integration",
                "os": "macos-latest",
                "env": "host",
                "checkout": "z80ctrl checkout",
            }])


if __name__ == "__main__":
    unittest.main()
