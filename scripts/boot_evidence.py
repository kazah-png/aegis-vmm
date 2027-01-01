#!/usr/bin/env python3
"""Classify already-captured boot observations; never launch a hypervisor."""

import argparse
from collections.abc import Iterable
import json
import os
from pathlib import Path
import re
import stat
import sys


CSI = re.compile(r"\x1b\[[0-?]*[ -/]*[@-~]")
TIMESTAMP = re.compile(r"^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?Z ")
GRUB = re.compile(r"^GNU GRUB\s+version\s+\d")
MENU = re.compile(r"(?<!\S)\*AEGIS-VMM micro-hypervisor(?=\s|$)")
KERNEL = "=== AEGIS-VMM micro-hypervisor ==="


def classify(text: str) -> str:
    """Distinguish a menu label from the full, standalone kernel banner.

    Recognizes plain console lines and ANSI-decorated GitHub job logs.
    A success echo, shell command, or bare menu title is not a kernel
    observation. A missing marker means insufficient evidence, not proof
    that a boot did not occur. This does not classify virtualization or
    isolation behavior.
    """
    return classify_lines((text,))


def classify_lines(lines: Iterable[str]) -> str:
    """Consume complete text lines (or chunks ending at line boundaries).

    Continue through EOF even after a marker so an unreadable or malformed
    suffix cannot turn into a successful classification.
    """
    return summarize_lines(lines)["classification"]


def summarize_lines(lines: Iterable[str]) -> dict:
    """Count normalized marker-bearing logical lines, without retaining log text."""
    names = ("grub", "menu", "kernel")
    markers = {name: {"count": 0, "first_line": None} for name in names}
    line_count = 0
    for chunk in lines:
        # Keep splitlines semantics for Unicode separators as well as
        # universal newlines supplied by an open text file.
        for line in chunk.splitlines():
            line_count += 1
            line = TIMESTAMP.sub("", CSI.sub("", line)).strip()
            matches = (GRUB.match(line) is not None, MENU.search(line) is not None,
                       line == KERNEL)
            for name, matched in zip(names, matches):
                if matched:
                    marker = markers[name]
                    marker["count"] += 1
                    if marker["first_line"] is None:
                        marker["first_line"] = line_count
    if markers["kernel"]["count"]:
        classification = "kernel-banner-observed"
    elif markers["grub"]["count"] and markers["menu"]["count"]:
        classification = "grub-menu-observed"
    else:
        classification = "no-complete-marker"
    return {"schema_version": 1, "classification": classification,
            "line_count": line_count, "markers": markers}


def _signature(info: os.stat_result) -> tuple:
    # Reading may change access time, so it is intentionally excluded.
    return (info.st_dev, info.st_ino, info.st_mode, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


def _regular_entry(path: Path) -> os.stat_result:
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode):
        raise OSError("expected a regular saved log (not a link or device)")
    return info


def _read_log(path: Path, reader):
    """Read an ordinary saved file and reject observed changes to it.

    This compares metadata, not content authenticity or an atomic snapshot.
    The caller must provide a stable log, not a live stream.
    """
    before = _signature(_regular_entry(path))
    flags = os.O_RDONLY
    for name in ("O_NONBLOCK", "O_NOFOLLOW", "O_CLOEXEC", "O_BINARY"):
        flags |= getattr(os, name, 0)
    fd = os.open(path, flags)
    try:
        if _signature(os.fstat(fd)) != before:
            raise OSError("saved log changed before reading")
        with os.fdopen(fd, "r", encoding="utf-8", closefd=False) as log:
            result = reader(log)
        if (_signature(os.fstat(fd)) != before
                or _signature(_regular_entry(path)) != before):
            raise OSError("saved log changed during reading")
    finally:
        os.close(fd)
    return result


def classify_log(path: Path) -> str:
    return _read_log(path, classify_lines)


def summarize_log(path: Path) -> dict:
    return _read_log(path, summarize_lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="existing UTF-8 console or job log")
    parser.add_argument("--json", action="store_true",
                        help="include marker counts and first logical line numbers")
    args = parser.parse_args()
    try:
        result = summarize_log(args.log) if args.json else classify_log(args.log)
    except (OSError, UnicodeError) as exc:
        print(f"cannot read evidence: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(result, sort_keys=True) if args.json else result)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
