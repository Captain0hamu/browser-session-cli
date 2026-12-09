#!/usr/bin/env python3
"""Synthetic installer lifecycle tests. Never install into the real user's prefix."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='installer-', dir='/tmp/opencode' if Path('/tmp/opencode').is_dir() else None)
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.prefix = self.base / 'prefix with spaces'
        self.assets = self.base / 'assets'
        self.assets.mkdir()
        self.tools = self.base / 'tools'
        self.tools.mkdir()
        self.env = dict(os.environ, HOME=str(self.base), PATH=str(self.tools) + os.pathsep + os.environ['PATH'])
        self.script = self.base / 'install.sh'
        text = (ROOT / 'install.sh.in').read_text()
        for key, value in {'NAME': 'seshpeek', 'LEGACY': 'bsess', 'VERSION': '0.3.0', 'REPOSITORY': 'Captain0hamu/seshpeek'}.items():
            text = text.replace('@' + key + '@', value)
        self.script.write_text(text)
        self.assets_for('0.3.0')

    def assets_for(self, version):
        stem = f'seshpeek-{version}-linux-x86_64'
        values = {stem: f'#!/bin/sh\nprintf "seshpeek {version}\\n"\n',
                  stem + '.LICENSE': 'Synthetic MIT fixture\n',
                  stem + '.THIRD_PARTY_NOTICES': 'Synthetic notices only\n'}
        for name, text in values.items():
            (self.assets / name).write_text(text)
        (self.assets / 'SHA256SUMS').write_text(''.join(
            hashlib.sha256(text.encode()).hexdigest() + '  ' + name + '\n' for name, text in values.items()))

    def run_install(self, *args, ok=True, local=True):
        command = ['/bin/sh', str(self.script), '--prefix', str(self.prefix)]
        if local:
            command += ['--artifact-dir', str(self.assets)]
        result = subprocess.run(command + list(args), env=self.env, text=True, capture_output=True)
        if ok:
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0, result.stdout)
        return result

    def executable(self):
        return subprocess.check_output([str(self.prefix / 'bin/seshpeek'), '--version'], text=True).strip()

    def assert_no_stage(self):
        root = self.prefix / 'share/seshpeek'
        self.assertFalse(list(root.glob('.stage.*')))
        self.assertFalse((root / '.lock').exists())

    def test_install_update_rollback_uninstall(self):
        self.run_install()
        self.assertEqual(self.executable(), 'seshpeek 0.3.0')
        self.assertEqual(subprocess.check_output([str(self.prefix / 'bin/bsess')], text=True).strip(), 'seshpeek 0.3.0')
        self.run_install(ok=False)
        self.assets_for('0.3.1')
        self.run_install('--update', '--version', '0.3.1')
        self.assertEqual(self.executable(), 'seshpeek 0.3.1')
        self.run_install('--rollback')
        self.assertEqual(self.executable(), 'seshpeek 0.3.0')
        self.run_install('--rollback')
        self.assertEqual(self.executable(), 'seshpeek 0.3.1')
        self.assets_for('0.3.2')
        self.run_install('--update', '--version', '0.3.2')
        self.assertFalse((self.prefix / 'share/seshpeek/v0.3.0').exists())
        unrelated = self.prefix / 'bin/unrelated'
        unrelated.write_text('keep me')
        config = self.base / '.config/bsess/settings'
        config.parent.mkdir(parents=True)
        config.write_text('synthetic retained runtime configuration')
        self.run_install('--uninstall')
        self.assertEqual(unrelated.read_text(), 'keep me')
        self.assertTrue(config.exists())
        self.assertFalse((self.prefix / 'share/seshpeek').exists())

    def test_dry_run_no_writes_or_fetch(self):
        result = self.run_install('--dry-run', local=False)
        self.assertIn('v0.3.0/seshpeek-0.3.0-linux-x86_64', result.stdout)
        self.assertFalse(self.prefix.exists())

    def test_wrong_hash_cleanup_and_retry(self):
        (self.assets / 'seshpeek-0.3.0-linux-x86_64').write_text('corrupt')
        self.assertIn('Checksum mismatch', self.run_install(ok=False).stderr)
        self.assert_no_stage()
        self.assets_for('0.3.0')
        self.run_install()

    def test_failed_update_keeps_current(self):
        self.run_install()
        self.assets_for('0.3.1')
        (self.assets / 'seshpeek-0.3.1-linux-x86_64.LICENSE').unlink()
        self.run_install('--update', '--version', '0.3.1', ok=False)
        self.assertEqual(self.executable(), 'seshpeek 0.3.0')
        self.assert_no_stage()

    def test_modified_owned_files_refused(self):
        self.run_install()
        path = self.prefix / 'share/seshpeek/v0.3.0/LICENSE'
        path.write_text('user modified')
        for operation in ('--uninstall', '--rollback', '--update'):
            self.assertIn('Modified owned files', self.run_install(operation, ok=False).stderr)
        self.assertTrue(path.exists())
        self.assert_no_stage()

    def test_foreign_executables_never_overwritten(self):
        (self.prefix / 'bin').mkdir(parents=True)
        for alias in ('seshpeek', 'bsess'):
            path = self.prefix / 'bin' / alias
            path.write_text('foreign')
            self.run_install(ok=False)
            self.assertEqual(path.read_text(), 'foreign')
            path.unlink()

    def test_symlink_ancestors_refused(self):
        actual = self.base / 'actual'
        actual.mkdir()
        self.prefix.symlink_to(actual, target_is_directory=True)
        self.assertIn('Symlink path refused', self.run_install(ok=False).stderr)
        self.assertEqual(list(actual.iterdir()), [])

    def test_bin_directory_symlink_refused(self):
        self.prefix.mkdir()
        (self.prefix / 'bin').symlink_to(self.assets, target_is_directory=True)
        self.run_install(ok=False)

    def test_trailing_slash_symlink_refused(self):
        self.prefix.symlink_to(self.assets, target_is_directory=True)
        self.run_install('--prefix', str(self.prefix) + '/', ok=False)

    def test_dangling_foreign_symlink_refused(self):
        (self.prefix / 'bin').mkdir(parents=True)
        (self.prefix / 'bin/seshpeek').symlink_to('does-not-exist')
        self.run_install(ok=False)

    def test_world_writable_prefix_refused(self):
        self.prefix.mkdir(mode=0o777)
        self.prefix.chmod(0o777)
        self.assertIn('Writable untrusted', self.run_install(ok=False).stderr)

    def test_foreign_state_file_preserved(self):
        self.run_install()
        foreign = self.prefix / 'share/seshpeek/v0.3.0/foreign'
        foreign.write_text('keep')
        self.run_install('--uninstall', ok=False)
        self.assertEqual(foreign.read_text(), 'keep')
        foreign.unlink()
        foreign = self.prefix / 'share/seshpeek/foreign'
        foreign.write_text('keep')
        self.run_install('--uninstall', ok=False)
        self.assertEqual(foreign.read_text(), 'keep')

    def test_changed_alias_refused(self):
        self.run_install()
        alias = self.prefix / 'bin/bsess'
        alias.unlink()
        alias.symlink_to('foreign')
        self.run_install('--uninstall', ok=False)
        self.assertTrue((self.prefix / 'bin/seshpeek').exists())

    def test_local_symlink_asset_refused(self):
        binary = self.assets / 'seshpeek-0.3.0-linux-x86_64'
        target = self.assets / 'target'
        binary.rename(target)
        binary.symlink_to('target')
        self.run_install(ok=False)
        self.assert_no_stage()

    def test_hardlinked_owned_file_refused(self):
        self.run_install()
        path = self.prefix / 'share/seshpeek/v0.3.0/LICENSE'
        os.link(path, self.base / 'hardlink')
        self.assertIn('Hardlinked', self.run_install('--uninstall', ok=False).stderr)

    def test_unsupported_architecture(self):
        stub = self.tools / 'uname'
        stub.write_text('#!/bin/sh\ncase "$1" in -s) echo Linux;; *) echo aarch64;; esac\n')
        stub.chmod(0o755)
        self.assertIn('Unsupported target', self.run_install(ok=False).stderr)
        self.assertFalse(self.prefix.exists())

    def test_bad_versions_and_arguments(self):
        for value in ('latest', '../0.3.0', '1.2', '1.2.3.4', '1.2;touch bad', '1..2'):
            self.run_install('--version', value, ok=False)
        self.run_install('--prefix', ok=False)
        self.run_install('--update', '--rollback', ok=False)

    def test_manifest_not_executed(self):
        marker = self.base / 'executed'
        (self.assets / 'SHA256SUMS').write_text(f'$(touch {marker})  seshpeek-0.3.0-linux-x86_64\n')
        self.run_install(ok=False)
        self.assertFalse(marker.exists())

    def test_duplicate_checksum_refused(self):
        path = self.assets / 'SHA256SUMS'
        path.write_text(path.read_text() * 2)
        self.assertIn('duplicate', self.run_install(ok=False).stderr)

    def test_https_fixed_urls_and_curl_failure(self):
        stub = self.tools / 'curl'
        stub.write_text(f'#!{sys.executable}\n' + '''import json, os, pathlib, shutil, sys
args = sys.argv[1:]
with open(os.environ['CURL_LOG'], 'a') as out: out.write(json.dumps(args) + '\\n')
if os.environ.get('CURL_FAIL'): sys.exit(22)
name = args[-1].rsplit('/', 1)[-1]
shutil.copyfile(pathlib.Path(os.environ['ASSETS']) / name, args[args.index('--output') + 1])
''')
        stub.chmod(0o755)
        log = self.base / 'curl.jsonl'
        self.env.update(CURL_LOG=str(log), ASSETS=str(self.assets), CURL_FAIL='1')
        self.run_install(ok=False, local=False)
        self.assert_no_stage()
        del self.env['CURL_FAIL']
        self.run_install(local=False)
        for line in log.read_text().splitlines():
            args = json.loads(line)
            self.assertEqual(args[0], '--disable')
            self.assertEqual(args[args.index('--proto') + 1], '=https')
            self.assertEqual(args[args.index('--proto-redir') + 1], '=https')
            self.assertIn('--tlsv1.2', args)
            self.assertTrue(args[-1].startswith('https://github.com/Captain0hamu/seshpeek/releases/download/v0.3.0/'))

    def restricted_tools(self, omitted=()):
        for command in ('uname', 'id', 'stat', 'dirname', 'mkdir', 'rmdir', 'mktemp', 'mv', 'cp', 'chmod', 'ln', 'readlink', 'rm', 'cmp', 'cat', 'sha256sum', 'shasum'):
            location = shutil.which(command)
            if location and command not in omitted:
                (self.tools / command).symlink_to(location)
        self.env['PATH'] = str(self.tools)

    def test_missing_hash_dependencies(self):
        self.restricted_tools(('sha256sum', 'shasum'))
        self.assertIn('sha256sum or shasum', self.run_install(ok=False).stderr)
        self.assertFalse(self.prefix.exists())

    def test_shasum_fallback(self):
        if not shutil.which('shasum'):
            self.skipTest('shasum not available on host')
        self.restricted_tools(('sha256sum',))
        self.run_install()

    def test_missing_download_dependency(self):
        self.restricted_tools()
        self.assertIn('Missing dependency: curl', self.run_install(ok=False, local=False).stderr)
        self.assertFalse(self.prefix.exists())

    def test_no_previous_rollback(self):
        self.run_install()
        self.assertIn('No previous', self.run_install('--rollback', ok=False).stderr)
        self.assert_no_stage()


if __name__ == '__main__':
    unittest.main()
