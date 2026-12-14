#!/usr/bin/env python3
"""Read-only process snapshot for intermittent FelisTTRSS launcher failures."""
import argparse
import datetime
import os
from pathlib import Path
import time

APP = "harbour-felisttrss"
PROC = Path("/proc")


def read(path):
    try:
        return path.read_text(errors="replace").strip()
    except OSError:
        return ""


def proc_info(path):
    fields = {}
    for line in read(path / "status").splitlines():
        key, sep, value = line.partition(":")
        if sep:
            fields[key] = value.strip()
    if not fields:
        return None
    try:
        args = (path / "cmdline").read_bytes().split(b"\0")
    except OSError:
        args = []
    try:
        exe = os.readlink(str(path / "exe"))
    except OSError:
        exe = ""
    is_app = os.path.basename(exe.removesuffix(" (deleted)")) == APP if hasattr(str, "removesuffix") else os.path.basename(exe.replace(" (deleted)", "")) == APP
    # Match the app or its launcher wrappers; never print raw arguments.
    target = is_app or any(arg in (APP.encode(), b"/usr/bin/" + APP.encode(), b"--id=" + APP.encode(), b"--private-bin=" + APP.encode()) for arg in args)
    name = fields.get("Name", "?")
    if target or name in ("lipstick", "booster-generic", "mapplauncherd", "sailjail"):
        return {
            "pid": int(path.name), "name": name, "app": is_app,
            "ppid": fields.get("PPid", "?"), "state": fields.get("State", "?").split()[0],
            "threads": fields.get("Threads", "?"),
            "wchan": read(path / "wchan") or "?",
            "deleted": exe.endswith(" (deleted)"),
        }
    return None


def snapshot():
    rows = []
    for path in PROC.iterdir():
        if path.name.isdigit():
            row = proc_info(path)
            if row:
                rows.append(row)
    lock = Path.home() / ".local/share/cz.feliscatus/felisttrss/felisttrss-profile.lock"
    guard = lock.with_name("__FELISTTRSS_STARTUP_GUARD__")
    count = lock.with_name("__FELISTTRSS_STARTUP_FAILURES__")
    marker = lock.with_name("__PREFS_WRITTEN__")
    first = read(lock).splitlines()
    owner = first[0] if first and first[0].isdigit() else "unknown" if lock.exists() else "none"
    return sorted(rows, key=lambda x: x["pid"]), owner, tuple(p.exists() for p in (guard, count, marker))


def show(data):
    rows, lock, flags = data
    print(datetime.datetime.now().astimezone().isoformat(timespec="seconds"), flush=True)
    for r in rows:
        print("pid={pid} ppid={ppid} name={name} state={state} threads={threads} wchan={wchan} app={app} deleted_exe={deleted}".format(**r))
    print("profile_lock_pid={} startup_guard={} failure_counter={} prefs_marker={}".format(lock, *flags), flush=True)


def signature(data):
    rows, lock, flags = data
    # Only emit on lifecycle changes, not routine sleep/wakeup transitions.
    return tuple((r["pid"], r["ppid"], r["name"], r["deleted"]) for r in rows), lock, flags


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--watch", type=int, default=0, metavar="SECONDS",
                        help="watch lifecycle changes for at most 900 seconds")
    args = parser.parse_args()
    if not 0 <= args.watch <= 900:
        parser.error("--watch must be 0..900")
    start = time.monotonic()
    previous = None
    try:
        while True:
            data = snapshot()
            sig = signature(data)
            if sig != previous:
                show(data)
                previous = sig
            if time.monotonic() - start >= args.watch:
                break
            time.sleep(2)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
