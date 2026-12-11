#!/usr/bin/env python3
"""Record the real GCC driver expansion, linker trace and map (portable only)."""
import json
import hashlib
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

def canonical_dependencies(text):
    """Keep every per-object dependency; omit build-time mtimes/completion order."""
    records = {}
    target = None
    dependencies = []
    expected = 0

    def finish():
        if target is not None:
            if len(dependencies) != expected:
                raise ValueError('Ninja dependency count mismatch: ' + target)
            records[target] = (expected, tuple(dependencies))

    for line in text.splitlines():
        if not line:
            continue
        if line.startswith('    '):
            if target is None or not line[4:]:
                raise ValueError('Ninja dependency without an object')
            dependencies.append(line[4:])
            continue
        finish()
        match = re.fullmatch(r'(.+): #deps (\d+), deps mtime \d+ \(VALID\)', line)
        if not match:
            raise ValueError('Invalid or stale Ninja dependency record: ' + line)
        target, count = match.groups()
        if target in records:
            raise ValueError('Duplicate Ninja dependency object: ' + target)
        expected, dependencies = int(count), []
    finish()
    if not records:
        raise ValueError('Empty Ninja dependency capture')
    return ''.join(f'{name}: #deps {count} (VALID)\n' +
                   ''.join('    ' + dependency + '\n' for dependency in deps) + '\n'
                   for name, (count, deps) in sorted(records.items()))


def main():
    destination = Path(sys.argv[1])
    destination.mkdir(parents=True, exist_ok=True)
    tool = Path(__file__).resolve()
    (destination / 'capture-tool.json').write_text(json.dumps({
        'path': str(tool), 'sha256': hashlib.sha256(tool.read_bytes()).hexdigest()
    }, indent=2) + '\n')
    command = sys.argv[2:] + ["-save-temps=obj"]
    probe = subprocess.run(command + ["-###"], text=True, capture_output=True, check=True)
    (destination / "driver-expansion.txt").write_text(probe.stderr)
    expanded = [shlex.split(line) for line in probe.stderr.splitlines()
                if line.lstrip().startswith(('"/', '/'))]
    linker = next(args for args in expanded if 'collect2' in args[0] or args[0].endswith('/ld'))
    (destination / "ld-command.json").write_text(json.dumps(linker, indent=2) + "\n")
    actual = command + ["-Wl,-t", "-Wl,-Map=" + str(destination / "link.map")]
    (destination / "link-command.json").write_text(json.dumps(actual, indent=2) + "\n")
    result = subprocess.run(actual, text=True, capture_output=True, env=os.environ | {"NIX_DEBUG": "1"})
    (destination / "link-trace.txt").write_text(result.stdout)
    (destination / "link-stderr.txt").write_text(result.stderr)
    if result.returncode == 0 and Path('build.ninja').exists():
        dependencies = subprocess.run(['ninja', '-t', 'deps'], text=True, capture_output=True, check=True)
        (destination / 'header-dependencies.txt').write_text(canonical_dependencies(dependencies.stdout))
    sys.stdout.write(result.stdout)
    sys.stderr.write(result.stderr)
    return result.returncode


if __name__ == '__main__':
    sys.exit(main())
