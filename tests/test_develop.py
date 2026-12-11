#!/usr/bin/env python3
"""Synthetic, offline guards for the real application bootstrap and local runner."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

VERIFICATION = Path(__file__).resolve().parents[1]
SOURCE = Path(os.environ["SESHPEEK_SOURCE_DIR"])


class DevelopTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="develop synthetic ")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.source = self.root / "application with spaces"
        self.source.mkdir()
        shutil.copy2(SOURCE / "dev", self.source / "dev")
        self.verification = self.root / "verification with spaces"
        self.verification.mkdir()
        (self.verification / "tools").mkdir()
        (self.verification / "interface.json").write_text('{"interface_version": 1}\n')
        shutil.copy2(VERIFICATION / "tools/develop.sh", self.verification / "tools/develop.sh")
        (self.verification / "tools/build-release.py").write_text(
            "import pathlib, sys\n"
            "p = pathlib.Path(sys.argv[sys.argv.index('--output-file') + 1])\n"
            "p.parent.mkdir(parents=True, exist_ok=True)\n"
            "p.write_text('# synthetic installer\\n')\n")
        (self.source / "CMakeLists.txt").write_text('''cmake_minimum_required(VERSION 3.20)
project(synthetic NONE)
include(CTest)
if(NOT BUILD_TESTING OR NOT EXISTS "$ENV{SESHPEEK_INSTALLER}")
  message(FATAL_ERROR "Missing external test/installer contract")
endif()
include("${BSESS_VERIFICATION_DIR}/cmake/register_tests.cmake")
''')
        (self.verification / "cmake").mkdir()
        (self.verification / "cmake/register_tests.cmake").write_text(
            'add_test(NAME synthetic-tui COMMAND "${CMAKE_COMMAND}" -E true)\n')
        self.env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
        self.env.pop("IN_NIX_SHELL", None)
        self.env.pop("BSESS_TEST_PYTHON", None)

    def command(self, *argv, ok=True, cwd=None):
        result = subprocess.run(argv, cwd=cwd or self.root, env=self.env,
                                capture_output=True, text=True)
        if ok:
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        return result

    def dev(self, *args, ok=True):
        return self.command("sh", str(self.source / "dev"), *args, ok=ok)

    def git(self, root, *args):
        return self.command("git", "-C", str(root), *args).stdout.strip()

    def pin(self, value):
        (self.source / "verification.json").write_text(json.dumps(
            {"schema_version": 1, "protocol": 1, "verification_commit": value}))

    def local_remote(self):
        self.git(self.verification, "init", "-q")
        self.git(self.verification, "add", ".")
        self.git(self.verification, "-c", "user.name=Synthetic", "-c",
                 "user.email=synthetic@example.test", "commit", "-qm", "fixture")
        pin = self.git(self.verification, "rev-parse", "HEAD")
        self.pin(pin)
        cache = self.source / ".cache/verification"
        cache.mkdir(parents=True)
        self.git(cache, "init", "-q")
        self.git(cache, "remote", "add", "origin", str(self.verification))
        return cache, pin

    def test_local_pin_fetch_without_network(self):
        cache, pin = self.local_remote()
        result = self.dev("test", "--test", "synthetic-tui")
        self.assertIn("UNVERIFIED", result.stderr)
        self.assertEqual(self.git(cache, "rev-parse", "HEAD"), pin)
        self.command("git", "-C", str(cache), "symbolic-ref", "-q", "HEAD", ok=False)
        self.dev("test", "--test", "synthetic-tui")

    def test_override_dirty_and_separate_sanitizer(self):
        (self.source / "uncommitted.txt").write_text("synthetic edit")
        before = (self.verification / "tools/develop.sh").read_bytes()
        self.dev("test", "--verification", str(self.verification))
        self.dev("test", "--verification", str(self.verification), "--sanitize")
        for variant, flag in (("normal", "OFF"), ("sanitize", "ON")):
            build = self.source / "build-dev/host" / variant
            self.assertIn("BSESS_SANITIZE:UNINITIALIZED=" + flag,
                          (build / "CMakeCache.txt").read_text())
            self.assertTrue((build / "generated/install.sh").is_file())
            self.assertFalse((build / "verification-evidence.json").exists())
        self.assertEqual((self.verification / "tools/develop.sh").read_bytes(), before)

    def test_selector_no_tests_is_failure(self):
        self.dev("test", "--verification", str(self.verification),
                 "--test", "no-such-test", ok=False)

    def test_override_never_checks_out_manifest_pin(self):
        _, pin = self.local_remote()
        self.pin("0" * 40)
        (self.verification / "uncommitted").write_text("synthetic")
        before = self.git(self.verification, "status", "--porcelain", "--untracked-files=all")
        self.dev("test", "--verification", str(self.verification))
        self.assertEqual(self.git(self.verification, "rev-parse", "HEAD"), pin)
        self.assertEqual(self.git(self.verification, "status", "--porcelain", "--untracked-files=all"), before)

    def test_uncommitted_registry_edit_is_used(self):
        registry = self.verification / "cmake/register_tests.cmake"
        self.dev("test", "--verification", str(self.verification))
        registry.write_text('add_test(NAME edited COMMAND "${CMAKE_COMMAND}" -E false)\n')
        result = self.dev("test", "--verification", str(self.verification), "--test", "edited", ok=False)
        self.assertIn("edited", result.stdout)

    def test_build_symlink_rejected_without_writing_target(self):
        target = self.root / "foreign"
        target.mkdir()
        (self.source / "build-dev").symlink_to(target)
        self.dev("test", "--verification", str(self.verification), ok=False)
        self.assertEqual(list(target.iterdir()), [])

    def test_invalid_manifest_fails_before_fetch(self):
        self.pin("not-a-sha")
        self.dev("test", ok=False)
        self.assertFalse((self.source / ".cache/verification").exists())

    def test_cached_edits_are_not_overwritten_on_pin_change(self):
        cache, pin = self.local_remote()
        self.dev("test")
        (cache / "local-edit").write_text("synthetic")
        self.pin("0" * 40)
        result = self.dev("test", ok=False)
        self.assertIn("has edits", result.stderr)
        self.assertEqual(self.git(cache, "rev-parse", "HEAD"), pin)
        self.assertEqual((cache / "local-edit").read_text(), "synthetic")

    def test_branch_is_not_switched_on_pin_change(self):
        cache, pin = self.local_remote()
        self.dev("test")
        self.git(cache, "switch", "-c", "contributor")
        self.pin("0" * 40)
        self.assertIn("contributor branch", self.dev("test", ok=False).stderr)
        self.assertEqual(self.git(cache, "rev-parse", "HEAD"), pin)

    def test_symlink_cache_rejected(self):
        self.pin("0" * 40)
        (self.source / ".cache").mkdir()
        (self.source / ".cache/verification").symlink_to(self.verification)
        self.assertIn("symlink", self.dev("test", ok=False).stderr)

    def test_symlink_entrypoint(self):
        link = self.root / "dev link"
        link.symlink_to(self.source / "dev")
        self.command("sh", str(link), "test", "--verification", str(self.verification))

    def test_demo_argument_forwarding(self):
        (self.verification / "tools/demo.py").write_text(
            "import json, sys\nprint(json.dumps(sys.argv[1:]))\n")
        result = self.dev("demo", "--verification", str(self.verification),
                          "--binary", "binary with spaces")
        self.assertEqual(json.loads(result.stdout), ["--binary", "binary with spaces"])

    def test_nix_dispatch_no_application_override(self):
        bin_dir = self.root / "bin"
        bin_dir.mkdir()
        nix = bin_dir / "nix"
        nix.write_text('#!/usr/bin/env python3\nimport json, sys\nprint(json.dumps(sys.argv[1:]))\n')
        nix.chmod(0o755)
        self.env["PATH"] = str(bin_dir) + os.pathsep + self.env["PATH"]
        argv = json.loads(self.dev("test", "--nix", "--verification",
                                  str(self.verification), "--test", "tui").stdout)
        self.assertEqual(argv[:4], ["develop", f"path:{self.verification}#tests",
                                   "--no-write-lock-file", "-c"])
        self.assertNotIn("--override-input", argv)
        self.assertEqual(argv[argv.index("--test") + 1], "tui")


if __name__ == "__main__":
    unittest.main()
