# Verification status

What is proven/built by CI, and what still needs a real (nested-)VT-x host to
run the hypervisor fully.

## Recorded checks on GitHub Actions (ubuntu-24.04)

| Check | How | Result |
|-------|-----|--------|
| Formal EPT isolation | `cd formal && lake build` (Lean 4.36, no Mathlib) | ✅ `EptModel`, `Isolation`, `IsolationTest`, `Main` type-check; zero `sorry`/`axiom` |
| Kernel compiles | `make` (`gcc -Wall -Wextra -Werror`) | ✅ ELF64 Multiboot2 kernel + flat guest payload |
| ISO image | `make iso` (`grub-mkrescue` + `xorriso` + `mtools`) | Observed image creation; best-effort step |
| ISO reaches GRUB | `make test-qemu` (QEMU TCG, headless) | Observed GRUB menu; best-effort step, not a kernel-run gate |

### Evidence boundary

The [December 14, 2026 run](https://github.com/kazah-png/aegis-vmm/actions/runs/49214889552)
for [b500aa5](https://github.com/kazah-png/aegis-vmm/commit/b500aa5dfab4374608df9f16bd21f5f8f42c8447)
completed its two jobs. The formal job built the four project modules
and executable and completed its source check. The build job compiled
the kernel and produced an ISO. The captured console showed the GRUB
version and selected menu entry, but not the standalone kernel banner.
A generic success line from the boot wrapper is not stronger evidence
than the captured console. The ISO and QEMU steps are best-effort;
a green workflow alone does not establish a successful boot past GRUB.
This record applies to that commit, not later runs or other hosts.

An **offline** reporting helper classifies an already-captured UTF-8
console or GitHub job log without starting any process other than the
Python reader:

```bash
python3 scripts/boot_evidence.py captured-console.log
python3 scripts/boot_evidence.py --json captured-console.log
python3 scripts/boot_evidence.py --json --fingerprint captured-console.log
python3 -m unittest discover -s scripts -p 'test_*.py'
```

The output is `grub-menu-observed`, `kernel-banner-observed`, or
`no-complete-marker`. The latter denotes missing evidence, not proof
of a failed launch. A standalone full kernel banner is stronger than
a menu label, but neither establishes that virtualization or memory
isolation was exercised. The classifier deliberately does not infer
those claims. It recognizes ANSI terminal decoration and timestamps,
and rejects partial banner strings and shell-command echoes as kernel
evidence. The pinned run above classifies as `grub-menu-observed`.

The optional `--json` view reports the same classification with
`schema_version: 1`, total `line_count`, and `markers` entries for
`grub`, `menu`, and `kernel`. Each entry contains the number of
normalized logical lines matching that marker and its one-based
`first_line` (JSON null if absent). Line numbers include blank lines
and the Unicode line separators accepted by the text classifier, so
they are logical rather than raw-byte offsets. Repeated occurrences
on one line count once for that marker. No original log text or file
path is included. This is a more inspectable summary, not proof of
authenticity, boot success, or isolation.

With `--json --fingerprint`, add `source_bytes` and `source_sha256` for
the exact raw bytes delivered to the UTF-8 decoder, before any
newline or terminal normalization. The SHA-256 is lowercase hex;
a clean EOF and the existing descriptor/path observations are
required before publication. Reads are bounded by the initial
size plus one byte, so growth or early EOF rejects the report.
The digest supports comparing copies of a saved artifact, not
authenticating its origin or making any claim about execution.
Without the option the existing schema-1 output is unchanged;
`--fingerprint` without `--json` is an argument error.

The CLI reads the UTF-8 log incrementally rather than loading the entire
file into memory, and publishes a classification only after reaching a
clean EOF. Use a completed regular file, not a device, live pipe or final
symlink.
The helper checks the opened file and named entry against the original
identity, mode, size and timestamps, and rejects observed changes before
or during reading. This is a best-effort metadata comparison, not a
guarantee of atomic snapshot, unchanged content or authentic evidence.
Invalid UTF-8, read errors or observed file changes return exit code 2
with no classification on stdout, even after an observed marker. Memory use is
bounded by the longest line and the text reader's buffer. The independent
`offline-evidence` workflow runs all fifteen reporting regressions on push
and pull request; it does not build the kernel, start a VM, or validate
hardware isolation.

## What TCG cannot do

QEMU's TCG emulator does not implement `VMXON`/`VMLAUNCH`/`VMRESUME` or nested
VT-x, so if the kernel reaches its hardware check under TCG, it stops
(`cpu_check_vmx` sees no VMX and halts). That is expected and intentional.

## Running the real hypervisor (needs nested VT-x)

On a host (or a VM) with nested VT-x exposed to the guest OS — e.g. a Linux KVM
guest started with `-cpu host,+vmx` or bare metal — boot the ISO and watch
COM1:

```
=== AEGIS-VMM micro-hypervisor ===
[cpu]  ...
[cpu] IA32_FEATURE_CONTROL locked + VMX outside SMX
[cpu] fixed CR0=.. CR4=..
[vmx]  VMXON / VMCLEAR / VMPTRLD / VMLAUNCH
[vmexit] CPUID 0x40000000 -> "AEGIS-VMM"
AEGIS-VMM guest: ... now triggering OOB load
[aegis] EPT VIOLATION BLOCKED: GPA=0x00500000 QUAL=...
[aegis] out-of-window guest access quarantined by hardware EPT
```

The expected markers the hypervisor logs at each stage:

| Marker | Meaning |
|--------|---------|
| `=== AEGIS-VMM micro-hypervisor ===` | kernel reached `kmain` (boot OK) |
| `IA32_FEATURE_CONTROL locked` + `VMXON … VMLAUNCH` | VT-x lifecycle OK |
| `CPUID 0x40000000 -> "AEGIS-VMM"` | guest probed the hypervisor leaf |
| `MSR read / MSR write` | guest `rdmsr`/`wrmsr` intercepted via the MSR bitmap |
| `[vmexit] IO OUT port 0x3f8` | guest `OUT 0x3F8` intercepted and emulated to host COM1 |
| `EPT VIOLATION BLOCKED: GPA=0x00500000` | out-of-window guest access quarantined (exit 48) |

Run on such a host:

```bash
make                          # build ELF + (ISO if grub present)
make qemu                     # or: qemu-system-x86_64 -cdrom aegis-vmm.iso ...
```
