#!/usr/bin/env python3
"""Explicit opt-in real-browser smoke using only a synthetic loopback site."""
import argparse
import email.utils
import http.server
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time


class Fixture(http.server.BaseHTTPRequestHandler):
    # A favicon request must not change expiry between legacy/P1 comparisons.
    persistent_expiry = email.utils.formatdate(time.time() + 3600, usegmt=True)

    def do_GET(self):
        body = b"<!doctype html><title>bsess synthetic fixture</title>Local fixture only."
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Set-Cookie", "sessionid=TEST-LIVE-SESSION; HttpOnly; SameSite=Lax; Path=/")
        self.send_header("Set-Cookie", "csrftoken=TEST-LIVE-CSRF; SameSite=Lax; Path=/")
        self.send_header("Set-Cookie", "theme=TEST-LIVE-PREFERENCE; SameSite=Lax; Path=/")
        self.send_header("Set-Cookie", "auth_token=TEST-LIVE-PERSISTENT; Expires=" +
                         self.persistent_expiry + "; HttpOnly; SameSite=Lax; Path=/")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--browser", choices=["firefox", "chrome"], required=True)
    args = parser.parse_args()
    binary = str(args.binary.resolve())
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture)
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    url = f"http://127.0.0.1:{server.server_port}/"
    instance = None

    def run(*argv):
        completed = subprocess.run([binary, *argv, "--format", "json"], text=True,
                                   capture_output=True, timeout=60)
        if completed.returncode:
            # Diagnostics must already exclude credentials; do not print stdout.
            raise RuntimeError(f"exit={completed.returncode}: {completed.stderr}")
        return json.loads(completed.stdout)

    try:
        launch = run("browser", "launch", args.browser, "--temporary", "--headless",
                     "--url", url, "--timeout-ms", "30000")
        instance = launch.get("id") or launch.get("instance")
        if not isinstance(instance, str):
            raise RuntimeError("launch did not return a string instance id")
        flags = ["-b", args.browser, "--instance", instance]
        tabs = run("tabs", *flags)
        matching = [tab for tab in tabs if tab.get("url") == url]
        if len(matching) != 1:
            raise RuntimeError("fixture tab not found uniquely")
        selected = matching[0]["id"]
        deadline = time.monotonic() + 20
        while True:
            all_report = run(*flags, "--tab", selected, "-acs")
            records = all_report["cookies"]
            by_name = {c["name"]: c for c in records}
            if {"sessionid", "csrftoken", "theme", "auth_token"} <= by_name.keys():
                break
            if time.monotonic() >= deadline:
                raise RuntimeError("Synthetic page cookies did not become visible to live backend")
            time.sleep(0.05)
        assert by_name["sessionid"]["value"] == "TEST-LIVE-SESSION"
        assert by_name["csrftoken"]["value"] == "TEST-LIVE-CSRF"
        assert by_name["theme"]["value"] == "TEST-LIVE-PREFERENCE"
        assert by_name["auth_token"]["value"] == "TEST-LIVE-PERSISTENT"
        assert by_name["auth_token"]["session_only"] is False
        assert by_name["sessionid"]["http_only"] is True
        fetch = run(*flags, "--tab", selected, "-cf")
        assert {c["name"] for c in fetch["cookies"]} == {"sessionid", "csrftoken", "auth_token"}
        # Purpose entry points must preserve legacy scope, values and provenance.
        modern_cookies = run("cookies", "--instance", instance, "--tab", selected)
        assert modern_cookies["browser"] == args.browser
        current_records = [
            {k: v for k, v in c.items() if k not in ("role", "evidence", "rule_hints")}
            for c in modern_cookies["cookies"]]
        old_records = [
            {k: v for k, v in c.items() if k not in ("role", "evidence", "rule_hints")}
            for c in all_report["cookies"]]
        current_records.sort(key=lambda c: c["name"])
        old_records.sort(key=lambda c: c["name"])
        assert current_records == old_records, "Cookie parity fields differ: " + ",".join(sorted({
            key for a, b in zip(current_records, old_records)
            for key in a.keys() | b.keys() if a.get(key) != b.get(key)}))
        legacy_session = run(*flags, "--tab", selected, "-sf")
        modern_session = run("session", "--instance", instance, "--tab", selected)
        def unordered(value):
            # Protocol Cookie iteration order is not a stable browser contract.
            # Compare complete records/scopes without weakening field equality.
            if isinstance(value, dict):
                return {key: unordered(item) for key, item in value.items()}
            if isinstance(value, list):
                return sorted((unordered(item) for item in value),
                              key=lambda item: json.dumps(item, sort_keys=True))
            return value
        for key in ("url", "context", "sessions", "count", "validation", "browser", "backend"):
            assert unordered(modern_session[key]) == unordered(legacy_session[key]), key
        for key in ("backend", "source", "stale", "persisted_only"):
            assert modern_cookies["source"].get(key) == all_report["source"].get(key), key
            assert modern_session["source"].get(key) == legacy_session["source"].get(key), key
        assert url in run("urls", "--instance", instance)
        assert len(run("cookies", "--instance", instance, url, "--name", "sessionid")["cookies"]) == 1
        redacted = run(*flags, "--tab", selected, "-acs", "--redact")
        assert "TEST-LIVE-" not in json.dumps(redacted)
        doctor = run("doctor", *flags)
        offline_source = None
        if args.browser == "firefox":
            runtime = (Path(os.environ["XDG_RUNTIME_DIR"]) / "bsess" if os.environ.get("XDG_RUNTIME_DIR")
                       else Path(tempfile.gettempdir()) / f"bsess-{os.geteuid()}")
            profile = runtime / instance / "profile"
            deadline = time.monotonic()+20
            while True:
                probe = subprocess.run(
                    [binary, "-b", "firefox", "--profile", str(profile), "--url", url,
                     "-ac", "--format", "json"], capture_output=True, text=True, timeout=10)
                if probe.returncode == 0:
                    persisted = json.loads(probe.stdout)
                    found = [c for c in persisted["cookies"] if c["name"] == "auth_token"]
                    if found:
                        assert found[0]["value"] == "TEST-LIVE-PERSISTENT"
                        modern_offline = run("cookies", "--profile", str(profile), url)
                        assert modern_offline["cookies"] == persisted["cookies"]
                        assert modern_offline["source"]["source"] == persisted["source"]["source"]
                        offline_source = persisted["source"]
                        break
                if time.monotonic() >= deadline:
                    raise RuntimeError("Synthetic persistent cookie did not become visible to Firefox offline backend")
                time.sleep(0.1)
        print(json.dumps({
            "browser": args.browser,
            "status": "PASS",
            "checks": ["managed launch", "live tab", "session-only cookies", "HttpOnly",
                       "persistent cookies", "fetch/all distinction", "redaction", "doctor",
                       "P1/legacy scope-values-source equality", "manifest browser inference", "urls", "exact name"],
            "source": all_report.get("source"),
            "firefox_offline_source": offline_source,
            "timings_ms": all_report.get("timings_ms"),
        }, indent=2))
    finally:
        if instance:
            stopped = run("browser", "stop", "--instance", instance, "-b", args.browser,
                          "--timeout-ms", "30000")
            print(json.dumps({"browser": args.browser, "stop": "PASS"}))
        server.shutdown()
        server.server_close()
        worker.join(timeout=2)


