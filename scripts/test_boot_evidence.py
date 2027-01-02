"""Offline reporting regression tests; no VM or hardware access."""
from pathlib import Path
import hashlib
import json
import random
import os
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import boot_evidence

from boot_evidence import classify, classify_lines, classify_log, summarize_lines, summarize_log


SCRIPT = Path(__file__).with_name("boot_evidence.py")
BANNER = "=== AEGIS-VMM micro-hypervisor ==="
GRUB = "GNU GRUB  version 2.14"
MENU = "*AEGIS-VMM micro-hypervisor       "
STAMP = "2026-12-14T04:49:54.1501293Z "


class EvidenceTests(unittest.TestCase):
    def test_exact_banner_only(self):
        for text in (BANNER, BANNER+"\r\n", STAMP+BANNER,
                     STAMP+"\x1b[32m"+BANNER+"\x1b[0m\r\n"):
            self.assertEqual(classify(text), "kernel-banner-observed")

    def test_menu_is_not_kernel(self):
        for text in (GRUB+"\n"+MENU,
                     STAMP+"\x1b[02;30H"+GRUB+"\n"+STAMP+"\x1b[05;03H"+MENU,
                     GRUB+"\n before booting or selecting:    "+MENU):
            self.assertEqual(classify(text), "grub-menu-observed")

    def test_marker_precedence(self):
        self.assertEqual(classify(GRUB+"\n"+MENU+"\n"+BANNER), "kernel-banner-observed")

    def test_partial_and_shell_echoes_are_not_evidence(self):
        for text in ("", "noise", MENU, GRUB, "AEGIS-VMM micro-hypervisor",
                     "[OK] kernel booted: banner present", f'echo "{BANNER}"',
                     f"grep -q '{BANNER}' console.txt", BANNER+" truncated",
                     "other prefix "+BANNER, STAMP+'echo "'+BANNER+'"'):
            self.assertEqual(classify(text), "no-complete-marker", repr(text))

    def test_summary_exact_logical_lines_and_marker_precedence(self):
        chunks = [GRUB + "\r\n", "\n", STAMP + MENU + "\u2028",
                  "echo " + BANNER + "\n", STAMP + BANNER + "\n",
                  "\x1b[32m" + BANNER + "\x1b[0m", MENU]
        expected = {"schema_version": 1, "classification": "kernel-banner-observed",
                    "line_count": 7, "markers": {
                        "grub": {"count": 1, "first_line": 1},
                        "menu": {"count": 2, "first_line": 3},
                        "kernel": {"count": 2, "first_line": 5}}}
        self.assertEqual(summarize_lines(chunks), expected)
        self.assertEqual(classify_lines(chunks), expected["classification"])
        self.assertEqual(summarize_lines([]), {
            "schema_version": 1, "classification": "no-complete-marker",
            "line_count": 0, "markers": {name: {"count": 0, "first_line": None}
                                        for name in ("grub", "menu", "kernel")}})

    def test_seeded_marker_count_and_first_line_ledger(self):
        rng = random.Random(67114)
        samples = [(GRUB, "grub"), (MENU, "menu"), (BANNER, "kernel"),
                   ("echo " + BANNER, None), ("noise", None), ("", None)]
        for size in (1, 10, 1024, 16384):
            lines = []
            positions = {name: [] for name in ("grub", "menu", "kernel")}
            for n in range(1, size + 1):
                line, name = rng.choice(samples)
                if name:
                    positions[name].append(n)
                decoration = rng.choice(("", STAMP, "\x1b[32m", STAMP+"\x1b[32m"))
                lines.append(decoration+line+rng.choice(("\n", "\r\n", "\u2028")))
            result = summarize_lines(iter(lines))
            want = ("kernel-banner-observed" if positions["kernel"]
                    else "grub-menu-observed" if positions["grub"] and positions["menu"]
                    else "no-complete-marker")
            self.assertEqual(result["line_count"], size)
            self.assertEqual(result["classification"], want)
            self.assertEqual(result["markers"], {
                name: {"count": len(found), "first_line": found[0] if found else None}
                for name, found in positions.items()})
            self.assertEqual(classify_lines(lines), want)

    def test_json_cli_stable_schema_and_no_raw_log_text(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"ordinary.log"
            for payload in (b"", (GRUB+"\r\n"+MENU).encode(),
                            (BANNER+"\nnot-a-marker confidential-example").encode()):
                log.write_bytes(payload)
                result = subprocess.run([sys.executable, str(SCRIPT), "--json", str(log)],
                                        check=True, capture_output=True, text=True)
                self.assertEqual(json.loads(result.stdout), summarize_log(log))
                self.assertEqual(json.loads(result.stdout)["classification"], classify_log(log))
                self.assertEqual(result.stderr, "")
                self.assertNotIn("confidential-example", result.stdout)
                self.assertNotIn(str(log), result.stdout)

    def test_fingerprint_exact_bytes_and_unchanged_legacy_schema(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"ordinary.log"
            reports = []
            for payload in (b"", (BANNER+"\nnoise\n").encode(),
                            (BANNER+"\r\nnoise\r\n").encode(),
                            (STAMP+BANNER+"\u2028noise\r").encode(),
                            ("ñ\r\n"*10000+BANNER).encode()):
                log.write_bytes(payload)
                result = subprocess.run([sys.executable, str(SCRIPT), "--json", "--fingerprint", str(log)],
                                        check=True, capture_output=True, text=True)
                report = json.loads(result.stdout)
                self.assertEqual(report, summarize_log(log, fingerprint=True))
                self.assertEqual(report.pop("source_bytes"), len(payload))
                self.assertEqual(report.pop("source_sha256"), hashlib.sha256(payload).hexdigest())
                self.assertEqual(report, summarize_log(log))
                self.assertEqual(result.stderr, "")
                self.assertNotIn(str(log), result.stdout)
                reports.append(report)
            self.assertEqual(reports[1], reports[2])
            invalid = subprocess.run([sys.executable, str(SCRIPT), "--fingerprint", str(log)],
                                     capture_output=True, text=True)
            self.assertEqual((invalid.returncode, invalid.stdout), (2, ""))
            self.assertIn("requires --json", invalid.stderr)

    def test_fingerprint_short_reads_and_complete_utf8(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"ordinary.log"
            raw = ("ñ\r\n"*15000+BANNER+"\u2028").encode()
            log.write_bytes(raw)
            real_read=os.read
            descriptors=[]
            def small_read(fd, count):
                descriptors.append(fd)
                return real_read(fd, min(count, 7))
            with patch.object(boot_evidence.os,"read",side_effect=small_read):
                report=summarize_log(log,fingerprint=True)
            self.assertEqual(report["source_sha256"],hashlib.sha256(raw).hexdigest())
            self.assertEqual(report["source_bytes"],len(raw))
            self.assertEqual(report["line_count"],15001)
            self.assertTrue(descriptors)
            with self.assertRaises(OSError):
                os.fstat(descriptors[0])

    def test_fingerprint_invalid_suffix_or_changed_extent_has_no_report(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"ordinary.log"
            raw = (BANNER+"\n").encode()+b"noise\n"*5000
            log.write_bytes(raw+b"\xff")
            result = subprocess.run([sys.executable, str(SCRIPT), "--json", "--fingerprint", str(log)],
                                    capture_output=True, text=True)
            self.assertEqual((result.returncode,result.stdout),(2,""))
            self.assertIn("cannot read evidence",result.stderr)
            for grow in (False,True):
                log.write_bytes(raw)
                real_read=os.read
                changed=[]
                def mutate(fd,count):
                    actual=real_read(fd,min(count,8))
                    if not changed:
                        changed.append(fd)
                        if grow:
                            with log.open("ab") as out:out.write(b"!")
                        else:
                            with log.open("r+b") as out:out.truncate(8)
                    return actual
                with patch.object(boot_evidence.os,"read",side_effect=mutate):
                    with self.assertRaisesRegex(OSError,"changed during"):
                        summarize_log(log,fingerprint=True)
                with self.assertRaises(OSError):
                    os.fstat(changed[0])

    def test_json_never_publishes_invalid_suffix_or_changed_log(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"ordinary.log"
            log.write_bytes((BANNER+"\n").encode()+b"noise\n"*5000+b"\xff")
            result = subprocess.run([sys.executable, str(SCRIPT), "--json", str(log)],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertFalse(result.stdout)
            self.assertIn("cannot read evidence", result.stderr)
            log.write_text(BANNER, encoding="utf-8")
            def changed(lines):
                result = summarize_lines(lines)
                with log.open("a", encoding="utf-8") as out:
                    out.write("\nextra")
                return result
            with patch.object(boot_evidence, "summarize_lines", side_effect=changed):
                with self.assertRaisesRegex(OSError, "changed during"):
                    summarize_log(log)

    def test_cli_returns_classification_not_hardware_status(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"console.log"
            for data, want in ((GRUB+"\n"+MENU, "grub-menu-observed"),
                               (BANNER, "kernel-banner-observed"),
                               ("no output", "no-complete-marker")):
                log.write_text(data, encoding="utf-8")
                result = subprocess.run([sys.executable, str(SCRIPT), str(log)],
                                        check=True, capture_output=True, text=True)
                self.assertEqual(result.stdout.strip(), want)
                self.assertEqual(result.stderr, "")

    def test_cli_bad_input(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"console.log"
            for create in (False, True):
                if create:
                    log.write_bytes(b"\xff")
                result = subprocess.run([sys.executable, str(SCRIPT), str(log)],
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode, 2)
                self.assertFalse(result.stdout)
                self.assertIn("cannot read evidence", result.stderr)


    def test_line_iterable_matches_text_and_consumes_suffix(self):
        for text in (GRUB+"\r\n"+MENU, STAMP+BANNER+"\u2028noise",
                     GRUB+"\r"+MENU+"\r"+BANNER, "noise\n"+MENU):
            chunks = text.splitlines(keepends=True)
            observed = []
            def records():
                for chunk in chunks:
                    observed.append(chunk)
                    yield chunk
            self.assertEqual(classify_lines(records()), classify(text))
            self.assertEqual(observed, chunks)

        def incomplete_record():
            yield BANNER+"\n"
            raise UnicodeError("late decoding failure")
        with self.assertRaises(UnicodeError):
            classify_lines(incomplete_record())

    def test_cli_streams_large_log_with_mixed_line_endings(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"captured console.log"
            with log.open("wb") as stream:
                stream.write((GRUB+"\r\n").encode())
                for _ in range(100_000):
                    stream.write(b"unrelated output\n")
                stream.write((STAMP+MENU+"\r"+BANNER).encode())
            result = subprocess.run([sys.executable, str(SCRIPT.resolve()), str(log)],
                                    cwd=root, check=True, capture_output=True, text=True)
            self.assertEqual(result.stdout.strip(), "kernel-banner-observed")
            self.assertEqual(result.stderr, "")

    def test_cli_invalid_utf8_suffix_never_publishes_marker(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"console.log"
            log.write_bytes((BANNER+"\n").encode()+b"noise\n"*5000+b"\xff")
            result = subprocess.run([sys.executable, str(SCRIPT), str(log)],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertEqual(result.stdout, "")
            self.assertIn("cannot read evidence", result.stderr)

    def test_cli_directory_is_not_a_log(self):
        with tempfile.TemporaryDirectory() as root:
            result = subprocess.run([sys.executable, str(SCRIPT), root],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertEqual(result.stdout, "")
            self.assertIn("cannot read evidence", result.stderr)


    @unittest.skipUnless(hasattr(os, "mkfifo"), "POSIX special files unavailable")
    def test_cli_rejects_nonregular_saved_logs_without_waiting(self):
        with tempfile.TemporaryDirectory() as root:
            directory = Path(root)
            ordinary = directory/"ordinary.log"
            ordinary.write_text(BANNER, encoding="utf-8")
            link = directory/"linked.log"
            link.symlink_to(ordinary)
            dangling = directory/"dangling.log"
            dangling.symlink_to(directory/"absent")
            fifo = directory/"pipe"
            os.mkfifo(fifo)
            for path in (link, dangling, fifo, directory, Path(os.devnull)):
                result = subprocess.run([sys.executable, str(SCRIPT), str(path)],
                                        capture_output=True, text=True, timeout=3)
                self.assertEqual(result.returncode, 2, path)
                self.assertEqual(result.stdout, "", path)
                self.assertIn("cannot read evidence", result.stderr)

    def test_detects_replacement_between_metadata_and_open(self):
        with tempfile.TemporaryDirectory() as root:
            directory = Path(root)
            log = directory/"console.log"
            replacement = directory/"replacement.log"
            for path in (log, replacement):
                path.write_text(BANNER, encoding="utf-8")
            real_open = os.open
            descriptors = []

            def replaced(path, flags):
                replacement.replace(path)
                fd = real_open(path, flags)
                descriptors.append(fd)
                return fd

            with patch.object(boot_evidence.os, "open", side_effect=replaced):
                with self.assertRaisesRegex(OSError, "changed before"):
                    classify_log(log)
            self.assertEqual(len(descriptors), 1)
            with self.assertRaises(OSError):
                os.fstat(descriptors[0])

    @unittest.skipUnless(hasattr(os, "mkfifo") and hasattr(os, "O_NONBLOCK"),
                         "nonblocking POSIX open unavailable")
    def test_fifo_substitution_before_open_does_not_block(self):
        # The child has a timeout so a future blocking-open regression
        # cannot hang the reporting test itself.
        source = """
import os
from pathlib import Path
from unittest.mock import patch
import boot_evidence
log = Path("console.log")
log.write_text("ordinary", encoding="utf-8")
real_open = os.open
def swapped(path, flags):
    path.unlink()
    os.mkfifo(path)
    return real_open(path, flags)
with patch.object(boot_evidence.os, "open", side_effect=swapped):
    try:
        boot_evidence.classify_log(log)
    except OSError:
        pass
    else:
        raise AssertionError("accepted FIFO substitution")
"""
        with tempfile.TemporaryDirectory() as root:
            result = subprocess.run([sys.executable, "-c", source], cwd=root,
                                    env=dict(os.environ, PYTHONPATH=str(SCRIPT.parent.resolve())),
                                    capture_output=True, text=True, timeout=3)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_observed_changes_during_read_reject_completed_marker(self):
        with tempfile.TemporaryDirectory() as root:
            directory = Path(root)
            for mode in ("append", "replace", "unlink"):
                log = directory/(mode+".log")
                log.write_text(BANNER, encoding="utf-8")
                real_classify = classify_lines
                descriptors = []

                def changed(lines):
                    result = real_classify(lines)
                    descriptors.append(lines.fileno())
                    if mode == "append":
                        with log.open("a", encoding="utf-8") as output:
                            output.write("\nextra")
                    elif mode == "replace":
                        replacement = directory/"replacement.log"
                        replacement.write_text(BANNER, encoding="utf-8")
                        replacement.replace(log)
                    else:
                        log.unlink()
                    return result

                with patch.object(boot_evidence, "classify_lines", side_effect=changed):
                    with self.assertRaises(OSError, msg=mode):
                        classify_log(log)
                self.assertEqual(len(descriptors), 1)
                with self.assertRaises(OSError):
                    os.fstat(descriptors[0])

    def test_stable_empty_and_regular_log_with_no_final_newline(self):
        with tempfile.TemporaryDirectory() as root:
            log = Path(root)/"ordinary.log"
            for payload in ("", BANNER, GRUB+"\r\n"+MENU):
                log.write_bytes(payload.encode("utf-8"))
                self.assertEqual(classify_log(log), classify(payload))



if __name__ == "__main__":
    unittest.main()
