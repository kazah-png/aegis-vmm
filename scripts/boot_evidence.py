#!/usr/bin/env python3
"""Classify already-captured boot observations; never launch a hypervisor."""

import argparse
from collections.abc import Iterable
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
    grub = menu = kernel = False
    for chunk in lines:
        # Keep splitlines semantics for Unicode separators as well as
        # universal newlines supplied by an open text file.
        for line in chunk.splitlines():
            line = TIMESTAMP.sub("", CSI.sub("", line)).strip()
            kernel = kernel or line == KERNEL
            grub = grub or GRUB.match(line) is not None
            menu = menu or MENU.search(line) is not None
    if kernel:
        return "kernel-banner-observed"
    if grub and menu:
        return "grub-menu-observed"
    return "no-complete-marker"


def _signature(info: os.stat_result) -> tuple:
    # Reading may change access time, so it is intentionally excluded.
    return (info.st_dev, info.st_ino, info.st_mode, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


def _regular_entry(path: Path) -> os.stat_result:
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode):
        raise OSError("expected a regular saved log (not a link or device)")
    return info


def classify_log(path: Path) -> str:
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
            result = classify_lines(log)
        if (_signature(os.fstat(fd)) != before
                or _signature(_regular_entry(path)) != before):
            raise OSError("saved log changed during reading")
    finally:
        os.close(fd)
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="existing UTF-8 console or job log")
    args = parser.parse_args()
    try:
        result = classify_log(args.log)
    except (OSError, UnicodeError) as exc:
        print(f"cannot read evidence: {exc}", file=sys.stderr)
        return 2
    print(result)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
