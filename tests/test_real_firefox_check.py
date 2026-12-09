#!/usr/bin/env python3
"""Synthetic-only safety guards; never run browsers or read user profiles."""

from contextlib import ExitStack, contextmanager, redirect_stderr, redirect_stdout
import copy
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
import traceback
from types import SimpleNamespace
import unittest
from unittest import mock


# Import the checker without generating a second file or invoking its CLI.
sys.dont_write_bytecode = True
CHECKER_PATH = Path(__file__).with_name("check_real_firefox.py")
SYNTHETIC_SECRET = "SYNTHETIC-ONLY-DO-NOT-PRINT"
NOW = 2000000000
INSTANCE = "a" * 32
UID = 4242


@contextmanager
def forbid_external_effects():
    """Fail closed if a regression tries real I/O instead of a local mock."""
    targets = (
        "subprocess.run", "subprocess.Popen",
        "socket.socket", "socket.create_connection",
        "urllib.request.urlopen", "urllib.request.OpenerDirector.open",
        "tempfile.TemporaryDirectory",
        "pathlib.Path.expanduser", "pathlib.Path.resolve",
        "pathlib.Path.open", "pathlib.Path.read_bytes", "pathlib.Path.read_text",
    )
    with ExitStack() as stack:
        guards = [
            stack.enter_context(mock.patch(
                target, side_effect=AssertionError("external effect forbidden")))
            for target in targets
        ]
        yield guards
        for guard in guards:
            guard.assert_not_called()


def load_checker():
    spec = importlib.util.spec_from_file_location("synthetic_firefox_checker", CHECKER_PATH)
    module = importlib.util.module_from_spec(spec)
    with forbid_external_effects(), mock.patch(
            "urllib.request.build_opener",
            side_effect=AssertionError("opener construction forbidden")) as opener:
        spec.loader.exec_module(module)
        opener.assert_not_called()
    return module


def cookie_record(**changes):
    record = {
        "name": "synthetic_session",
        "value": SYNTHETIC_SECRET,
        "domain": "github.com",
        "host_only": True,
        "path": "/",
        "secure": True,
        "http_only": True,
        "same_site": "lax",
        "session_only": False,
        "expires": NOW + 3600,
        "origin_attributes": "",
        "context": "0",
        "partition": "",
    }
    record.update(changes)
    return record


def owned_manifest(**changes):
    manifest = {
        "instance": INSTANCE,
        "browser": "firefox",
        "temporary": True,
        "uid": UID,
        "webdriver_http": "http://127.0.0.1:4444",
        "webdriver_session": "synthetic-session-123",
    }
    manifest.update(changes)
    return manifest


