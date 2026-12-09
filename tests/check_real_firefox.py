#!/usr/bin/env python3
"""Test-only GitHub read-only check; never registered in automatic test suites.

Run --help first. Real execution requires --allow-real-profile and explicit
SESHPEEK_FIREFOX_BINARY / SESHPEEK_GECKODRIVER_BINARY environment variables
(legacy BSESS_* names remain accepted).
The source profile is never launched. Native output, cookies and response HTML
stay in memory; only the disposable managed browser may persist imported cookies.
No login, logout, revocation, settings changes or arbitrary target URL is offered.
When native session_only is unknown (e.g. Firefox schema 17 without isSession),
--temporary-session-lifetime explicitly allows limited reuse as a session cookie
in the disposable profile only. The source lifetime is never inferred, and this
check makes no claim of complete attribute/TTL restoration.
"""

import argparse
from contextlib import contextmanager
import json
import math
import os
from pathlib import Path
import re
import resource
import signal
import stat
import subprocess
import sys
import tempfile
import time
import urllib.parse
import urllib.request


ORIGIN = "https://github.com/"
SCOPE = "https://github.com/settings/profile"
LIMIT = 32 * 1024 * 1024

# HTML and account identity never cross the WebDriver response boundary.
# Abort limits even a fetch that stalls after receiving headers.
READ_ONLY_CHECK = """
const done = arguments[arguments.length - 1];
const controller = new AbortController();
const timer = setTimeout(() => controller.abort(), 25000);
(async () => {
  try {
    const response = await fetch("https://github.com/settings/profile", {
      method: "GET", credentials: "include", redirect: "follow",
      cache: "no-store", signal: controller.signal
    });
    const url = new URL(response.url);
    const html = await response.text();
    const document = new DOMParser().parseFromString(html, "text/html");
    const meta = document.querySelector('meta[name="user-login"]');
    const login = url.pathname === "/login" ||
                  url.pathname.startsWith("/login/");
    done({
      status: response.status,
      github_origin: url.origin === "https://github.com",
      settings_profile: url.pathname === "/settings/profile",
      login_path: login,
      redirected: response.redirected,
      user_login_present: !!(meta && (meta.content || "").trim())
    });
  } catch (_) {
    done({request_failed: true});
  } finally {
    clearTimeout(timer);
  }
})();
"""


class CheckFailure(Exception):
    """Only fixed, non-sensitive labels may be used as messages."""


class SafeParser(argparse.ArgumentParser):
    def error(self, _message):
        # argparse's usual error may echo a personal path from argv.
        self.exit(2, "status=FAIL diagnostic=invalid_arguments; use --help\n")


def require(condition, label):
    if not condition:
        raise CheckFailure(label)


def run_native(binary, env, *arguments):
    try:
        result = subprocess.run(
            [str(binary), *arguments, "--format", "json"],
            env=env, capture_output=True, timeout=75, check=False,
        )
    except (OSError, subprocess.SubprocessError):
        raise CheckFailure("native_execution_failed") from None
    require(result.returncode == 0, "native_command_failed")
    require(len(result.stdout) <= LIMIT, "native_result_too_large")
    try:
        return json.loads(result.stdout)
    except (ValueError, UnicodeError):
        raise CheckFailure("native_result_invalid") from None


def select_profile(binary, env, selected):
    # Resolve against the ordinary HOME before creating an isolated environment.
    if selected is None:
        profiles = run_native(binary, env, "profiles", "-b", "firefox")
        require(isinstance(profiles, list) and len(profiles) == 1,
                "source_profile_not_unique")
        require(isinstance(profiles[0], dict), "source_profile_metadata_invalid")
        selected = profiles[0].get("path")
    require(isinstance(selected, str) and bool(selected), "source_profile_required")
    profile = Path(selected).expanduser().resolve(strict=True)
    require(profile.is_dir(), "source_profile_invalid")
    return profile


def explicit_executable(env, variable):
    value = env.get(variable)
    if value is None and variable.startswith("SESHPEEK_"):
        value = env.get("BSESS_" + variable[len("SESHPEEK_"):])
    require(isinstance(value, str) and os.path.isabs(value),
            "explicit_browser_binaries_required")
    binary = Path(value).resolve(strict=True)
    require(binary.is_file() and os.access(binary, os.X_OK),
            "browser_binary_unavailable")
    return str(binary)