if __name__ == "__main__":
    if os.environ.get("BSESS_LIVE_SMOKE_ISOLATED") == "1":
        main()
    else:
        with tempfile.TemporaryDirectory(prefix="bsess-live-smoke-") as tmp:
            root = Path(tmp)
            for name in ("home", "runtime", "config", "data", "cache"):
                (root / name).mkdir(mode=0o700)
            env = dict(os.environ, HOME=str(root / "home"),
                       XDG_RUNTIME_DIR=str(root / "runtime"), XDG_CONFIG_HOME=str(root / "config"),
                       XDG_DATA_HOME=str(root / "data"), XDG_CACHE_HOME=str(root / "cache"),
                       TMPDIR=str(root / "runtime"), BSESS_LIVE_SMOKE_ISOLATED="1",
                       DBUS_SESSION_BUS_ADDRESS="unix:path=" + str(root / "no-session-bus"),
                       DBUS_SYSTEM_BUS_ADDRESS="unix:path=" + str(root / "no-system-bus"))
            for name in ("DBUS_STARTER_ADDRESS", "DBUS_STARTER_BUS_TYPE", "GNOME_KEYRING_CONTROL",
                         "KDE_SESSION_VERSION", "KDE_FULL_SESSION"):
                env.pop(name, None)
            raise SystemExit(subprocess.run(
                [sys.executable, str(Path(__file__).resolve()), *sys.argv[1:]], env=env).returncode)
