#!/usr/bin/env python3
"""Synthetic release-build contracts, not real artifact compatibility evidence."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='release-', dir='/tmp/opencode' if Path('/tmp/opencode').is_dir() else None)
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.project = self.base / 'project'
        (self.project / 'tools').mkdir(parents=True)
        for name in ('install.sh.in', 'tools/build-release.py'):
            shutil.copyfile(ROOT / name, self.project / name)
        self.config = {
            'schema_version': 1, 'name': 'seshpeek', 'legacy_name': 'bsess',
            'version': '0.3.0', 'repository': 'Captain0hamu/seshpeek',
            'env_prefix': 'SESHPEEK', 'runtime_namespace': 'bsess',
            'supported_targets': ['linux-x86_64'],
        }
        self.save_config()
        self.tool = self.project / 'tools/build-release.py'
        self.run_tool('--generate')
        self.binary = self.base / 'seshpeek'
        self.binary.write_text('#!/bin/sh\necho "seshpeek 0.3.0 synthetic"\n')
        self.binary.chmod(0o755)
        self.materials = self.base / 'materials'
        self.materials.mkdir()
        files = {
            'bin/seshpeek': self.binary.read_text(),
            'LICENSE': 'Synthetic MIT fixture only\n',
            'README.txt': 'Synthetic support materials\n',
            'relink/relink.sh': '#!/bin/sh\nexit 0\n',
            'relink/link.map': 'synthetic link map\n',
            'relink/link-trace.txt': '/nix/store/test-lib/lib/libfixture.a\n',
            'relink/objects/main.o': 'synthetic object\n',
            'relink/inputs/test-lib/lib/libfixture.a': 'synthetic archive\n',
            'source/application/LICENSE': 'Synthetic MIT fixture only\n',
            'source/application/flake.lock': '{}\n',
            'source/nixpkgs.tar.gz': 'synthetic recipes archive\n',
            'build/application-derivation.json': '{}\n',
            'build/test.drv.json': '{}\n',
            'source/inputs/test-src/source.c': '/* synthetic */\n',
            'notices/test-src/COPYING': 'Synthetic LGPL notice fixture only\n',
        }
        for name, value in files.items():
            path = self.materials / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(value)
        inventory = [{
            'name': 'fixture-1', 'version': '1', 'derivation': '/nix/store/test.drv',
            'link_inputs': ['/nix/store/test-lib/lib/libfixture.a'],
            'sources': ['/nix/store/test-src'], 'patches': [],
            'materials': ['/nix/store/test-src'], 'notice_files': ['test-src/COPYING'],
        }]
        (self.materials / 'inventory.json').write_text(json.dumps(inventory))
        self.refresh_hashes()
        self.output = self.base / 'release'

    def save_config(self):
        (self.project / 'release.json').write_text(json.dumps(self.config))

    def refresh_hashes(self):
        lines = []
        for path in sorted(self.materials.rglob('*')):
            if path.is_file() and not path.is_symlink() and path.name != 'SHA256SUMS':
                lines.append(hashlib.sha256(path.read_bytes()).hexdigest() + '  ' + str(path.relative_to(self.materials)))
        (self.materials / 'SHA256SUMS').write_text('\n'.join(lines) + '\n')

    def run_tool(self, *args, ok=True):
        result = subprocess.run([shutil.which('python3'), str(self.tool), *map(str, args)], text=True, capture_output=True)
        if ok:
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout)
        return result

    def build(self, ok=True, output=None):
        return self.run_tool('--binary', self.binary, '--materials', self.materials,
                             '--output', output or self.output, ok=ok)

    def test_generation_check_and_config_authority(self):
        self.run_tool('--check')
        self.config['version'] = '0.3.1'
        self.save_config()
        self.assertIn('stale', self.run_tool('--check', ok=False).stderr)
        self.run_tool('--generate')
        self.run_tool('--check')
        self.assertIn("DEFAULT_VERSION='0.3.1'", (self.project / 'install.sh').read_text())

    def test_reject_config_shell_injection(self):
        for field, value in [('name', "bad'; touch /tmp/never; '"),
                             ('repository', 'owner/repo\nexec bad'),
                             ('version', 'latest'), ('schema_version', 2),
                             ('supported_targets', ['linux-aarch64'])]:
            previous = self.config[field]
            self.config[field] = value
            self.save_config()
            self.run_tool('--generate', ok=False)
            self.config[field] = previous

    def test_package_and_actual_local_install(self):
        self.build()
        stem = 'seshpeek-0.3.0-linux-x86_64'
        for line in (self.output / 'SHA256SUMS').read_text().splitlines():
            checksum, name = line.split('  ', 1)
            self.assertEqual(hashlib.sha256((self.output / name).read_bytes()).hexdigest(), checksum)
        self.assertEqual((self.output / stem).read_bytes(), self.binary.read_bytes())
        self.assertIn('Synthetic LGPL notice', (self.output / (stem + '.THIRD_PARTY_NOTICES')).read_text())
        with tarfile.open(self.output / (stem + '-materials.tar.gz')) as archive:
            self.assertIn(stem + '-materials/relink/objects/main.o', archive.getnames())
            self.assertTrue(all(member.mtime == 0 and member.uid == 0 for member in archive))
        prefix = self.base / 'installed'
        result = subprocess.run(['/bin/sh', str(self.output / 'install.sh'), '--prefix', str(prefix),
                                 '--artifact-dir', str(self.output)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('synthetic', subprocess.check_output([str(prefix / 'bin/seshpeek')], text=True))
        result = subprocess.run(['/bin/sh', str(self.output / 'install.sh'), '--prefix', str(prefix), '--uninstall'], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_reproducible_packaging(self):
        self.build()
        for path in self.materials.rglob('*'):
            if not path.is_symlink():
                os.utime(path, (12345, 12345))
        other = self.base / 'second-release'
        self.build(output=other)
        self.assertEqual({p.name: p.read_bytes() for p in self.output.iterdir()},
                         {p.name: p.read_bytes() for p in other.iterdir()})

    def test_existing_output_never_overwritten(self):
        self.output.mkdir()
        sentinel = self.output / 'keep'
        sentinel.write_text('user file')
        self.build(ok=False)
        self.assertEqual(sentinel.read_text(), 'user file')

    def test_materials_required_not_optional(self):
        self.run_tool('--binary', self.binary, '--output', self.output, ok=False)
        self.assertFalse(self.output.exists())

    def test_missing_source_and_relink_inputs(self):
        for name in ('relink/objects/main.o', 'source/inputs/test-src/source.c', 'relink/link.map'):
            path = self.materials / name
            value = path.read_bytes()
            path.unlink()
            if name.startswith('source/'):
                path.parent.rmdir()
            self.refresh_hashes()
            self.build(ok=False)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(value)
            self.refresh_hashes()

    def test_integrity_map_must_match(self):
        (self.materials / 'LICENSE').write_text('modified')
        self.assertIn('checksum mismatch', self.build(ok=False).stderr)
        self.assertFalse(self.output.exists())

    def test_unlisted_file_rejected(self):
        (self.materials / 'foreign').write_text('not in checksum map')
        self.assertIn('exactly all', self.build(ok=False).stderr)

    def test_mismatched_binary_rejected(self):
        self.binary.write_text('not the exported binary')
        self.assertIn('does not match', self.build(ok=False).stderr)

    def test_unsafe_materials_symlink_rejected(self):
        (self.materials / 'escape').symlink_to(self.binary)
        self.assertIn('symlink escapes', self.build(ok=False).stderr)

    def test_invalid_inventory_notice_path(self):
        path = self.materials / 'inventory.json'
        inventory = json.loads(path.read_text())
        inventory[0]['notice_files'] = ['../../outside']
        path.write_text(json.dumps(inventory))
        self.refresh_hashes()
        self.assertIn('Unsafe materials path', self.build(ok=False).stderr)

    def test_unsafe_manifest_path_not_followed(self):
        path = self.materials / 'SHA256SUMS'
        path.write_text(path.read_text() + '0' * 64 + '  ../outside\n')
        self.assertIn('Unsafe materials path', self.build(ok=False).stderr)

    def test_special_materials_file_rejected(self):
        os.mkfifo(self.materials / 'pipe')
        self.assertIn('Special materials file', self.build(ok=False).stderr)

    def test_output_inside_materials_rejected(self):
        self.assertIn('must not be inside', self.build(ok=False, output=self.materials / 'release').stderr)

    def test_missing_component_license_rejected(self):
        path = self.materials / 'inventory.json'
        inventory = json.loads(path.read_text())
        inventory[0]['notice_files'] = []
        path.write_text(json.dumps(inventory))
        self.refresh_hashes()
        self.assertIn('license/notice', self.build(ok=False).stderr)


if __name__ == '__main__':
    unittest.main()