def select_context(binary, env, profile, selected):
    # Native tabs supplies metadata only. Ignore titles, histories and unrelated
    # sites, and never output a source tab URL or reference.
    tabs = run_native(binary, env, "tabs", "-b", "firefox",
                      "--profile", str(profile), "--backend", "offline")
    require(isinstance(tabs, list), "source_tab_metadata_invalid")
    contexts = set()
    for tab in tabs:
        if not isinstance(tab, dict) or not isinstance(tab.get("url"), str):
            continue
        try:
            parsed = urllib.parse.urlsplit(tab["url"])
            is_github = parsed.scheme == "https" and parsed.hostname == "github.com"
        except ValueError:
            is_github = False
        if is_github:
            context = tab.get("context")
            require(isinstance(context, str) and re.fullmatch(r"0|[1-9][0-9]*", context),
                    "github_tab_context_unknown")
            contexts.add(context)
    require(bool(contexts), "github_source_tab_not_found")
    if selected is None:
        require(contexts == {"0"}, "explicit_context_required_use_context_0")
        selected = "0"
    require(selected in contexts, "selected_github_context_not_found")
    # W3C cookie import here supports only the default container. Never silently
    # transplant another container into a different isolation context.
    require(selected == "0", "nondefault_container_restore_unsupported")
    return selected


def cookie_for_webdriver(record, temporary_session_lifetime=False):
    """Translate only supported default-context, unpartitioned Firefox records."""
    require(isinstance(record, dict), "cookie_record_invalid")
    for key in ("name", "value", "domain", "path"):
        require(isinstance(record.get(key), str), "cookie_fields_unknown")
    require(bool(record["name"]), "cookie_name_invalid")
    # This fixed test excludes public-suffix and unrelated-host cookies.
    require(record["domain"].lower() in ("github.com", ".github.com"),
            "cookie_domain_out_of_scope")
    host_only = record.get("host_only")
    require(type(host_only) is bool, "cookie_host_only_unknown")
    require(host_only == (not record["domain"].startswith(".")),
            "cookie_host_only_inconsistent")
    path = record["path"]
    require(path.startswith("/") and (
        path == "/settings/profile" or
        ("/settings/profile".startswith(path) and
         (path.endswith("/") or "/settings/profile"[len(path):].startswith("/")))
    ), "cookie_path_out_of_scope")
    for key in ("secure", "http_only"):
        require(type(record.get(key)) is bool, "cookie_security_attributes_unknown")
    require(record.get("context") == "0", "cookie_context_unsupported")
    require(record.get("partition") == "", "cookie_partition_unsupported")
    require(not record.get("partition_key_opaque", False),
            "cookie_partition_unsupported")
    attributes = record.get("origin_attributes")
    require(isinstance(attributes, str), "cookie_origin_attributes_unknown")
    if attributes:
        require(attributes.startswith("^"), "cookie_origin_attributes_unsupported")
        seen = set()
        defaults = {
            "userContextId": "0", "privateBrowsingId": "0",
            "firstPartyDomain": "", "geckoViewSessionContextId": "",
        }
        for field in attributes[1:].split("&"):
            name, separator, value = field.partition("=")
            require(separator and name not in seen and name in defaults and
                    value == defaults[name], "cookie_origin_attributes_unsupported")
            seen.add(name)
    same_site = record.get("same_site")
    require(isinstance(same_site, str) and
            same_site.lower() in ("none", "lax", "strict"),
            "cookie_same_site_unsupported")
    cookie = {
        "name": record["name"], "value": record["value"], "path": path,
        "secure": record["secure"], "httpOnly": record["http_only"],
        "sameSite": same_site.capitalize(),
    }
    # Omitting domain is essential: specifying it would lose host-only semantics.
    if not host_only:
        cookie["domain"] = record["domain"]
    session_only = record.get("session_only")
    require(session_only is None or type(session_only) is bool,
            "cookie_lifetime_invalid")
    expiry = record.get("expires")
    require(expiry is None or (type(expiry) in (int, float) and math.isfinite(expiry)),
            "cookie_expiry_invalid")
    if session_only is None:
        # Unknown never becomes a claim about the source lifetime. This explicit
        # policy deliberately omits expiry only in the new disposable profile.
        require(temporary_session_lifetime,
                "unknown_lifetime_requires_temporary_session_lifetime")
        if expiry is not None and expiry > 0:
            require(expiry > time.time(), "cookie_expired")
    elif session_only is False:
        require(expiry is not None and expiry > time.time(), "cookie_expiry_unknown_or_expired")
        require(expiry == int(expiry) and expiry <= 2**53 - 1,
                "cookie_expiry_unsupported")
        cookie["expiry"] = int(expiry)
    # An explicit session cookie never receives expiry, even if its source has one.
    return cookie


