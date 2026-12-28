"""Offline reporting regression tests; no VM or hardware access."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from boot_evidence import classify, classify_lines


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


if __name__ == "__main__":
    unittest.main()
