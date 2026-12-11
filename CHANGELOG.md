# Changelog

All notable changes to AEGIS-VMM are documented here.
Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added
- **Formal EPT model + proofs** (`formal/`): `ept_non_present_denies_access`,
  `ept_spatial_isolation`, `ept_host_disjointness` — zero `sorry`, zero axioms,
  no Mathlib dependency. Verified with `lake build` (Lean 4.36).
- **Bare-metal skeleton** (`boot/`, `src/`, `include/`): Multiboot2 boot to long
  mode, COM1 serial logger, VMX lifecycle (IA32_FEATURE_CONTROL, fixed CR0/CR4,
  VMXON/VMCS/VMLAUNCH), 4-level EPT builder, VM-Exit dispatcher.
- **Guest payload** (`guest/`): CPUID `0x40000000` leaf, COM1 OUT, intentional
  out-of-bounds load to trigger an EPT Violation.
- **CI** (`.github/workflows/build-and-verify.yml`): builds the hypervisor,
  runs headless QEMU integration, verifies the Lean proof on ubuntu-latest.
