#!/usr/bin/env python3
"""Synthetic, fresh-process benchmark. No installed browser profile is accessed."""
import argparse
import json
import os
from pathlib import Path
import resource
import sqlite3
import statistics
import subprocess
import tempfile
import time


def percentile(values, percent):
    ordered = sorted(values)
    return ordered[min(len(ordered)-1, int((len(ordered)-1)*percent))]


def measure(command, rounds, evict=()):
    elapsed, stages, cpu, rss, blocks = [], {}, [], [], []
    # First execution is recorded separately, never called an OS cold-cache run.
    first = None
    for i in range(rounds+1):
        for path in evict:
            fd = os.open(path, os.O_RDONLY)
            try:
                os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED)
            finally:
                os.close(fd)
        start = time.perf_counter()
        with tempfile.TemporaryFile() as output, tempfile.TemporaryFile() as errors:
            process = subprocess.Popen(command, stdout=output, stderr=errors)
            _, status, usage = os.wait4(process.pid, 0)
            process.returncode = os.waitstatus_to_exitcode(status)
            output.seek(0)
            payload = json.load(output) if process.returncode == 0 else None
            if process.returncode:
                errors.seek(0)
                raise RuntimeError(errors.read().decode())
        wall = (time.perf_counter()-start)*1000
        if i == 0:
            first = wall
            continue
        elapsed.append(wall)
        cpu.append((usage.ru_utime+usage.ru_stime)*1000)
        rss.append(usage.ru_maxrss)
        blocks.append({"input": usage.ru_inblock, "output": usage.ru_oublock})
        if isinstance(payload, dict):
            for key, value in payload.get("timings_ms", {}).items():
                stages.setdefault(key, []).append(value)
    return {"first_process_ms": first, "median_ms": statistics.median(elapsed),
            "p95_ms": percentile(elapsed, 0.95), "rounds": rounds,
            "cpu_median_ms": statistics.median(cpu),
            "peak_rss_max_kib": max(rss),
            "io_blocks_median": {
                "input": statistics.median(x["input"] for x in blocks),
                "output": statistics.median(x["output"] for x in blocks)},
            "stages_median_ms": {key: statistics.median(value) for key, value in stages.items()}}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--rounds", type=int, default=20)
    parser.add_argument("--rows", type=int, default=10000)
    parser.add_argument("--python-reference", type=Path)
    args = parser.parse_args()
    if not 2 <= args.rounds <= 1000 or not 1 <= args.rows <= 1000000:
        parser.error("rounds must be 2..1000 and rows 1..1000000")
    with tempfile.TemporaryDirectory(prefix="bsess-benchmark-") as directory:
        profile = Path(directory)
        db = sqlite3.connect(profile/"cookies.sqlite")
        db.execute("CREATE TABLE moz_cookies(host,path,name,value,expiry,isSecure,isHttpOnly,originAttributes)")
        rows = [("example.test" if i % 10 == 0 else "other.test", "/",
                 f"test_{i}", "SYNTHETIC"*8, int(time.time())+3600, 0, 0, "")
                for i in range(args.rows)]
        db.executemany("INSERT INTO moz_cookies VALUES (?,?,?,?,?,?,?,?)", rows)
        db.execute("CREATE INDEX host_index ON moz_cookies(host)")
        db.commit()
        db.close()
        fd = os.open(profile/"cookies.sqlite", os.O_RDONLY)
        os.fsync(fd)
        os.close(fd)
        native_command = [str(args.binary.resolve()), "-b", "firefox", "--profile", directory,
                          "--url", "https://example.test/", "-ac", "--format", "json"]
        report = {
            "fixture_rows": args.rows,
            "matching_records": (args.rows+9)//10,
            "cache_policy": "Warm fresh processes plus separate POSIX_FADV_DONTNEED data-cache eviction requests. Kernel eviction is advisory; this is not a machine cold boot or library-cache flush.",
            "native": measure(native_command, args.rounds),
            "native_cold_data_advised": measure(native_command, args.rounds, [profile/"cookies.sqlite"])
        }
        if args.python_reference:
            reference_command = [str(args.python_reference.resolve()), "--profile", directory, "cookies",
                                 "--url", "https://example.test/", "--json"]
            report["reference"] = measure(reference_command, args.rounds)
            report["reference_cold_data_advised"] = measure(reference_command, args.rounds, [profile/"cookies.sqlite"])
            report["median_ratio_reference_over_native"] = report["reference"]["median_ms"]/report["native"]["median_ms"]
            report["comparison_note"] = ("Same synthetic source and matching records; output envelopes differ. "
                "Reference always copies DB, native can read directly; ratio is not attributable to C alone.")
        print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
