#!/usr/bin/env python3
"""Completion generation is a build-host operation, including cross builds."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from project_context import source_root

ROOT = source_root(required=("cmake/generate_completion.cmake",))


class CompletionBuild(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="completion-build-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.generator = self.root / "native generator"
        self.generator.write_text("#!/bin/sh\nif [ \"$1\" = --version ]; then "
                                  "echo 'seshpeek 0.3.0'; else printf 'synthetic %s\\n' \"$2\"; fi\n")
        self.generator.chmod(0o700)
        self.output = self.root / "generated" / "completion"

    def generate(self, **changes):
        values = dict(COMPLETION_EXECUTABLE=self.generator, COMPLETION_OUTPUT=self.output,
                      COMPLETION_VERSION="seshpeek 0.3.0", COMPLETION_SHELL="bash")
        values.update(changes)
        return subprocess.run(["cmake", *(f"-D{key}={value}" for key, value in values.items()),
                               "-P", str(ROOT / "cmake" / "generate_completion.cmake")],
                              capture_output=True, text=True, timeout=20)

    def test_native_generator_and_all_shells(self):
        for shell in ("bash", "zsh", "fish"):
            result = self.generate(COMPLETION_SHELL=shell)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(self.output.read_text(), f"synthetic {shell}\n")

    def test_explicit_emulator_receives_both_invocations(self):
        emulator = self.root / "emulator"
        log = self.root / "calls"
        emulator.write_text(f"#!/bin/sh\nprintf 'call\\n' >> '{log}'\nexec \"$@\"\n")
        emulator.chmod(0o700)
        result = self.generate(COMPLETION_EMULATOR=emulator)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(log.read_text(), "call\ncall\n")

    def test_wrong_version_does_not_replace_output(self):
        self.output.parent.mkdir()
        self.output.write_text("prior completion\n")
        result = self.generate(COMPLETION_VERSION="seshpeek 999.0.0")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.output.read_text(), "prior completion\n")

    def test_failed_generator_preserves_output_and_cleans_temporary(self):
        self.output.parent.mkdir()
        self.output.write_text("prior completion\n")
        self.generator.write_text("#!/bin/sh\nif [ \"$1\" = --version ]; then "
                                  "echo 'seshpeek 0.3.0'; else echo incomplete; exit 2; fi\n")
        result = self.generate()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.output.read_text(), "prior completion\n")
        self.assertFalse(Path(str(self.output) + ".tmp").exists())

    def test_unknown_shell_rejected_without_output(self):
        self.assertNotEqual(self.generate(COMPLETION_SHELL="unknown").returncode, 0)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