class WebDriver:
    def __init__(self, manifest, instance):
        require(isinstance(manifest, dict) and
                manifest.get("instance") == instance and
                manifest.get("browser") == "firefox" and
                manifest.get("temporary") is True and
                manifest.get("uid") == os.getuid(), "managed_manifest_invalid")
        base = manifest.get("webdriver_http")
        session = manifest.get("webdriver_session")
        require(isinstance(base, str) and
                re.fullmatch(r"http://127\.0\.0\.1:[0-9]{1,5}", base),
                "managed_webdriver_endpoint_invalid")
        require(0 < urllib.parse.urlsplit(base).port < 65536,
                "managed_webdriver_endpoint_invalid")
        require(isinstance(session, str) and
                re.fullmatch(r"[A-Za-z0-9-]{1,128}", session),
                "managed_webdriver_session_invalid")
        self.base = base + "/session/" + session
        # Do not forward credentials to a proxy or follow a driver redirect.
        class NoRedirect(urllib.request.HTTPRedirectHandler):
            def redirect_request(self, *_args, **_kwargs):
                return None
        self.opener = urllib.request.build_opener(
            urllib.request.ProxyHandler({}), NoRedirect())

    def call(self, method, suffix, body=None):
        data = None if body is None else json.dumps(body).encode("utf-8")
        request = urllib.request.Request(
            self.base + suffix, data=data, method=method,
            headers={"Content-Type": "application/json"},
        )
        try:
            with self.opener.open(request, timeout=65) as response:
                raw = response.read(LIMIT + 1)
            require(len(raw) <= LIMIT, "webdriver_result_too_large")
            result = json.loads(raw)
        except CheckFailure:
            raise
        except Exception:
            # Driver errors may contain cookie values or private response details.
            raise CheckFailure("webdriver_request_failed") from None
        require(isinstance(result, dict) and "value" in result,
                "webdriver_result_invalid")
        value = result["value"]
        require(not (isinstance(value, dict) and "error" in value),
                "webdriver_command_failed")
        return value

    def navigate(self, url):
        require(url in (ORIGIN, SCOPE), "navigation_out_of_scope")
        self.call("POST", "/url", {"url": url})

    def probe(self):
        value = self.call("POST", "/execute/async",
                          {"script": READ_ONLY_CHECK, "args": []})
        require(isinstance(value, dict) and not value.get("request_failed"),
                "readonly_probe_failed")
        require(type(value.get("status")) is int, "readonly_probe_invalid")
        for key in ("github_origin", "settings_profile", "login_path",
                    "redirected", "user_login_present"):
            require(type(value.get(key)) is bool, "readonly_probe_invalid")
        require(value["github_origin"], "readonly_probe_origin_changed")
        return value


def safe_version(value):
    # Version output is allowlisted rather than trusting browser-generated text.
    if isinstance(value, str) and re.fullmatch(r"[0-9]{1,4}(?:\.[0-9]{1,8}){0,4}", value):
        return value
    return "unknown"


def interrupted(_signum, _frame):
    raise CheckFailure("interrupted")


@contextmanager
def private_directory(report):
    temporary = tempfile.TemporaryDirectory(prefix="bsess-real-firefox-")
    root = Path(temporary.name)
    try:
        yield root
    finally:
        temporary.cleanup()
        report["temporary_directory_removed"] = not root.exists()


