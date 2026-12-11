"""Synthetic tests for deterministic, lossless Ninja dependency capture."""
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('capture_link', Path(__file__).resolve().parents[1] / 'cmake/capture_link.py')
capture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(capture)


def record(target, dependencies, timestamp=1):
    return (f'{target}: #deps {len(dependencies)}, deps mtime {timestamp} (VALID)\n' +
            ''.join('    ' + path + '\n' for path in dependencies) + '\n')


class CaptureTests(unittest.TestCase):
    def test_mtime_and_parallel_completion_order_do_not_change_capture(self):
        first = record('b.o', ['/build/b.c', '/nix/store/synthetic/include/h.h'], 123)
        second = record('a.o', ['/build/a.c'], 456)
        changed = record('a.o', ['/build/a.c'], 999) + record('b.o', ['/build/b.c', '/nix/store/synthetic/include/h.h'], 888)
        self.assertEqual(capture.canonical_dependencies(first + second), capture.canonical_dependencies(changed))

    def test_per_object_dependency_order_duplicates_and_spaces_preserved(self):
        paths = ['/build/source with spaces/a.c', '/header/z.h', '/header/a.h', '/header/z.h']
        actual = capture.canonical_dependencies(record('object with spaces.o', paths))
        self.assertEqual(actual, 'object with spaces.o: #deps 4 (VALID)\n' + ''.join('    ' + p + '\n' for p in paths) + '\n')

    def test_changed_dependency_is_not_normalized_away(self):
        self.assertNotEqual(capture.canonical_dependencies(record('a.o', ['/one.h'])),
                            capture.canonical_dependencies(record('a.o', ['/two.h'])))

    def test_rejects_empty_stale_malformed_duplicate_and_count_mismatch(self):
        valid = record('a.o', ['/a.h'])
        for text in ('', '\n', '    /a.h\n', valid.replace('(VALID)', '(STALE)'),
                     valid.replace('#deps 1', '#deps 2'), valid + valid,
                     valid + 'unrecognized record\n', valid.replace('mtime 1', 'mtime x')):
            with self.subTest(text=text), self.assertRaises(ValueError):
                capture.canonical_dependencies(text)


if __name__ == '__main__':
    unittest.main()
