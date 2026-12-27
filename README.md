# AEGIS-VMM

[![CI](https://github.com/kazah-png/aegis-vmm/actions/workflows/build-and-verify.yml/badge.svg)](https://github.com/kazah-png/aegis-vmm/actions/workflows/build-and-verify.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

**Maintainer:** [Kazah](https://github.com/kazah-png) — sole contributor.

**A**symmetrical **E**xecution & **G**uarded **I**solation **S**ystem — a bare-metal
x86_64 **Type-1 micro-hypervisor** (Intel VT-x / VMX, 4-level EPT) written in
**C17 + NASM x86_64**, paired with a **zero-`sorry` formal proof in Lean 4** of
strict spatial memory isolation across its Extended Page Tables.

**⚠️ Authorized usage only.** This is research/educational code for people who
own or are contracted to test the hardware they run it on. It installs a Type-1
hypervisor (ring −1) on the underlying machine and uses MSRs / VMCS / CR0/CR4.
Run it only on hardware you control, under QEMU for development.

> **Status: CI-validated.** The Lean 4 proof is verified (`lake build`, zero
> `sorry`); the C17/NASM kernel compiles to a Multiboot2 ELF, and the
> ISO reached the GRUB menu in the recorded headless QEMU run. That observation
> is not evidence that the kernel banner, guest execution or hardware isolation
> ran successfully. See [the verification record](docs/VERIFICATION.md).

## What it is

```
        guest (ring 3 / ring 0 guest)        ── a bare-metal payload
            │   CPUID 0x40000000 / INT / OUT 0x3F8 / OOB load at GPA 0x0050_0000
            ▼
        ┌──────────────────────────────────────────────┐
        │  AEGIS-VMM hypervisor (ring −1)               │
        │  VMXON → VMCS → VMLAUNCH → vmexit_dispatch   │
        │  EPT: PML4→PDPT→PD→PT, guest window [0,2MiB] │
        │  handlers: CPUID(10) HLT(12) EPT(48) ...     │
        └──────────────────────────────────────────────┘
```

The formal model (`formal/`) proves three properties over the 4-level EPT walk:

1. **`ept_non_present_denies_access`** — absent / non-present / permission-less
   leaves translate to `none` (guest access refused).
2. **`ept_spatial_isolation`** — if every present leaf maps inside the declared
   `[base, limit)` window, every successful translation lands inside it.
3. **`ept_host_disjointness`** — any host frame outside the window is
   unreachable by any guest `gpa`/`access`.

## Repository layout

```
aegis-vmm/
├── boot/multiboot2.asm     Multiboot header, GDT64, identity map, → long mode
├── include/                types.h serial.h cpu.h vmx.h mm.h vmm.h
├── src/                    main.c serial.c cpu.c vmx_asm.asm vmx.c mm.c vmexit.c
├── guest/payload.asm       flat-binary guest (CPUID leaf, COM1 I/O, OOB trip)
├── formal/                 Lean 4 model + proofs (lake build, zero sorry)
└── docs/                   ARCHITECTURE.md, FORMAL_SPEC.md
```

## Demo run (expected serial on a nested-VT-x host)

```
=== AEGIS-VMM micro-hypervisor ===
[cpu] IA32_FEATURE_CONTROL locked + VMX outside SMX
[vmx] VMXON / VMCLEAR / VMPTRLD / VMLAUNCH
[vmexit] CPUID 0x40000000 -> "AEGIS-VMM"
[vmexit] MSR read 0x10 -> 0x...        (guest rdmsr)
[vmexit] MSR write 0x277 = 0x12345678  (guest wrmsr)
[aegis] EPT VIOLATION BLOCKED: GPA=0x00500000 QUAL=...
[aegis] out-of-window guest access quarantined by hardware EPT
```

## Visuals

<p align="center"><img src="docs/fig/architecture.svg" width="740" alt="AEGIS-VMM architecture"></p>

<p align="center"><img src="docs/fig/isolation.svg" width="740" alt="EPT spatial isolation proof"></p>

## Build & verify

```bash
make            # -> build/aegis-vmm.elf (and .iso if grub/xorriso present)
make test-qemu  # headless boot attempt; inspect the observed console markers
cd formal && lake build    # verify the Lean 4 proof
```

No GNU toolchain? (e.g. Windows with LLVM + NASM) build with clang/lld:

```bash
bash scripts/build-local.sh   # -> build-local/aegis-vmm.elf
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/FORMAL_SPEC.md](docs/FORMAL_SPEC.md) and
[docs/VERIFICATION.md](docs/VERIFICATION.md) (what CI proves vs. what needs a
real nested-VT-x host).
