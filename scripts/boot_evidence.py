#!/usr/bin/env python3
"""Classify already-captured boot observations; never launch a hypervisor."""

import argparse
from pathlib import Path
import re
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
    grub = menu = kernel = False
    for line in text.splitlines():
        line = TIMESTAMP.sub("", CSI.sub("", line)).strip()
        kernel = kernel or line == KERNEL
        grub = grub or GRUB.match(line) is not None
        menu = menu or MENU.search(line) is not None
    if kernel:
        return "kernel-banner-observed"
    if grub and menu:
        return "grub-menu-observed"
    return "no-complete-marker"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="existing UTF-8 console or job log")
    args = parser.parse_args()
    try:
        log = args.log.read_text(encoding="utf-8")
    except (OSError, UnicodeError) as exc:
        print(f"cannot read evidence: {exc}", file=sys.stderr)
        return 2
    print(classify(log))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