def execute_check(args, report):
    # Avoid credential-bearing process core dumps. Never mutate the parent shell.
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    source_env = dict(os.environ)
    binary = args.binary.resolve(strict=True)
    require(binary.is_file() and os.access(binary, os.X_OK), "native_binary_unavailable")
    firefox = explicit_executable(source_env, "SESHPEEK_FIREFOX_BINARY")
    gecko = explicit_executable(source_env, "SESHPEEK_GECKODRIVER_BINARY")
    profile = select_profile(binary, source_env, args.profile)
    context = select_context(binary, source_env, profile, args.context)
    report["source_profile_selection_unambiguous"] = True
    report["github_tab_default_context_confirmed"] = context == "0"

    with private_directory(report) as root:
        for name in ("home", "runtime", "config", "data", "cache"):
            (root / name).mkdir(mode=0o700)
        env = dict(source_env, HOME=str(root / "home"),
                   XDG_RUNTIME_DIR=str(root / "runtime"),
                   XDG_CONFIG_HOME=str(root / "config"),
                   XDG_DATA_HOME=str(root / "data"),
                   XDG_CACHE_HOME=str(root / "cache"),
                   TMPDIR=str(root / "runtime"),
                   SESHPEEK_FIREFOX_BINARY=firefox, SESHPEEK_GECKODRIVER_BINARY=gecko,
                   DBUS_SESSION_BUS_ADDRESS="unix:path=" + str(root / "no-session-bus"),
                   DBUS_SYSTEM_BUS_ADDRESS="unix:path=" + str(root / "no-system-bus"))
        for name in ("DBUS_STARTER_ADDRESS", "DBUS_STARTER_BUS_TYPE",
                     "GNOME_KEYRING_CONTROL", "KDE_SESSION_VERSION", "KDE_FULL_SESSION",
                     "MOZ_LOG", "MOZ_LOG_FILE", "SSLKEYLOGFILE"):
            env.pop(name, None)
        # Only the native C extractor reads the source; no direct SQLite or profile
        # copy is performed here, and no --output or cookie-bearing argv is used.
        extracted = run_native(
            binary, env, "-b", "firefox", "--backend", "offline",
            "--profile", str(profile), "--url", SCOPE, "--context", context, "-ac")
        require(isinstance(extracted, dict) and
                extracted.get("validation") == "not-tested; candidates only",
                "native_validation_metadata_changed")
        source = extracted.get("source")
        require(extracted.get("browser") == "firefox" and
                extracted.get("backend") == "offline" and
                extracted.get("context") == context and
                isinstance(source, dict) and
                source.get("browser") == "firefox" and
                source.get("backend") == "offline" and
                source.get("persisted_only") is True and
                source.get("stale") is True,
                "native_source_metadata_unknown")
        require(type(source.get("schema_version")) is int,
                "native_source_schema_unknown")
        report["source_schema_version"] = source["schema_version"]
        report["source_persisted_only"] = source["persisted_only"]
        report["source_stale"] = source["stale"]
        report["native_validation_not_tested"] = True
        records = extracted.get("cookies")
        require(isinstance(records, list) and bool(records), "no_source_cookies")
        report["source_cookie_count"] = len(records)
        report["unknown_lifetime_cookie_count"] = sum(
            isinstance(record, dict) and record.get("session_only") is None
            for record in records)
        # Success means HTTP acceptance, not full lifetime/TTL fidelity or
        # capture of memory-only cookies. Keep the source flags unknown.
        report["source_lifetime_fully_known"] = report["unknown_lifetime_cookie_count"] == 0
        report["lifetime_policy"] = (
            "temporary-session-only-for-unknown; source lifetime not inferred"
            if args.temporary_session_lifetime else "known-source-lifetime-only")
        cookies = [cookie_for_webdriver(record, args.temporary_session_lifetime)
                   for record in records]
        report["source_partition_attributes_supported"] = True
        del records, extracted, source
        instance = None
        try:
            launched = run_native(
                binary, env, "browser", "launch", "firefox", "--temporary",
                "--headless", "--binary", firefox,
                "--timeout-ms", "60000")
            instance = launched.get("instance") if isinstance(launched, dict) else None
            require(isinstance(instance, str) and
                    re.fullmatch(r"[0-9a-f]{32}", instance), "managed_launch_invalid")
            runtime = root / "runtime" / "bsess"
            manifest_path = runtime / (instance + ".json")
            info = manifest_path.lstat()
            require(stat.S_ISREG(info.st_mode) and info.st_uid == os.getuid() and
                    not (info.st_mode & 0o077) and info.st_size <= 65536,
                    "managed_manifest_permissions_invalid")
            manifest = json.loads(manifest_path.read_bytes())
            driver = WebDriver(manifest, instance)
            capabilities = manifest.get("capabilities", {})
            require(isinstance(capabilities, dict) and
                    capabilities.get("browserName") == "firefox",
                    "managed_browser_identity_invalid")
            report["firefox_version"] = safe_version(capabilities.get("browserVersion"))
            report["geckodriver_version"] = safe_version(
                capabilities.get("moz:geckodriverVersion"))
            driver.call("POST", "/timeouts", {"script": 40000, "pageLoad": 45000})
            driver.navigate(ORIGIN)
            driver.call("DELETE", "/cookie")
            driver.navigate(SCOPE)
            baseline = driver.probe()
            report["baseline_status"] = baseline["status"]
            report["baseline_user_login_present"] = baseline["user_login_present"]
            report["baseline_unauthenticated"] = (
                not baseline["user_login_present"] and
                (baseline["login_path"] or baseline["status"] == 401))
            require(report["baseline_unauthenticated"], "baseline_not_unauthenticated")
            # Restore from a clean origin, not the unauthenticated redirect page.
            driver.navigate(ORIGIN)
            driver.call("DELETE", "/cookie")
            for cookie in cookies:
                driver.call("POST", "/cookie", {"cookie": cookie})
                report["imported_cookie_count"] += 1
            cookies.clear()
            restored = driver.probe()
            report["restored_status"] = restored["status"]
            report["restored_settings_profile"] = restored["settings_profile"]
            report["restored_user_login_present"] = restored["user_login_present"]
            report["restored_authenticated"] = (
                restored["status"] == 200 and restored["settings_profile"] and
                not restored["login_path"] and restored["user_login_present"])
            require(report["restored_authenticated"], "restored_not_authenticated")
        finally:
            cookies.clear()
            # Never call logout/revoke. Stop only this owned, isolated instance.
            # Also discover private manifests if launch completed but its output
            # could not be parsed (e.g. an interrupted parent).
            runtime = root / "runtime" / "bsess"
            owned = set()
            if isinstance(instance, str) and re.fullmatch(r"[0-9a-f]{32}", instance):
                owned.add(instance)
            if runtime.is_dir():
                owned.update(path.stem for path in runtime.glob("*.json")
                             if re.fullmatch(r"[0-9a-f]{32}", path.stem))
            for owned_instance in owned:
                stopped = run_native(
                    binary, env, "browser", "stop", "-b", "firefox",
                    "--instance", owned_instance, "--timeout-ms", "30000")
                require(isinstance(stopped, dict) and
                        stopped.get("status") == "stopped" and
                        stopped.get("temporary_data_removed") is True,
                        "managed_cleanup_failed")
            report["managed_stop_ok"] = bool(owned)
            report["managed_temporary_removed"] = (
                bool(owned) and all(not (runtime / ident).exists() and
                                    not (runtime / (ident + ".json")).exists()
                                    for ident in owned))
            require(not owned or report["managed_temporary_removed"],
                    "managed_cleanup_failed")
    report["temporary_directory_removed"] = not root.exists()
    require(report["temporary_directory_removed"], "temporary_cleanup_failed")


