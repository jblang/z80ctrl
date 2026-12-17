"""Exercise agent checks in disposable repositories, including dirty starts."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import edits
from edits import check_style


POST = "docs/blog/2018-05-20-post.md"
SAMPLES = "docs/developer/writing-samples.md"


class EditTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.git("init", "-q")
        self.write("docs/guides/first.md", "Unrelated [inline](link).\n")
        self.write(POST, "Original article.\n")
        self.write("other", "original")
        self.commit()

    def git(self, *args):
        subprocess.run(["git", *args], cwd=self.root, check=True)

    def commit(self):
        self.git("add", ".")
        self.git("-c", "user.name=Test", "-c", "user.email=test@example.org",
                 "commit", "-qm", "test")

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def run_check(self, *args, error=None):
        result = subprocess.run([sys.executable, "-B", edits.__file__, *args],
                                cwd=self.root, env=dict(os.environ, TMPDIR=str(self.root.parent)),
                                capture_output=True, text=True)
        if error:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(error, result.stderr)
        else:
            self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.strip()

    def start(self, *args):
        task = self.run_check("--start", *args)
        self.addCleanup(Path(task).unlink)
        return task

    def test_protected_paths_need_explicit_approval(self):
        for name in (SAMPLES, POST):
            self.run_check("--start", "./" + name, error="permission")
            self.start(name, "--approved", name)
        self.run_check("--start", "docs/../AGENTS.md", error="relative filename")

    def test_style_guides_follow_ordinary_scope_rules(self):
        guides = ("docs/developer/style-guide.md", "docs/developer/coding-style.md")
        task = self.start(*guides)
        for name in guides:
            self.write(name, "Updated conventions")
        self.run_check("--task", task)
        self.write(SAMPLES, "Changed without permission")
        self.run_check("--task", task, error="Outside task scope: " + SAMPLES)

    def test_unchanged_dirty_files_and_new_out_of_scope_edits(self):
        self.write("other", "staged")
        self.git("add", "other")
        self.write("other", "unstaged")
        self.write("my notes", "untracked")
        self.run_check("--start", "other", error="permission")
        task = self.start("new file")
        self.write("new file", "needed")
        self.run_check("--task", task)
        self.write("my notes", "overwritten")
        self.run_check("--task", task, error="my notes")
        self.git("add", "other")
        self.run_check("--task", task, "--approved", "my notes", error="other")

    def test_rename_and_untracked_files(self):
        task = self.start("target")
        self.git("mv", "other", "target")
        self.write("extra", "")
        self.run_check("--task", task, error="extra, other")
        self.run_check("--task", task, "--approved", "extra", "--approved", "other")

    def test_approved_dirty_guide_uses_starting_lines(self):
        name = "docs/guides/first.md"
        original = "Existing [inline](link).\n"
        self.write(name, original)
        task = self.start(name, "--approved", name)
        self.write(name, original + "More text.\n")
        self.run_check("--task", task)
        self.write(name, original + "New [inline](link).\n")
        self.run_check("--task", task, error=f"{name}:2:")

    def test_follow_up_recognizes_only_matching_verified_edits(self):
        index = "docs/developer/plans/README.md"
        first = self.start(index, "other")
        self.write(index, "new plan")
        self.write("other", "changed")
        self.run_check("--start", index, "--previous", first, error="successfully checked")
        self.run_check("--task", first)
        self.run_check("--start", index, error="permission")
        second = self.start(index, "--previous", first)
        self.write(index, "next plan")
        self.run_check("--task", second)
        self.start(index, "--previous", second)
        self.write(index, "user addition")
        self.run_check("--start", index, "--previous", second, error="permission")
        self.git("add", "other")
        self.run_check("--start", "other", "--previous", second, error="permission")
        self.run_check("--task", second, error="Outside task scope: other")

    def test_previous_approval_does_not_transfer(self):
        self.write("other", "user work")
        first = self.start("other", SAMPLES, "--approved", "other", "--approved", SAMPLES)
        self.write("other", "user work plus my edit")
        self.write(SAMPLES, "approved edit")
        self.run_check("--task", first)
        for name in ("other", SAMPLES):
            self.run_check("--start", name, "--previous", first, error="permission")

    def test_failed_check_or_new_commit_cannot_authorize_a_follow_up(self):
        first = self.start("guest/test.asm")
        self.write("guest/test.asm", "\tret")
        self.run_check("--task", first, error="spaces")
        self.run_check("--start", "guest/test.asm", "--previous", first, error="successfully checked")
        self.write("guest/test.asm", "    ret")
        self.run_check("--task", first)
        self.commit()
        self.run_check("--start", "guest/test.asm", "--previous", first, error="same revision")

    def test_check_only_new_guide_lines_even_after_commit(self):
        name = "docs/guides/first.md"
        self.write(name, "Unrelated [inline](link).\n" + "x" * 80 + "\n")
        self.commit()
        self.run_check("--base", "HEAD^", error=f"{name}:2: wrap")
        self.run_check()

    def test_new_guide_and_assembly(self):
        self.write("docs/hardware/new.md", "See [this](example).\n")
        self.run_check(error="reference-style")
        self.write("docs/hardware/new.md", "See [this].\n\n[this]: " + "x" * 90)
        self.write("guest/new.asm", "\tret\n")
        self.run_check(error="spaces")
        self.write("guest/new.asm", "        ret\n")
        self.run_check()

    def test_blog_revisions_pass_local_and_ci_style_checks(self):
        self.write(POST, "Revised article with [a link](../guides/first.md).\n")
        self.run_check()
        self.commit()
        self.run_check("--base", "HEAD^")

    def test_blog_edits_require_approval_for_each_task(self):
        other = self.start("other")
        task = self.start(POST, "--approved", POST)
        self.write(POST, "Revised article.\n")
        self.run_check("--task", other, error="Outside task scope: " + POST)
        self.run_check("--task", task)
        self.run_check("--start", POST, "--previous", task, error="permission")

    def test_blog_scope_matches_the_sidebar_regardless_of_date(self):
        for name in ("docs/blog/2099-01-01-post.md", "docs/blog/undated.md"):
            self.run_check("--start", name, error="permission")
        self.start("docs/blog/README.md", "docs/drafts/post.md")


class StyleTests(unittest.TestCase):
    def errors(self, name, after, before=""):
        return list(check_style.errors(name, before.splitlines(), after.splitlines()))

    def test_examples_and_tables(self):
        text = "\n".join(["~~~sh", "[literal](example)", "x" * 100, "~~~",
                          "    [code](example)", "| " + "x" * 100 + " |",
                          "`[literal](example)`", "https://example.org/" + "x" * 80])
        self.assertFalse(self.errors("docs/guides/test.md", text))
        self.assertFalse(check_style.applies("docs/developer/plans/test.md"))

    def test_definitions_follow_prose(self):
        name = "docs/guides/test.md"
        text = "See [this].\n\n[this]:\n  https://example.org/guide\n"
        self.assertFalse(self.errors(name, text))
        self.assertTrue(self.errors(name, text + "\nMore text.", text))

    def test_adaptation_fences(self):
        good = "; BEGIN z80ctrl: time ----\n    ret\n; END z80ctrl: time ------"
        self.assertFalse(self.errors("guest/zsdos.asm", good))
        self.assertTrue(self.errors("guest/zsdos.asm", good + "\n    ret"))
        self.assertTrue(self.errors("guest/test.asm", good.replace("time", "date", 1)))

    def test_command_aliases(self):
        rows = ('CMD("copy", 2, 2, "", "copy", cli_copy)\n'
                'CMD("cp", 2, 2, "", "", cli_copy)')
        name = "firmware/src/cli_commands.h"
        self.assertFalse(self.errors(name, rows))
        self.assertTrue(self.errors(name, rows.replace("cli_copy", "cli_dup")))
