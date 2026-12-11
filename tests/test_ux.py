#!/usr/bin/env python3
"""Synthetic UX acceptance tests; no installed profiles or browsers are used."""
import errno
import fcntl
import json
import os
from pathlib import Path
import pty
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time
import unittest

# test_cli consumes its executable argument on import. Restore unittest's argv
# afterwards and import only its fixture helpers, not its TestCase class.
BINARY = str(Path(sys.argv.pop(1)).resolve())
_argv = sys.argv[:]
sys.argv = [sys.argv[0], BINARY]
import test_cli as fixtures
sys.argv = _argv

URL = "https://example.test/app/page"
SECRETS = ("TEST-SESSION-ONLY", "TEST-AUTH-ONLY", "TEST-CSRF-ONLY")
ANSI = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]")


class UX(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="bsess-ux-")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.profile = self.root / "profile"
        self.db = fixtures.fixture(self.profile)
        self.addCleanup(self.db.close)
        runtime = self.root / "runtime"
        runtime.mkdir(mode=0o700)
        self.env = dict(os.environ, HOME=str(self.root), XDG_RUNTIME_DIR=str(runtime),
                        XDG_CONFIG_HOME=str(self.root / "config"),
                        XDG_CACHE_HOME=str(self.root / "cache"),
                        XDG_DATA_HOME=str(self.root / "data"), TERM="xterm-256color",
                        DBUS_SESSION_BUS_ADDRESS="unix:path=" + str(self.root / "no-bus"))
        self.env.pop("NO_COLOR", None)
        self.cache = runtime / "bsess" / "tab-refs.json"
        self.launch_marker = self.root / "browser-started"
        browser = self.root / "synthetic-browser"
        browser.write_text("#!/bin/sh\ntouch '" + str(self.launch_marker) + "'\nexit 99\n")
        browser.chmod(0o700)
        self.env.update(BSESS_FIREFOX_BINARY=str(browser), BSESS_CHROME_BINARY=str(browser))

    def tearDown(self):
        self.assertFalse(self.launch_marker.exists(), "A UX command implicitly launched a browser")

    def run_cli(self, *args, code=0, env=None):
        result = subprocess.run([BINARY, *args], env=env or self.env,
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, code, (args, result.stderr))
        for secret in SECRETS:
            self.assertNotIn(secret, result.stderr)
        if code:
            self.assertEqual(result.stdout, "")
        return result

    def command(self, command, *args, **kwargs):
        return self.run_cli(command, "--profile", str(self.profile), *args, **kwargs)

    def registry(self, defaults):
        directory = self.root / ".mozilla" / "firefox"
        directory.mkdir(parents=True, exist_ok=True)
        sections = []
        for i, default in enumerate(defaults):
            profile = self.profile if i == 0 else self.root / ("profile" + str(i))
            if not profile.exists():
                fixtures.fixture(profile).close()
            sections.append(f"[Profile{i}]\nName=Synthetic{i}\nIsRelative=0\n"
                            f"Path={profile}\nDefault={int(default)}\n")
        (directory / "profiles.ini").write_text("\n".join(sections))

    def session_file(self, urls=None, title="Synthetic 日本語 🦊", context=0):
        urls = urls or [URL]
        data = {"windows": [{"tabs": [
            {"entries": [{"url": url, "title": title}], "index": 1,
             "userContextId": context} for url in urls]}]}
        path = self.profile / "sessionstore-backups" / "recovery.jsonlz4"
        path.write_bytes(fixtures.mozlz4(data))
        # Generation uses file metadata: force a distinct timestamp even on fast FS.
        stamp = time.time_ns() + 1_000_000
        os.utime(path, ns=(stamp, stamp))
        return path

    def test_help_and_command_help_are_metadata_free(self):
        # A FIFO would hang if help tried reading the cookie database.
        self.db.close()
        (self.profile / "cookies.sqlite").unlink()
        os.mkfifo(self.profile / "cookies.sqlite", 0o600)
        for args in ((), ("--help",), ("help",)):
            text = self.run_cli(*args).stdout.lower()
            for word in ("tabs", "urls", "session", "cookies", "candidate"):
                self.assertIn(word, text)
        for command in ("tabs", "urls", "session", "cookies", "extract"):
            direct = self.run_cli(command, "--help").stdout
            self.assertEqual(direct, self.run_cli("help", command).stdout)
            self.assertIn("--json", direct)
            self.assertIn("--color", direct)
        self.run_cli("help", "nonexistent", code=2)

    def test_default_usage_is_short_and_details_require_help(self):
        brief = self.run_cli().stdout
        self.assertTrue(brief.startswith("Usage: seshpeek COMMAND [options]\n"))
        self.assertLessEqual(len(brief.splitlines()), 14)
        for unwanted in ("|", "Purpose-command default:", "Also:", "Exit codes:", "--timeout-ms"):
            self.assertNotIn(unwanted, brief)
        self.assertIn("--help", brief)
        self.assertIn("seshui [options]", brief)
        full = self.run_cli("--help").stdout
        self.assertEqual(full, self.run_cli("help").stdout)
        for detail in ("Purpose-command default:", "Also:", "Options:", "--timeout-ms", "--profile"):
            self.assertIn(detail, full)
        self.assertNotIn("\x1b", brief + full)
        self.assertFalse(self.cache.exists())

    def test_help_palette_and_color_policy(self):
        code, _, screen = self.terminal([], stdout_tty=True)
        self.assertEqual(code, 0)
        self.assertIn("\x1b[1;34mUsage\x1b[0m", screen)
        self.assertIn("\x1b[1;32mtabs\x1b[0m", screen)
        self.assertIn("\x1b[1;36m--help\x1b[0m", screen)
        self.assertIn("\x1b[1;33mURL\x1b[0m", screen)
        plain = self.run_cli().stdout
        self.assertEqual(ANSI.sub("", screen).replace("\r\n", "\n"), plain)
        for changes in ({"NO_COLOR": "1"}, {"TERM": "dumb"}):
            code, _, text = self.terminal([], env=dict(self.env, **changes), stdout_tty=True)
            self.assertEqual(code, 0)
            self.assertNotIn("\x1b", text)
        for args, colored in ((["--help"], True), (["--help", "--color", "never"], False),
                              (["--help", "--json", "--color", "always"], False)):
            code, _, text = self.terminal(args, stdout_tty=True)
            self.assertEqual(code, 0)
            self.assertEqual(bool(ANSI.search(text)), colored)
        forced = self.run_cli("session", "--help", "--color", "always",
                              env=dict(self.env, NO_COLOR="1", TERM="dumb")).stdout
        self.assertIn("\x1b[1;32msession\x1b[0m", forced)
        self.assertIn("\x1b[1;36m--profile\x1b[0m", forced)
        self.assertIn("\x1b[1;36m-b\x1b[0m", forced)
        self.assertIn("\x1b[1;36m--browser\x1b[0m", forced)
        self.assertNotIn("\x1b[1;32m-b\x1b[0m", forced)
        self.assertEqual(ANSI.sub("", forced), self.run_cli("session", "--help").stdout)
        self.assertNotIn("Usage: seshpeek tabs", ANSI.sub("", forced))

    def test_detailed_help_keeps_browser_and_legacy_syntax(self):
        for args in (("--help",), ("help", "browser"), ("browser", "--help")):
            text = self.run_cli(*args).stdout
            self.assertIn("browser launch BROWSER --temporary [options]", text)
            self.assertIn("browser stop --instance ID [options]", text)
            self.assertIn("BROWSER: firefox, chrome", text)
        for args in (("--help",), ("extract", "--help")):
            text = self.run_cli(*args).stdout
            self.assertIn("extract -b BROWSER --url URL -f [-c] [-s]", text)
            self.assertIn("extract -b BROWSER --tab ID -a [-c] [-s]", text)

    def test_presets_and_legacy_envelopes(self):
        for command, flags, key, count in (("session", "-sf", "sessions", 3),
                                           ("cookies", "-ac", "cookies", 4)):
            with self.subTest(command=command):
                report = json.loads(self.command(command, URL, "--json").stdout)
                legacy = json.loads(self.run_cli("extract", "-b", "firefox", "--profile",
                    str(self.profile), "--url", URL, flags, "--format", "json").stdout)
                self.assertEqual(report[key], legacy[key])
                self.assertEqual(report["count"], count)
                self.assertEqual(set(report), set(legacy))
                self.assertIn("source", report)
                self.assertIn("timings_ms", report)
        self.run_cli("extract", "--profile", str(self.profile), "--url", URL, "-ac", code=2)
        self.run_cli("extract", "-b", "firefox", "--profile", str(self.profile),
                     "--url", URL, code=2)

    def test_options_before_after_and_json_alias(self):
        for args in (("--profile", str(self.profile), "--json", "cookies", URL),
                     ("--json", "cookies", "--profile", str(self.profile), URL),
                     ("cookies", URL, "--profile", str(self.profile), "--json"),
                     ("--profile", str(self.profile), "cookies", "--url", URL,
                      "--format", "json", "--json")):
            self.assertEqual(json.loads(self.run_cli(*args).stdout)["count"], 4)

    def test_conflicts_fail_without_values(self):
        cases = [("cookies", URL, "--url", URL), ("cookies", URL, URL),
                 ("session",), ("cookies",), ("cookies", URL, "--pick"),
                 ("session", "--tab", "1:1", "--pick"), ("tabs", "--pick"),
                 ("session", URL, "--name", "sessionid"),
                 ("cookies", URL, "--json", "--format", "text"),
                 ("cookies", URL, "--format", "ndjson", "--json"),
                 ("cookies", URL, "--color", "invalid"),
                 ("cookies", URL, "--browser", "firefox", "--browser", "chrome"),
                 ("cookies", URL, "--url", URL, "--url", URL),
                 ("cookies", URL, "--profile", str(self.profile)),
                 ("cookies", "file:///synthetic"),
                 ("cookies", URL, "--backend", "unknown")]
        for command in ("session", "cookies"):
            cases.extend((command, URL, flag) for flag in ("-f", "-a", "-c", "-s", "-acs"))
        for args in cases:
            with self.subTest(args=args):
                self.run_cli("--profile", str(self.profile), *args, code=2)

    def test_exact_name_preserves_duplicate_scope(self):
        self.db.execute("INSERT INTO moz_cookies VALUES (?,?,?,?,?,?,?,?,?,?)",
            ("example.test", "/app", "sessionid", "TEST-DUPLICATE", int(time.time()) + 3600,
             1, 1, "", 0, 0))
        self.db.commit()
        report = json.loads(self.command("cookies", URL, "--name", "sessionid", "--json").stdout)
        self.assertEqual(report["count"], 2)
        self.assertEqual({c["path"] for c in report["cookies"]}, {"/", "/app"})
        self.assertTrue(all(c["name"] == "sessionid" for c in report["cookies"]))
        for name in ("session", "Sessionid", "missing"):
            empty = json.loads(self.command("cookies", URL, "--name", name, "--json").stdout)
            self.assertEqual(empty["count"], 0)
            self.assertEqual(empty["cookies"], [])

    def test_unique_and_ambiguous_profile_defaults(self):
        for defaults in ([False], [True], [False, True], [True, False]):
            self.registry(defaults)
            self.assertEqual(len(json.loads(self.run_cli("tabs", "--json").stdout)), 1)
        for defaults in ([False, False], [True, True]):
            self.registry(defaults)
            for command, target in (("tabs", ()), ("session", (URL,)), ("cookies", (URL,))):
                result = self.run_cli(command, *target, code=2)
                self.assertIn("--profile", result.stderr)
            self.assertEqual(len(json.loads(self.run_cli("tabs", "--profile", "Profile1",
                                                        "--json").stdout)), 1)

    def test_urls_order_duplicates_machine_and_redaction(self):
        urls = [URL, "https://other.test/日本語?x=" + "a" * 3000, URL]
        self.session_file(urls)
        self.assertEqual(self.command("urls", "--color", "always").stdout.splitlines(), urls)
        self.assertEqual(json.loads(self.command("urls", "--json").stdout), urls)
        ndjson = self.command("urls", "--format", "ndjson").stdout
        self.assertEqual(len(ndjson.splitlines()), 1)
        self.assertEqual(json.loads(ndjson), urls)
        redacted = self.command("urls", "--redact").stdout.splitlines()
        self.assertEqual(len(redacted), 3)
        self.assertTrue(all("redact" in line.lower() for line in redacted))
        self.assertNotIn("example.test", "\n".join(redacted))

    def test_install_defaults_override_legacy_default_without_changing_explicit_selection(self):
        self.registry([True, False])
        registry = self.root / ".mozilla/firefox/profiles.ini"
        second = self.root / "profile1"
        (second / "sessionstore-backups/recovery.jsonlz4").write_bytes(
            fixtures.mozlz4({"windows": [{"tabs": [{"entries": [
                {"url": "https://install-default.test/"}], "index": 1}]}]}))
        original = registry.read_text()
        for install in (f"[InstallSynthetic]\nDefault={second}\nLocked=1\n",
                        "[InstallSynthetic]\nDefault=../../profile1\nLocked=1\n"):
            for content in (install + original, original + install):
                registry.write_text(content)
                self.assertEqual(self.run_cli("urls").stdout, "https://install-default.test/\n")
                self.assertIn("example.test", self.run_cli(
                    "urls", "--profile", "Profile0").stdout)
        registry.write_text(original + f"[InstallA]\nDefault={second}\n"
                            f"[InstallB]\nDefault={self.profile}\n")
        self.assertIn("--profile", self.run_cli("tabs", code=2).stderr)
        self.run_cli("tabs", "--profile", "Profile1", "--json")
        # Unregistered and nonexistent install defaults must not invent profiles.
        registry.write_text(original + f"[InstallA]\nDefault={self.root}\n"
                            "[InstallB]\nDefault=missing\n")
        self.assertIn("example.test", self.run_cli("urls").stdout)

    def test_duplicate_profile_paths_do_not_create_default_ambiguity(self):
        self.registry([True, False])
        registry = self.root / ".mozilla/firefox/profiles.ini"
        registry.write_text(registry.read_text() +
            f"[Profile2]\nName=Alias\nIsRelative=0\nPath={self.profile}\nDefault=1\n")
        self.run_cli("tabs", "--json")
        self.run_cli("tabs", "--profile", "Alias", "--json")
        # A repeated nonadjacent path must not mask actual ambiguity either.
        self.run_cli("extract", "-b", "firefox", "--url", URL, "-ac", code=2)

    def test_missing_registry_and_snapshot_have_distinct_actionable_errors(self):
        missing = self.run_cli("tabs", "--json", "--color", "always", code=3)
        self.assertIn("No matching Firefox profile", missing.stderr)
        self.assertIn("about:profiles", missing.stderr)
        self.registry([True, False])
        (self.profile / "sessionstore-backups/recovery.jsonlz4").unlink()
        # Profile1 still has a valid snapshot, but it must not be substituted.
        missing = self.run_cli("tabs", "--json", "--color", "always", code=3)
        self.assertIn("no saved session snapshot", missing.stderr)
        self.assertIn("exit normally", missing.stderr)
        self.assertIn("Restore previous session", missing.stderr)
        self.assertIn("--profile", missing.stderr)
        self.assertNotIn("\x1b", missing.stderr)
        self.run_cli("tabs", "--profile", "Profile1", "--json")

    def test_metadata_commands_do_not_open_cookie_database(self):
        self.db.close()
        (self.profile / "cookies.sqlite").unlink()
        os.mkfifo(self.profile / "cookies.sqlite", 0o600)
        self.registry([True])
        for command in ("profiles", "tabs", "urls"):
            self.run_cli(command, "--json")

    def test_short_refs_formal_ids_and_private_cache(self):
        tabs = json.loads(self.command("tabs", "--json").stdout)
        self.assertRegex(tabs[0]["ref"], r"^[1-9][0-9]*:[1-9][0-9]*$")
        self.assertNotEqual(tabs[0]["id"], tabs[0]["ref"])
        for ref in (tabs[0]["ref"], tabs[0]["id"]):
            self.assertEqual(json.loads(self.command("session", "--tab", ref, "--json").stdout)["count"], 3)
            self.assertEqual(self.command("urls", "--tab", ref).stdout.strip(), tabs[0]["url"])
        self.command("session", "--tab", tabs[0]["id"], "--url", URL + "/wrong", code=3)
        for path in self.cache.parent.iterdir():
            self.assertEqual(path.stat().st_mode & 0o777, 0o600)
            text = path.read_text()
            for private in (str(self.profile), "https://", "example.test", "Fixture", *SECRETS):
                self.assertNotIn(private, text)
        self.assertEqual(self.cache.parent.stat().st_mode & 0o777, 0o700)

    def test_short_ref_missing_expired_profile_context_and_stale(self):
        self.command("session", "--tab", "1:1", code=3)
        tabs = json.loads(self.command("tabs", "--json").stdout)
        ref = tabs[0]["ref"]
        cache = json.loads(self.cache.read_text())
        for created in (int(time.time()) - 3600, int(time.time()) + 3600):
            self.cache.write_text(json.dumps(dict(cache, created=created)))
            result = self.command("session", "--tab", ref, code=3)
            self.assertIn("tabs", result.stderr)
        self.cache.write_text(json.dumps(cache))
        other = self.root / "other"
        fixtures.fixture(other).close()
        self.run_cli("session", "--profile", str(other), "--tab", ref, code=3)
        self.command("session", "--tab", ref, "--context", "0", code=3)
        self.session_file([URL + "/changed"])
        self.command("session", "--tab", ref, code=3)

    def test_context_refs_and_unsafe_cache_fail_closed(self):
        self.command("tabs")
        self.assertEqual(json.loads(self.command("tabs", "--context", "2", "--json").stdout), [])
        self.command("cookies", "--tab", "1:1", code=3)
        self.assertEqual(json.loads(self.cache.read_text())["entries"], [])
        empty_profile = self.root / "empty-profile"
        empty_profile.mkdir()
        backup = empty_profile / "sessionstore-backups"
        backup.mkdir()
        (backup / "recovery.jsonlz4").write_bytes(fixtures.mozlz4({"windows": []}))
        self.command("tabs")
        self.assertEqual(json.loads(self.run_cli("tabs", "--profile", str(empty_profile),
                                                 "--json").stdout), [])
        self.command("cookies", "--tab", "1:1", code=3)
        self.command("tabs", "--context", "0")
        self.assertEqual(json.loads(self.command("session", "--tab", "1:1", "--context", "0",
                                                 "--json").stdout)["count"], 3)
        self.command("session", "--tab", "1:1", code=3)
        self.command("session", "--tab", "1:1", "--context", "2", code=3)
        self.cache.chmod(0o644)
        self.command("session", "--tab", "1:1", "--context", "0", code=3)
        self.cache.chmod(0o600)
        target = self.cache.with_name("synthetic-ref-target.json")
        self.cache.rename(target)
        self.cache.symlink_to(target)
        self.command("session", "--tab", "1:1", "--context", "0", code=3)

    def test_human_headings_and_control_escaping(self):
        self.session_file(title="日本語 🦊\x1b]0;INJECTED\x07\nFAKE\r\t\u0085")
        text = self.command("tabs", "--color", "never").stdout
        self.assertIn("日本語", text)
        self.assertIn("1:1", text)
        self.assertIn("context", text.lower())
        self.assertNotIn("\x1b", text)
        self.assertNotIn("\x07", text)
        self.assertNotIn("\u0085", text)
        self.assertNotIn("\nFAKE", text)
        self.assertNotIn('"timings_ms"', text)
        self.session_file(title="")
        self.assertIn("Title:", self.command("tabs").stdout)
        self.db.execute("UPDATE moz_cookies SET value=? WHERE name='sessionid'",
                        ("TEST-ESC\x1b]0;BAD\x07\nFORGED",))
        self.db.commit()
        cookies = self.command("cookies", URL, "--color", "never").stdout
        for label in ("Name", "Value", "Domain", "Path", "Expiry"):
            self.assertIn(label, cookies)
        self.assertNotIn("\x1b", cookies)
        self.assertNotIn("\nFORGED", cookies)
        session = self.command("session", URL).stdout.lower()
        self.assertIn("candidate", session)
        self.assertNotIn("logged in", session)
        self.assertNotIn('"timings_ms"', session)

    def test_url_controls_do_not_forge_lines(self):
        self.session_file([URL + "\nhttps://forged.test/\x1b]0;BAD\x07"])
        text = self.command("urls").stdout
        self.assertEqual(len(text.splitlines()), 1)
        self.assertNotIn("\x1b", text)
        self.assertNotIn("\x07", text)

    def terminal(self, args, actions=(), env=None, stdout_tty=False):
        """Keep data separate from terminal prompts; synchronize each selection."""
        master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 32, 0, 0))
        attrs = termios.tcgetattr(slave)
        attrs[3] &= ~termios.ECHO
        termios.tcsetattr(slave, termios.TCSANOW, attrs)
        process = subprocess.Popen([BINARY, *args], env=env or self.env,
            stdin=slave, stderr=slave, stdout=slave if stdout_tty else subprocess.PIPE)
        os.close(slave)
        terminal = bytearray()

        def read_prompt():
            deadline = time.monotonic() + 5
            start = len(terminal)
            while b"Number (" not in terminal[start:]:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    self.fail("Picker prompt timed out: " + repr(bytes(terminal)))
                ready, _, _ = select.select([master], [], [], remaining)
                if ready:
                    try:
                        chunk = os.read(master, 65536)
                    except OSError as error:
                        if error.errno == errno.EIO:
                            self.fail("Picker exited before prompt: " + repr(bytes(terminal)))
                        raise
                    if not chunk:
                        self.fail("Picker closed before prompt")
                    terminal.extend(chunk)

        try:
            for action in actions:
                read_prompt()
                if isinstance(action, tuple):
                    callback, answer = action
                    callback()
                    os.write(master, answer)
                else:
                    os.write(master, action)
            # Drain the PTY before waiting: long renderers must not deadlock.
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                ready, _, _ = select.select([master], [], [], 0.05)
                if ready:
                    try:
                        chunk = os.read(master, 65536)
                    except OSError as error:
                        if error.errno == errno.EIO:
                            break
                        raise
                    if not chunk:
                        break
                    terminal.extend(chunk)
                elif process.poll() is not None:
                    break
            output, _ = process.communicate(timeout=2)
            return process.returncode, (output or b"").decode(), terminal.decode()
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=2)
            os.close(master)

    def test_color_tty_environment_and_explicit_overrides(self):
        args = ["tabs", "--profile", str(self.profile)]
        for mode, changes, colored in (
            ("auto", {}, True), ("auto", {"NO_COLOR": "1"}, False),
            ("auto", {"NO_COLOR": ""}, True), ("auto", {"TERM": "dumb"}, False),
            ("always", {"NO_COLOR": "1", "TERM": "dumb"}, True),
            ("never", {}, False)):
            with self.subTest(mode=mode, changes=changes):
                code, _, terminal = self.terminal(args + ["--color", mode],
                    env=dict(self.env, **changes), stdout_tty=True)
                self.assertEqual(code, 0, terminal)
                self.assertEqual(bool(ANSI.search(terminal)), colored)
        self.assertNotIn("\x1b", self.run_cli(*args).stdout)
        self.assertRegex(self.run_cli(*args, "--color", "always").stdout, ANSI)

    def test_machine_and_output_files_are_always_ansi_free(self):
        for command, target in (("tabs", ()), ("urls", ()),
                                ("cookies", (URL,)), ("session", (URL,))):
            for format in ("json", "ndjson"):
                text = self.command(command, *target, "--color", "always", "--format", format).stdout
                self.assertNotIn("\x1b", text)
                json.loads(text)
            code, _, terminal = self.terminal(
                [command, "--profile", str(self.profile), *target, "--json", "--color", "always"],
                stdout_tty=True)
            self.assertEqual(code, 0, terminal)
            self.assertNotIn("\x1b", terminal)
            json.loads(terminal)
            output = self.root / (command + ".txt")
            self.command(command, *target, "--color", "always", "--output", str(output))
            self.assertNotIn("\x1b", output.read_text())
            self.assertEqual(output.stat().st_mode & 0o777, 0o600)
        text = self.command("session", URL, "--json", "--redact").stdout
        for secret in (*SECRETS, str(self.profile), URL):
            self.assertNotIn(secret, text)

    def test_picker_success_cancel_eof_and_non_tty(self):
        args = ["session", "--profile", str(self.profile), "--pick", "--json"]
        code, output, terminal = self.terminal(args, [b"1\n"])
        self.assertEqual(code, 0, terminal)
        self.assertEqual(json.loads(output)["count"], 3)
        for secret in SECRETS:
            self.assertNotIn(secret, terminal)
        for choice in (b"q\n", b"\n", b"\x04", b"999\n"):
            code, output, terminal = self.terminal(args, [choice])
            self.assertNotEqual(code, 0)
            self.assertEqual(output, "")
            for secret in SECRETS:
                self.assertNotIn(secret, terminal)
        result = self.run_cli(*args, code=2)
        self.assertIn("TTY", result.stderr)

    def test_picker_cancel_reads_only_metadata(self):
        self.db.close()
        (self.profile / "cookies.sqlite").unlink()
        os.mkfifo(self.profile / "cookies.sqlite", 0o600)
        code, output, terminal = self.terminal(
            ["cookies", "--profile", str(self.profile), "--pick"], [b"q\n"])
        self.assertNotEqual(code, 0)
        self.assertEqual(output, "")
        self.assertIn("metadata", terminal.lower())

    def test_picker_profile_selection_and_snapshot_revalidation(self):
        self.registry([False, False])
        code, output, terminal = self.terminal(["cookies", "--pick", "--json"], [b"1\n", b"1\n"])
        self.assertEqual(code, 0, terminal)
        self.assertEqual(json.loads(output)["count"], 4)
        self.assertIn("profile", terminal.lower())
        self.assertIn("tab", terminal.lower())

        def change_snapshot():
            self.session_file([URL + "/replaced"])

        # Mutate metadata and supply the answer at the same prompt.
        code, output, terminal = self.terminal(
            ["session", "--profile", str(self.profile), "--pick", "--json"],
            [(change_snapshot, b"1\n")])
        self.assertEqual(code, 3, terminal)
        self.assertEqual(output, "")
        for secret in SECRETS:
            self.assertNotIn(secret, terminal)


if __name__ == "__main__":
    unittest.main(verbosity=2)
