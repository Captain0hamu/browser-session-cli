#!/usr/bin/env python3
"""Explicit opt-in real-browser smoke using only a synthetic loopback site."""
import argparse
import http.server
import json
import os
from pathlib import Path
import subprocess
import threading
import time


class Fixture(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = b"<!doctype html><title>bsess synthetic fixture</title>Local fixture only."
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Set-Cookie", "sessionid=TEST-LIVE-SESSION; HttpOnly; SameSite=Lax; Path=/")
        self.send_header("Set-Cookie", "csrftoken=TEST-LIVE-CSRF; SameSite=Lax; Path=/")
        self.send_header("Set-Cookie", "theme=TEST-LIVE-PREFERENCE; SameSite=Lax; Path=/")
        self.send_header("Set-Cookie", "auth_token=TEST-LIVE-PERSISTENT; Max-Age=3600; HttpOnly; SameSite=Lax; Path=/")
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
        all_report = run(*flags, "--tab", selected, "-acs")
        records = all_report["cookies"]
        by_name = {c["name"]: c for c in records}
        assert by_name["sessionid"]["value"] == "TEST-LIVE-SESSION"
        assert by_name["csrftoken"]["value"] == "TEST-LIVE-CSRF"
        assert by_name["theme"]["value"] == "TEST-LIVE-PREFERENCE"
        assert by_name["auth_token"]["value"] == "TEST-LIVE-PERSISTENT"
        assert by_name["auth_token"]["session_only"] is False
        assert by_name["sessionid"]["http_only"] is True
        fetch = run(*flags, "--tab", selected, "-cf")
        assert {c["name"] for c in fetch["cookies"]} == {"sessionid", "csrftoken", "auth_token"}
        redacted = run(*flags, "--tab", selected, "-acs", "--redact")
        assert "TEST-LIVE-" not in json.dumps(redacted)
        doctor = run("doctor", *flags)
        offline_source = None
        if args.browser == "firefox":
            runtime = (Path(os.environ["XDG_RUNTIME_DIR"]) / "bsess" if os.environ.get("XDG_RUNTIME_DIR")
                       else Path("/tmp/opencode") / f"bsess-{os.geteuid()}")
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
                        offline_source = persisted["source"]
                        break
                if time.monotonic() >= deadline:
                    raise RuntimeError("Synthetic persistent cookie did not become visible to Firefox offline backend")
                time.sleep(0.1)
        print(json.dumps({
            "browser": args.browser,
            "status": "PASS",
            "checks": ["managed launch", "live tab", "session-only cookies", "HttpOnly",
                       "persistent cookies", "fetch/all distinction", "redaction", "doctor"],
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
    main()