def main():
    parser = SafeParser(description=(
        "Opt-in, read-only GitHub session-restore check in a NEW temporary Firefox. "
        "Source cookies remain in memory; the disposable browser may persist them. "
        "Does not log in, log out, revoke sessions or change settings. "
        "Requires explicit SESHPEEK_FIREFOX_BINARY and SESHPEEK_GECKODRIVER_BINARY (or BSESS_*). "
        "Unknown lifetime requires --temporary-session-lifetime; this verifies "
        "limited reuse, not complete attribute/TTL restoration."))
    parser.add_argument("binary", type=Path, nargs="?", default=Path("build-native/seshpeek"),
                        help="native executable (default: build-native/seshpeek; bsess alias accepted)")
    parser.add_argument("--profile", metavar="DIRECTORY",
                        help="authorized existing Firefox directory; otherwise require exactly one "
                              "profile from seshpeek profiles before environment isolation")
    parser.add_argument("--context", metavar="ID",
                        help="explicit source context; only 0 is supported, and --context 0 "
                             "is required if GitHub tabs include other containers")
    parser.add_argument("--allow-real-profile", action="store_true",
                        help="explicitly authorize source-cookie extraction and read-only "
                             "https://github.com/settings/profile requests")
    parser.add_argument("--temporary-session-lifetime", action="store_true",
                        help="explicitly import unknown-lifetime cookies without expiry ONLY "
                             "in the disposable profile; source lifetime remains unknown, "
                             "and full attribute/TTL restoration is not claimed")
    args = parser.parse_args()
    report = {
        "status": "FAIL", "native_validation_not_tested": False,
        "source_profile_launched": False, "source_cookie_count": 0,
        "imported_cookie_count": 0, "baseline_unauthenticated": False,
        "unknown_lifetime_cookie_count": 0,
        "lifetime_policy": (
            "temporary-session-only-for-unknown; source lifetime not inferred"
            if args.temporary_session_lifetime else "known-source-lifetime-only"),
        "restored_authenticated": False, "managed_stop_ok": False,
        "managed_temporary_removed": False, "temporary_directory_removed": False,
    }
    if not args.allow_real_profile:
        report["diagnostic"] = "explicit_real_profile_opt_in_required"
        print(json.dumps(report, sort_keys=True))
        return 2
    for signum in (signal.SIGINT, signal.SIGTERM):
        signal.signal(signum, interrupted)
    try:
        execute_check(args, report)
        report["status"] = "PASS"
    except CheckFailure as error:
        report["diagnostic"] = str(error)
    except BaseException:
        # No traceback, native errors, URLs, identities, profiles or secrets.
        report["diagnostic"] = "check_failed"
    print(json.dumps(report, sort_keys=True))
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