class RealFirefoxCheckGuards(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.checker = load_checker()

    def setUp(self):
        self.effects = self.enterContext(forbid_external_effects())
        self.enterContext(mock.patch.object(self.checker.time, "time", return_value=NOW))

    def test_import_has_no_runtime_effects(self):
        with mock.patch.dict("os.environ", {}, clear=True):
            module = load_checker()
        self.assertTrue(callable(module.main))
        self.assertTrue(callable(module.cookie_for_webdriver))

    def test_missing_opt_in_never_calls_execution_or_profile_resolution(self):
        for arguments in ([], ["--temporary-session-lifetime"],
                          ["--profile", "/synthetic/forbidden-profile", "--context", "0"]):
            with self.subTest(arguments=arguments), \
                    mock.patch.object(sys, "argv", ["check_real_firefox.py", *arguments]), \
                    mock.patch.dict("os.environ", {}, clear=True), \
                    mock.patch.object(self.checker, "execute_check") as execute, \
                    mock.patch.object(self.checker, "select_profile") as select, \
                    mock.patch.object(self.checker, "run_native") as native:
                output, errors = io.StringIO(), io.StringIO()
                with redirect_stdout(output), redirect_stderr(errors):
                    status = self.checker.main()
                self.assertEqual(status, 2)
                report = json.loads(output.getvalue())
                self.assertEqual(report["status"], "FAIL")
                self.assertEqual(report["diagnostic"], "explicit_real_profile_opt_in_required")
                self.assertFalse(report["source_profile_launched"])
                self.assertEqual(report["imported_cookie_count"], 0)
                self.assertEqual(errors.getvalue(), "")
                self.assertNotIn("/synthetic/forbidden-profile", output.getvalue())
                execute.assert_not_called()
                select.assert_not_called()
                native.assert_not_called()

    def test_help_needs_no_profile_environment_or_browser(self):
        with mock.patch.object(sys, "argv", ["check_real_firefox.py", "--help"]), \
                mock.patch.dict("os.environ", {}, clear=True), \
                mock.patch.object(self.checker, "execute_check") as execute, \
                mock.patch.object(self.checker, "select_profile") as select:
            output, errors = io.StringIO(), io.StringIO()
            with redirect_stdout(output), redirect_stderr(errors):
                with self.assertRaises(SystemExit) as caught:
                    self.checker.main()
            self.assertEqual(caught.exception.code, 0)
            self.assertIn("--allow-real-profile", output.getvalue())
            self.assertIn("--temporary-session-lifetime", output.getvalue())
            self.assertEqual(errors.getvalue(), "")
            execute.assert_not_called()
            select.assert_not_called()

    def test_private_directory_uses_tempfile_default_and_cleans_up(self):
        report = {}
        temporary = mock.Mock(name="synthetic_temporary_directory")
        temporary.name = "/synthetic/temporary-checker"
        with mock.patch.object(self.checker.tempfile, "TemporaryDirectory",
                               return_value=temporary) as create, \
                mock.patch.object(Path, "exists", return_value=False), \
                mock.patch.object(self.checker, "execute_check") as execute, \
                mock.patch.object(self.checker, "select_profile") as select:
            with self.checker.private_directory(report) as root:
                self.assertEqual(root, Path(temporary.name))
                temporary.cleanup.assert_not_called()
            create.assert_called_once_with(prefix="bsess-real-firefox-")
            temporary.cleanup.assert_called_once_with()
            self.assertTrue(report["temporary_directory_removed"])
            execute.assert_not_called()
            select.assert_not_called()

    def test_unknown_lifetime_requires_explicit_temporary_policy(self):
        for expiry in (None, NOW + 3600):
            for missing_flag in (False, True):
                with self.subTest(expiry=expiry, missing_flag=missing_flag):
                    record = cookie_record(session_only=None, expires=expiry)
                    if missing_flag:
                        del record["session_only"]
                    before = copy.deepcopy(record)
                    with self.assertRaisesRegex(
                            self.checker.CheckFailure,
                            "^unknown_lifetime_requires_temporary_session_lifetime$"):
                        self.checker.cookie_for_webdriver(record)
                    translated = self.checker.cookie_for_webdriver(
                        record, temporary_session_lifetime=True)
                    self.assertNotIn("expiry", translated)
                    self.assertNotIn("session_only", translated)
                    self.assertEqual(record, before)
                    self.assertEqual(translated["value"], SYNTHETIC_SECRET)

    def test_known_lifetimes_preserve_expiry_or_remain_session_only(self):
        for session_only in (False, True):
            for temporary_policy in (False, True):
                with self.subTest(session_only=session_only, temporary_policy=temporary_policy):
                    record = cookie_record(session_only=session_only)
                    before = copy.deepcopy(record)
                    translated = self.checker.cookie_for_webdriver(record, temporary_policy)
                    if session_only:
                        self.assertNotIn("expiry", translated)
                    else:
                        self.assertEqual(translated["expiry"], NOW + 3600)
                    self.assertEqual(record, before)
        for expiry in (None, NOW, NOW - 1, NOW + 0.5, True, "tomorrow",
                       float("nan"), float("inf")):
            with self.subTest(invalid_expiry=repr(expiry)):
                with self.assertRaises(self.checker.CheckFailure):
                    self.checker.cookie_for_webdriver(cookie_record(expires=expiry))

    def test_cookie_scope_boundaries_and_host_only_semantics(self):
        for path in ("/", "/settings", "/settings/", "/settings/profile"):
            for domain, host_only in (("github.com", True), (".github.com", False)):
                with self.subTest(path=path, domain=domain):
                    translated = self.checker.cookie_for_webdriver(
                        cookie_record(domain=domain, host_only=host_only, path=path))
                    self.assertEqual(translated["path"], path)
                    self.assertEqual(translated["secure"], True)
                    self.assertEqual(translated["httpOnly"], True)
                    self.assertEqual(translated["sameSite"], "Lax")
                    if host_only:
                        self.assertNotIn("domain", translated)
                    else:
                        self.assertEqual(translated["domain"], ".github.com")
        invalid = (
            {"domain": "example.invalid"},
            {"domain": ".example.invalid", "host_only": False},
            {"domain": "github.com.example.invalid"},
            {"domain": ".com", "host_only": False},
            {"domain": ".github.com", "host_only": True},
            {"domain": "github.com", "host_only": False},
            {"host_only": None},
            {"path": "/set"},
            {"path": "/settings/pro"},
            {"path": "/settings/profiles"},
            {"path": "/settings/profile/"},
            {"path": "settings"},
        )
        for changes in invalid:
            with self.subTest(changes=changes):
                with self.assertRaises(self.checker.CheckFailure):
                    self.checker.cookie_for_webdriver(cookie_record(**changes))

    def test_unknown_or_unsupported_isolation_and_security_are_rejected(self):
        invalid = (
            {"partition": "(https,github.com)"},
            {"partition": None},
            {"partition_key_opaque": True},
            {"origin_attributes": None},
            {"origin_attributes": "^partitionKey=%28https%2Cgithub.com%29"},
            {"origin_attributes": "^userContextId=2"},
            {"origin_attributes": "^privateBrowsingId=1"},
            {"origin_attributes": "^firstPartyDomain=github.com"},
            {"origin_attributes": "^futureIsolation=0"},
            {"origin_attributes": "^userContextId=0&userContextId=0"},
            {"origin_attributes": "userContextId=0"},
            {"context": None},
            {"context": "2"},
            {"secure": None},
            {"secure": 1},
            {"http_only": None},
            {"http_only": "true"},
            {"same_site": None},
            {"same_site": "unspecified"},
            {"same_site": 1},
        )
        for changes in invalid:
            with self.subTest(changes=changes):
                with self.assertRaises(self.checker.CheckFailure):
                    self.checker.cookie_for_webdriver(cookie_record(**changes))
        defaults = "^userContextId=0&privateBrowsingId=0&firstPartyDomain=&geckoViewSessionContextId="
        for same_site in ("none", "lax", "strict"):
            with self.subTest(supported_same_site=same_site):
                translated = self.checker.cookie_for_webdriver(
                    cookie_record(origin_attributes=defaults, same_site=same_site))
                self.assertEqual(translated["sameSite"], same_site.capitalize())

    def test_webdriver_constructor_requires_owned_loopback_manifest(self):
        with mock.patch.object(self.checker.os, "getuid", return_value=UID), \
                mock.patch.object(self.checker.urllib.request, "build_opener") as build:
            driver = self.checker.WebDriver(owned_manifest(), INSTANCE)
            self.assertEqual(driver.base,
                             "http://127.0.0.1:4444/session/synthetic-session-123")
            self.assertIs(driver.opener, build.return_value)
            build.return_value.open.assert_not_called()
            handlers = build.call_args.args
            self.assertEqual(handlers[0].proxies, {})
            self.assertIsNone(handlers[1].redirect_request(None, None, None, None))
            invalid = (
                {"instance": "b" * 32},
                {"uid": UID + 1},
                {"temporary": False},
                {"temporary": 1},
                {"browser": "chrome"},
                {"webdriver_http": "http://localhost:4444"},
                {"webdriver_http": "http://192.0.2.1:4444"},
                {"webdriver_http": "https://127.0.0.1:4444"},
                {"webdriver_http": "http://127.0.0.1:0"},
                {"webdriver_http": "http://127.0.0.1:65536"},
                {"webdriver_http": "http://user:password@127.0.0.1:4444"},
                {"webdriver_http": "http://127.0.0.1:4444/path"},
                {"webdriver_http": "http://127.0.0.1:4444?query"},
                {"webdriver_session": None},
                {"webdriver_session": ""},
                {"webdriver_session": "../session"},
                {"webdriver_session": "session?query"},
                {"webdriver_session": "a" * 129},
            )
            for changes in invalid:
                with self.subTest(changes=changes):
                    build.reset_mock()
                    # urlsplit().port rejects out-of-range ports itself; main()
                    # suppresses this exception just like other malformed input.
                    expected = (ValueError if changes.get("webdriver_http") ==
                                "http://127.0.0.1:65536" else self.checker.CheckFailure)
                    with self.assertRaises(expected):
                        self.checker.WebDriver(owned_manifest(**changes), INSTANCE)
                    build.assert_not_called()
            with self.assertRaises(self.checker.CheckFailure):
                self.checker.WebDriver(None, INSTANCE)

    def test_safe_version_suppresses_non_version_text(self):
        for version in ("161", "161.0", "0.37.1", "158.0.8127.88"):
            with self.subTest(version=version):
                self.assertEqual(self.checker.safe_version(version), version)
        for value in (None, 161, [], SYNTHETIC_SECRET, "161.0 secret",
                      "161.0\n", "\x1b[31m161.0", "/synthetic/profile/161.0"):
            with self.subTest(type=type(value).__name__):
                self.assertEqual(self.checker.safe_version(value), "unknown")

    def test_native_invalid_replies_and_errors_never_reveal_contents(self):
        cases = (
            (SimpleNamespace(returncode=1, stdout=SYNTHETIC_SECRET.encode(),
                             stderr=SYNTHETIC_SECRET.encode()), None,
             "native_command_failed"),
            (SimpleNamespace(returncode=0, stdout=SYNTHETIC_SECRET.encode(),
                             stderr=SYNTHETIC_SECRET.encode()), None,
             "native_result_invalid"),
            (SimpleNamespace(returncode=0, stdout=b"\xff" + SYNTHETIC_SECRET.encode(),
                             stderr=b""), None, "native_result_invalid"),
            (SimpleNamespace(returncode=0, stdout=b"x" * 65, stderr=b""), None,
             "native_result_too_large"),
            (None, OSError(SYNTHETIC_SECRET), "native_execution_failed"),
            (None, subprocess.TimeoutExpired(["synthetic"], 1, output=SYNTHETIC_SECRET),
             "native_execution_failed"),
        )
        for reply, failure, expected in cases:
            with self.subTest(expected=expected, failure_type=type(failure).__name__), \
                    mock.patch.object(self.checker.subprocess, "run",
                                      return_value=reply, side_effect=failure) as native, \
                    mock.patch.object(self.checker, "LIMIT", 64):
                output, errors = io.StringIO(), io.StringIO()
                with redirect_stdout(output), redirect_stderr(errors):
                    try:
                        self.checker.run_native(Path("/synthetic/bsess"), {}, "profiles")
                    except self.checker.CheckFailure as caught:
                        self.assertEqual(str(caught), expected)
                        rendered = "".join(traceback.format_exception(caught))
                    else:
                        self.fail("unsafe native reply was accepted")
                self.assertNotIn(SYNTHETIC_SECRET, rendered)
                self.assertEqual(output.getvalue(), "")
                self.assertEqual(errors.getvalue(), "")
                self.assertNotIn(SYNTHETIC_SECRET, repr(native.call_args))


if __name__ == "__main__":
    unittest.main()
