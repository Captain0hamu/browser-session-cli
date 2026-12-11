#!/usr/bin/env python3
"""Record the real GCC driver expansion, linker trace and map (portable only)."""
import json
import hashlib
import os
from pathlib import Path
import shlex
import subprocess
import sys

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
    (destination / 'header-dependencies.txt').write_text(dependencies.stdout)
sys.stdout.write(result.stdout)
sys.stderr.write(result.stderr)
sys.exit(result.returncode)
