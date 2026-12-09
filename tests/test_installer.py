#!/usr/bin/env python3
"""Synthetic installer lifecycle tests. Never install into the real user's prefix."""
import hashlib
import json
import os
import select
from pathlib import Path
import shutil
import shlex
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
        lock = root / '.lock'
        if lock.exists():
            self.assertTrue(lock.is_file())
            self.assertEqual(lock.stat().st_size, 0)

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
        # Older verified generations stay retained until uninstall so journal
        # undo never depends on destructive, partially completed garbage collection.
        self.assertTrue((self.prefix / 'share/seshpeek/v0.3.0').exists())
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
        stub.write_text('#!/bin/sh\ncase "$1" in -s) echo Linux;; -r) echo 6.18.60;; *) echo aarch64;; esac\n')
        stub.chmod(0o755)
        self.assertIn('Unsupported target', self.run_install(ok=False).stderr)
        self.assertFalse(self.prefix.exists())

    def fake_kernel(self, version):
        stub = self.tools / 'uname'
        stub.write_text('#!/bin/sh\ncase "$1" in -s) echo Linux;; -m) echo x86_64;; -r) printf "%s\\n" '
                        + shlex.quote(version) + ';; *) exit 2;; esac\n')
        stub.chmod(0o755)

    def forbid_network(self):
        marker = self.base / 'unexpected-network'
        curl = self.tools / 'curl'
        curl.write_text('#!/bin/sh\nprintf unexpected > ' + shlex.quote(str(marker)) + '\nexit 77\n')
        curl.chmod(0o755)
        return marker

    def test_old_kernel_rejected_before_files_or_network(self):
        marker = self.forbid_network()
        for release in ('4.19.99', '5.2.99-custom', '3.17', '5.0.0'):
            with self.subTest(release=release):
                self.fake_kernel(release)
                self.assertIn('kernel >= 5.3', self.run_install(local=False, ok=False).stderr)
                self.assertFalse(self.prefix.exists())
                self.assertFalse(marker.exists())

    def test_unparseable_kernel_rejected_before_files_or_network(self):
        marker = self.forbid_network()
        for release in ('unknown', '5.x-custom', 'five.3', '5.3junk', '5.3.', '5.3-', '6.18\ncustom', '9' * 129 + '.1'):
            with self.subTest(release=release):
                self.fake_kernel(release)
                self.assertIn('Unparseable Linux kernel', self.run_install(local=False, ok=False).stderr)
                self.assertFalse(self.prefix.exists())
                self.assertFalse(marker.exists())

    def test_kernel_api_floor_and_newer_suffixes(self):
        for release in ('5.3', '5.3.0-custom', '6.18.60', '6.18.60+nixos', '7.0-rc1'):
            with self.subTest(release=release):
                self.fake_kernel(release)
                self.run_install('--dry-run', local=False)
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
        for command in ('uname', 'id', 'stat', 'dirname', 'mkdir', 'rmdir', 'mktemp', 'mv', 'cp', 'chmod', 'ln', 'readlink', 'rm', 'cmp', 'cat', 'flock', 'sha256sum', 'shasum'):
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
        self.assertFalse((self.prefix / 'bin/seshpeek').exists())

    def test_no_previous_rollback(self):
        self.run_install()
        self.assertIn('No previous', self.run_install('--rollback', ok=False).stderr)
        self.assert_no_stage()

    def fault_wrappers(self):
        # Wrappers are test-only PATH tools. Production has no fault-injection
        # environment variables, command flags or download bypasses.
        for command in ('ln', 'mv', 'rm', 'rmdir'):
            real = shutil.which(command)
            stub = self.tools / command
            helper = self.tools / (command + '-fault.py')
            helper.write_text(f'#!{sys.executable}\nREAL={real!r}\nCOMMAND={command!r}\n' + '''import os, pathlib, signal, subprocess, sys
args = sys.argv[1:]
destination = pathlib.Path(args[-1]).name
relevant = ((COMMAND == 'mv' and destination in ('current', 'previous')) or
            (COMMAND == 'ln' and (destination == 'next' or destination in ('seshpeek', 'bsess'))))
if os.environ.get('FAULT_SCOPE') == 'generation':
    relevant = COMMAND == 'mv' and destination.startswith('v')
scope = os.environ.get('FAULT_SCOPE', '')
if scope.startswith('uninstall-'):
    relevant = {
        'uninstall-publish': COMMAND == 'mv' and destination == '.retire',
        'uninstall-cutover': COMMAND == 'mv' and destination.startswith('.seshpeek-retired.'),
        'uninstall-alias': COMMAND == 'rm' and pathlib.Path(args[-1]).parent.name == 'bin',
        'uninstall-file': COMMAND == 'rm' and '.seshpeek-retired.' in args[-1],
        'uninstall-dir': COMMAND == 'rmdir' and '.seshpeek-retired.' in args[-1],
    }.get(scope, False)
active = os.environ.get('FAULT_NUMBER') and relevant
if active:
    counter = pathlib.Path(os.environ['FAULT_COUNTER'])
    number = int(counter.read_text()) + 1 if counter.exists() else 1
    counter.write_text(str(number))
    fire = number == int(os.environ['FAULT_NUMBER']) or (os.environ['FAULT_ACTION'] == 'persistent' and number >= int(os.environ['FAULT_NUMBER']))
else: fire = False
if fire and os.environ['FAULT_ACTION'] in ('fail', 'persistent'): sys.exit(73)
if fire and os.environ['FAULT_ACTION'] == 'kill-before':
    os.kill(os.getppid(), signal.SIGKILL)
    sys.exit(73)
result = subprocess.run([REAL] + args)
if fire and result.returncode == 0:
    os.kill(os.getppid(), signal.SIGTERM if os.environ['FAULT_ACTION'] == 'term' else signal.SIGKILL)
sys.exit(result.returncode)
''')
            stub.write_text('#!/bin/sh\n' + f'if [ -z "${{FAULT_NUMBER:-}}" ]; then exec {shlex.quote(real)} "$@"; fi\n'
                            + (f'case "${{FAULT_SCOPE:-}}" in uninstall-alias|uninstall-file|uninstall-dir) ;; *) exec {shlex.quote(real)} "$@";; esac\n' if command in ('rm', 'rmdir') else '')
                            + f'exec {shlex.quote(sys.executable)} {shlex.quote(str(helper))} "$@"\n')
            stub.chmod(0o755)

    def prepare_fault_case(self, operation, number):
        self.prefix = self.base / f'{operation}-{number}'
        self.assets_for('0.3.0')
        if operation != 'install':
            self.run_install()
            self.assets_for('0.3.1')
            self.run_install('--update', '--version', '0.3.1')
        if operation == 'update':
            self.assets_for('0.3.2')
            return ('--update', '--version', '0.3.2')
        if operation == 'rollback':
            return ('--rollback',)
        return ()

    def exercise_faults(self, action):
        self.fault_wrappers()
        for operation in ('install', 'update', 'rollback'):
            for number in range(1, 5):
                with self.subTest(operation=operation, pointer_operation=number, action=action):
                    args = self.prepare_fault_case(operation, number)
                    counter = self.base / 'fault-counter'
                    counter.unlink(missing_ok=True)
                    self.env.update(FAULT_NUMBER=str(number), FAULT_COUNTER=str(counter), FAULT_ACTION=action)
                    self.run_install(*args, ok=False)
                    del self.env['FAULT_NUMBER']
                    if operation != 'install' and action != 'kill':
                        self.assertEqual(self.executable(), 'seshpeek 0.3.1')
                    root = self.prefix / 'share/seshpeek'
                    if action == 'kill':
                        self.assertTrue((root / '.transaction').is_dir())
                        before = {str(p.relative_to(root)): (p.lstat().st_mode, p.lstat().st_size, os.readlink(p) if p.is_symlink() else p.read_bytes() if p.is_file() else None)
                                  for p in root.rglob('*')}
                        self.run_install(*args, '--dry-run')
                        after = {str(p.relative_to(root)): (p.lstat().st_mode, p.lstat().st_size, os.readlink(p) if p.is_symlink() else p.read_bytes() if p.is_file() else None)
                                 for p in root.rglob('*')}
                        self.assertEqual(before, after)
                    self.run_install(*args)
                    self.assertFalse((root / '.transaction').exists())
                    self.assertEqual(self.executable(), 'seshpeek ' + {'install': '0.3.0', 'update': '0.3.2', 'rollback': '0.3.0'}[operation])
                    if operation != 'install':
                        self.run_install('--rollback')
                        self.assertEqual(self.executable(), 'seshpeek 0.3.1')
                    self.assert_no_stage()
                    self.run_install('--uninstall')

    def test_pointer_failures_restore_and_retry(self):
        self.exercise_faults('fail')

    def test_pointer_sigterm_restores_and_retries(self):
        self.exercise_faults('term')

    def test_pointer_sigkill_recovers_on_next_call(self):
        self.exercise_faults('kill')

    def test_persistent_pointer_io_failure_keeps_recovery_journal(self):
        self.fault_wrappers()
        args = self.prepare_fault_case('update', 99)
        self.env.update(FAULT_NUMBER='4', FAULT_COUNTER=str(self.base / 'fault-counter'), FAULT_ACTION='persistent')
        self.run_install(*args, ok=False)
        self.assertTrue((self.prefix / 'share/seshpeek/.transaction').is_dir())
        self.assertEqual(self.executable(), 'seshpeek 0.3.1')
        del self.env['FAULT_NUMBER']
        self.run_install(*args)
        self.assertEqual(self.executable(), 'seshpeek 0.3.2')
        self.assert_no_stage()

    def test_recovery_itself_survives_second_sigkill(self):
        self.fault_wrappers()
        args = self.prepare_fault_case('update', 99)
        counter = self.base / 'fault-counter'
        self.env.update(FAULT_NUMBER='4', FAULT_COUNTER=str(counter), FAULT_ACTION='kill')
        self.run_install(*args, ok=False)
        counter.unlink()
        self.env['FAULT_NUMBER'] = '1'
        self.run_install(*args, ok=False)
        del self.env['FAULT_NUMBER']
        self.run_install(*args)
        self.assertEqual(self.executable(), 'seshpeek 0.3.2')
        self.assert_no_stage()
        self.run_install('--rollback')
        self.assertEqual(self.executable(), 'seshpeek 0.3.1')

    def test_generation_move_failure_or_signal_is_retryable(self):
        self.fault_wrappers()
        counter = self.base / 'fault-counter'
        for operation in ('install', 'update'):
            for action in ('fail', 'term', 'kill'):
                with self.subTest(operation=operation, action=action):
                    args = self.prepare_fault_case(operation, 'generation-' + action)
                    counter.unlink(missing_ok=True)
                    self.env.update(FAULT_NUMBER='1', FAULT_COUNTER=str(counter), FAULT_ACTION=action, FAULT_SCOPE='generation')
                    self.run_install(*args, ok=False)
                    del self.env['FAULT_NUMBER']
                    if operation == 'update':
                        self.assertEqual(self.executable(), 'seshpeek 0.3.1')
                    self.run_install(*args)
                    self.assertEqual(self.executable(), 'seshpeek ' + ('0.3.0' if operation == 'install' else '0.3.2'))
                    self.assert_no_stage()
                    self.run_install('--uninstall')
                    del self.env['FAULT_SCOPE']

    def interrupted_install(self):
        self.fault_wrappers()
        self.env.update(FAULT_NUMBER='2', FAULT_COUNTER=str(self.base / 'fault-counter'), FAULT_ACTION='kill')
        self.run_install(ok=False)
        del self.env['FAULT_NUMBER']
        return self.prefix / 'share/seshpeek/.transaction'

    def test_journal_tampering_fails_closed(self):
        journal = self.interrupted_install()
        record = journal / 'RECORD'
        record.write_text(record.read_text().replace('v0.3.0', '../../foreign'))
        # Even a recomputed checksum cannot grant arbitrary path authority.
        (journal / 'SHA256').write_text(hashlib.sha256(record.read_bytes()).hexdigest() + '\n')
        current = os.readlink(self.prefix / 'share/seshpeek/current')
        self.assertIn('Invalid transaction version', self.run_install(ok=False).stderr)
        self.assertEqual(os.readlink(self.prefix / 'share/seshpeek/current'), current)
        self.assertTrue(journal.exists())

    def test_journal_oversize_symlink_hardlink_refused(self):
        journal = self.interrupted_install()
        record = journal / 'RECORD'
        original = record.read_bytes()
        record.write_bytes(b'x' * 1025)
        self.assertIn('Oversized', self.run_install(ok=False).stderr)
        record.write_bytes(original)
        target = self.base / 'journal-record'
        record.rename(target)
        record.symlink_to(target)
        self.assertIn('file type', self.run_install(ok=False).stderr)
        record.unlink()
        os.link(target, record)
        self.assertIn('ownership, links or mode', self.run_install(ok=False).stderr)
        record.unlink()
        record.write_bytes(original)
        record.chmod(0o600)
        self.run_install()

    def test_interrupted_foreign_alias_never_deleted(self):
        self.interrupted_install()
        alias = self.prefix / 'bin/seshpeek'
        alias.write_text('foreign file after interruption')
        self.run_install(ok=False)
        self.assertEqual(alias.read_text(), 'foreign file after interruption')

    def test_unverified_abandoned_stage_is_preserved(self):
        self.run_install()
        abandoned = self.prefix / 'share/seshpeek/.stage.ABCDEFGH'
        abandoned.mkdir(mode=0o700)
        foreign = abandoned / 'user-file'
        foreign.write_text('do not delete')
        self.assets_for('0.3.1')
        self.run_install('--update', '--version', '0.3.1')
        self.run_install('--uninstall', ok=False)
        self.assertEqual(foreign.read_text(), 'do not delete')
        self.assertEqual(self.executable(), 'seshpeek 0.3.1')

    def test_uninstall_failure_term_and_kill_are_resumable(self):
        self.fault_wrappers()
        counter = self.base / 'fault-counter'
        for phase in ('publish', 'cutover', 'alias', 'file', 'dir'):
            for action in ('fail', 'term', 'kill'):
                with self.subTest(phase=phase, action=action):
                    self.prefix = self.base / ('uninstall-' + phase + '-' + action)
                    self.assets_for('0.3.0')
                    self.run_install()
                    lock = self.prefix / 'share/.seshpeek-installer.lock'
                    inode = lock.stat().st_ino
                    counter.unlink(missing_ok=True)
                    self.env.update(FAULT_NUMBER='1', FAULT_COUNTER=str(counter), FAULT_ACTION=action, FAULT_SCOPE='uninstall-' + phase)
                    self.run_install('--uninstall', ok=False)
                    del self.env['FAULT_NUMBER']
                    self.run_install('--uninstall')
                    self.assertFalse((self.prefix / 'share/seshpeek').exists())
                    self.assertFalse((self.prefix / 'bin/seshpeek').is_symlink())
                    self.assertEqual(lock.stat().st_ino, inode)
                    self.run_install()
                    self.assertEqual(self.executable(), 'seshpeek 0.3.0')
                    self.assertEqual(lock.stat().st_ino, inode)
                    self.run_install('--uninstall')
                    del self.env['FAULT_SCOPE']

    def test_uninstall_cutover_serializes_new_installer_on_same_inode(self):
        self.run_install()
        lock = self.prefix / 'share/.seshpeek-installer.lock'
        inode = lock.stat().st_ino
        ready = self.base / 'ready.fifo'
        release = self.base / 'release.fifo'
        os.mkfifo(ready)
        os.mkfifo(release)
        ready_fd = os.open(ready, os.O_RDONLY | os.O_NONBLOCK)
        release_fd = os.open(release, os.O_RDWR | os.O_NONBLOCK)
        self.addCleanup(os.close, ready_fd)
        self.addCleanup(os.close, release_fd)
        real_mv = shutil.which('mv')
        wrapper = self.tools / 'mv'
        wrapper.write_text(f'#!{sys.executable}\nREAL={real_mv!r}\n' + '''import os, pathlib, subprocess, sys
args = sys.argv[1:]
result = subprocess.run([REAL] + args)
if result.returncode == 0 and pathlib.Path(args[-1]).name.startswith('.seshpeek-retired.'):
    ready = os.open(os.environ['CUTOVER_READY'], os.O_WRONLY)
    os.write(ready, b'1')
    os.close(ready)
    release = os.open(os.environ['CUTOVER_RELEASE'], os.O_RDONLY)
    os.read(release, 1)
    os.close(release)
sys.exit(result.returncode)
''')
        wrapper.chmod(0o755)
        self.env.update(CUTOVER_READY=str(ready), CUTOVER_RELEASE=str(release))
        process = subprocess.Popen(['/bin/sh', str(self.script), '--prefix', str(self.prefix), '--uninstall'],
                                   env=self.env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            readable, _, _ = select.select([ready_fd], [], [], 30)
            self.assertTrue(readable, 'uninstall did not reach the synchronized cutover')
            self.assertEqual(os.read(ready_fd, 1), b'1')
            self.assertFalse((self.prefix / 'share/seshpeek').exists())
            self.assertEqual(lock.stat().st_ino, inode)
            # The canonical root is absent, but a second invocation must not
            # recreate it or acquire a different lock during the old EXIT path.
            blocked = self.run_install(ok=False)
            self.assertIn('Installation locked', blocked.stderr)
            self.assertFalse((self.prefix / 'share/seshpeek').exists())
            os.write(release_fd, b'1')
            stdout, stderr = process.communicate(timeout=30)
            self.assertEqual(process.returncode, 0, stderr + stdout)
        finally:
            if process.poll() is None:
                os.write(release_fd, b'1')
                process.kill()
                process.communicate(timeout=30)
        self.run_install()
        self.assertEqual(lock.stat().st_ino, inode)
        self.assertEqual(self.executable(), 'seshpeek 0.3.0')
        self.assertFalse((self.prefix / 'share/seshpeek/.transaction').exists())

    def test_uninstall_receipt_detects_modified_or_foreign_remaining_files(self):
        self.run_install()
        self.fault_wrappers()
        self.env.update(FAULT_NUMBER='1', FAULT_COUNTER=str(self.base / 'fault-counter'),
                        FAULT_ACTION='kill', FAULT_SCOPE='uninstall-cutover')
        self.run_install('--uninstall', ok=False)
        del self.env['FAULT_NUMBER']
        retired = next((self.prefix / 'share').glob('.seshpeek-retired.*'))
        license_file = retired / 'v0.3.0/LICENSE'
        original = license_file.read_bytes()
        license_file.write_text('modified after retirement')
        self.assertIn('Modified retired file', self.run_install('--uninstall', ok=False).stderr)
        self.assertEqual(license_file.read_text(), 'modified after retirement')
        license_file.write_bytes(original)
        foreign = retired / 'foreign-file'
        foreign.write_text('must not be removed')
        self.run_install('--uninstall', ok=False)
        self.assertEqual(foreign.read_text(), 'must not be removed')
        foreign.unlink()
        self.run_install('--uninstall')
        self.run_install()

    def test_stable_lock_rejects_symlinks_and_hardlinks(self):
        share = self.prefix / 'share'
        share.mkdir(parents=True)
        target = self.base / 'foreign-lock'
        target.write_text('')
        target.chmod(0o600)
        lock = share / '.seshpeek-installer.lock'
        lock.symlink_to(target)
        self.run_install(ok=False)
        lock.unlink()
        os.link(target, lock)
        self.run_install(ok=False)
        self.assertFalse((share / 'seshpeek').exists())

    def test_prepublication_kill_preserves_draft_without_blocking_uninstall(self):
        self.run_install()
        self.fault_wrappers()
        self.env.update(FAULT_NUMBER='1', FAULT_COUNTER=str(self.base / 'fault-counter'),
                        FAULT_ACTION='kill-before', FAULT_SCOPE='uninstall-publish')
        self.run_install('--uninstall', ok=False)
        del self.env['FAULT_NUMBER']
        draft = next((self.prefix / 'share').glob('.seshpeek-uninstall-draft.*'))
        original = {p.name: p.read_bytes() for p in draft.iterdir()}
        self.assertEqual(self.executable(), 'seshpeek 0.3.0')
        self.run_install('--uninstall')
        self.assertFalse((self.prefix / 'share/seshpeek').exists())
        self.assertEqual({p.name: p.read_bytes() for p in draft.iterdir()}, original)
        self.run_install()

    def test_empty_uninstall_reservation_is_preserved_without_blocking(self):
        self.run_install()
        reservation = self.prefix / 'share/.seshpeek-retired.ABCDEFGH'
        reservation.mkdir(mode=0o700)
        self.run_install('--uninstall')
        self.assertEqual(list(reservation.iterdir()), [])
        self.run_install()


if __name__ == '__main__':
    unittest.main()
