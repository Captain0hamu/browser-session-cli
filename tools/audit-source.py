#!/usr/bin/env python3
"""Heuristic, offline audit of Git-visible source and all reachable history.

No browser, profile discovery, network, or ignored-file content access is used.
Passing cannot prove absence of secrets: custom encodings, unknown token formats,
unreachable Git objects, ignored files, and external release materials are outside
this audit. Synthetic fixtures should encode magic/token bytes in source rather
than commit real database/capture files. Findings never print matched contents.
"""
import argparse
from contextlib import ExitStack
import errno
import json
import os
from pathlib import Path
import re
import stat
import subprocess


CONTENT_RULES = (
    ("sqlite-magic", re.compile(b"SQLite format 3\x00")),
    ("firefox-lz4-profile-magic", re.compile(b"mozLz40\x00")),
    ("github-token", re.compile(rb"\b(?:gh[pousr]_[A-Za-z0-9]{36}|github_pat_[A-Za-z0-9_]{82})\b")),
    ("aws-access-key", re.compile(rb"\b(?:AKIA|ASIA)[A-Z0-9]{16}\b")),
    ("private-key-pem", re.compile(rb"-----BEGIN (?:RSA |EC |DSA |OPENSSH |ENCRYPTED )?PRIVATE KEY-----")),
)


def filename_rules(name):
    leaf = name.rsplit("/", 1)[-1].lower()
    if re.search(r"\.(?:har|sqlite(?:3)?)(?:-(?:wal|shm|journal))?$", leaf):
        yield "capture-or-database-filename"
    if (leaf in {"cookies", "cookies.txt", "cookies.json", "login data", "key4.db",
                 "cookies.sqlite", "sessionstore.jsonlz4", "recovery.jsonlz4",
                 "recovery.baklz4", "logins.json"}
            or re.fullmatch(r"cookies?[-_.]?(?:export|backup).*", leaf)
            or re.fullmatch(r"cookies?(?:[-_.].*)?\.(?:json|txt|csv)", leaf)):
        yield "browser-state-or-cookie-export-filename"


def git(root, *args):
    result = subprocess.run(["git", "-C", str(root), *args], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE)
    if result.returncode:
        raise RuntimeError("Git audit input could not be read")
    return result.stdout


def current_file(root, name):
    """Open only regular Git-visible files, never symlink ancestors or leaves."""
    parts = Path(name).parts
    if not parts or Path(name).is_absolute() or any(p in {"..", ".git"} for p in parts):
        raise RuntimeError("Unsafe Git-visible path")
    with ExitStack() as stack:
        directory = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
        stack.callback(os.close, directory)
        try:
            for part in parts[:-1]:
                directory = os.open(part, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW,
                                    dir_fd=directory)
                stack.callback(os.close, directory)
            mode = os.stat(parts[-1], dir_fd=directory, follow_symlinks=False).st_mode
            if stat.S_ISLNK(mode):
                return "symlink", b""
            if not stat.S_ISREG(mode):
                return "other", b""
            fd = os.open(parts[-1], os.O_RDONLY | os.O_NOFOLLOW, dir_fd=directory)
            with os.fdopen(fd, "rb") as stream:
                return "file", stream.read()
        except FileNotFoundError:
            return "deleted", b""
        except OSError as error:
            if error.errno in {errno.ELOOP, errno.ENOTDIR}:
                return "symlink", b""
            raise


def audit(root):
    root = Path(os.fsdecode(git(root, "rev-parse", "--show-toplevel").strip()))
    findings = set()
    skipped = {"ignored_paths_not_opened": 0, "symlinks_not_followed": 0}

    def inspect(scope, name, data):
        for rule in filename_rules(name):
            findings.add((scope, name, rule))
        for rule, pattern in CONTENT_RULES:
            if pattern.search(data):
                findings.add((scope, name, rule))

    ignored = git(root, "ls-files", "--others", "--ignored", "--exclude-standard", "--directory", "-z")
    skipped["ignored_paths_not_opened"] = len([x for x in ignored.split(b"\x00") if x])
    names = git(root, "ls-files", "--cached", "--others", "--exclude-standard", "-z")
    for raw in sorted(set(names.split(b"\x00")) - {b""}):
        name = os.fsdecode(raw)
        kind, data = current_file(root, name)
        if kind == "symlink":
            skipped["symlinks_not_followed"] += 1
            inspect("current", name, b"")
        elif kind == "file":
            inspect("current", name, data)

    seen = set()
    blobs = {}
    commits = git(root, "rev-list", "--all").splitlines()
    for commit in commits:
        tree = git(root, "ls-tree", "-r", "-z", commit.decode("ascii"))
        for entry in tree.split(b"\x00"):
            if not entry:
                continue
            metadata, raw = entry.split(b"\t", 1)
            mode, kind, oid = metadata.split()
            if kind != b"blob":
                continue
            name = os.fsdecode(raw)
            identity = (mode, oid, raw)
            if identity in seen:
                continue
            seen.add(identity)
            if mode == b"120000":
                inspect("history", name, b"")
                continue
            if oid not in blobs:
                blobs[oid] = git(root, "cat-file", "blob", oid.decode("ascii"))
            inspect("history", name, blobs[oid])
    return {"findings": [{"scope": scope, "path": name, "rule": rule}
                         for scope, name, rule in sorted(findings)],
            "skipped": skipped, "reachable_commits": len(commits),
            "limits": "Heuristic only; not proof of absence of secrets or authenticity. "
                      "Ignored contents, unreachable objects, unknown formats, and external materials are not scanned."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    args = parser.parse_args()
    try:
        report = audit(args.repo)
    except (OSError, RuntimeError, ValueError):
        print(json.dumps({"error": "Source audit could not complete; no content disclosed"}))
        return 2
    print(json.dumps(report, indent=2, ensure_ascii=True))
    return 1 if report["findings"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
