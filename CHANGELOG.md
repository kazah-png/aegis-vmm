# Changelog

All notable changes to AEGIS-VMM are documented here.
Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Fixed
- The offline evidence reader accepts only regular saved files, refuses
  links and special files, and checks the opened object and named entry
  before publishing a classification. Five inert regressions cover
  replacement, FIFO substitution, late changes and stable files.
  No kernel, proof, or VM execution changes.

### Added
- Opt-in SHA-256 and exact raw byte count of the completed offline saved
  log for artifact comparison, bounded incremental reads and clean EOF.
  Three inert reporting regressions; no kernel, proof, VM or hardware changes.
- Optional versioned JSON summary of saved-log classifications with
  normalized marker counts and first logical line numbers; no log text
  or path in the report. Four inert tests; no kernel, proof, or VM
  execution changes.
- Independent read-only offline-evidence CI runs the reporting suite.
  Incremental log reading preserves marker precedence and waits for clean
  EOF; four new regressions cover mixed separators, large logs, late
  invalid UTF-8 and unopenable inputs. No kernel or proof changes.
- Offline boot-evidence classifier with six regression tests: distinguish a
  GRUB menu from the complete kernel banner in saved console/job logs.
  Pin the observed December 14 CI evidence in the verification record;
  clarify that the best-effort boot steps do not prove a kernel or
  virtualization run.
- **Concrete property tests** (`formal/Aegis/IsolationTest.lean`): apply the
  theorems to a hand-built EPT — GPA-0 lands inside `[0, 2 MiB)` and an
  out-of-window frame is unreachable. Imported by `Main.lean` so `lake build`
  checks it in CI.
- **CI green**: bare-metal kernel builds to ELF + ISO and the recorded
  headless QEMU run reached the GRUB menu; `lake build` proves `EptModel`/`Isolation`/`IsolationTest` with zero
  `sorry` on GitHub Actions.
- **Formal EPT model + proofs** (`formal/`): `ept_non_present_denies_access`,
  `ept_spatial_isolation`, `ept_host_disjointness` — zero `sorry`, zero axioms,
  no Mathlib dependency. Verified with `lake build` (Lean 4.36).
- **Bare-metal skeleton** (`boot/`, `src/`, `include/`): Multiboot boot to long
  mode, COM1 serial logger, VMX lifecycle (IA32_FEATURE_CONTROL, fixed CR0/CR4,
  VMXON/VMCS/VMLAUNCH), 4-level EPT builder, VM-Exit dispatcher.
- **Guest payload** (`guest/`): CPUID `0x40000000` leaf, COM1 OUT, intentional
  out-of-bounds load to trigger an EPT Violation.
- **CI** (`.github/workflows/build-and-verify.yml`): builds the hypervisor,
  runs headless QEMU integration, verifies the Lean proof on ubuntu-latest.
