# Architecture

AEGIS-VMM is a bare-metal **Type-1 micro-hypervisor** (ring −1) running directly
on Intel VT-x/VMX with a 4-level EPT, isolating a small guest window from the
host.

```
             guest payload (ring 0/3 guest, 64-bit)
                |  CPUID 0x40000000 · OUT 0x3F8 · OOB load @ GPA 0x500000
                ▼
 ┌──────────────────────────────────────────────────────────────┐
 │ AEGIS-VMM (ring −1)                                           │
 │  VMXON → VMCLEAR → VMPTRLD → [VMCS] → VMLAUNCH               │
 │  EPT: PML4→PDPT→PD→PT  maps GPA [0, 2 MiB)                   │
 │  vmexit_stub → vmexit_dispatch(CPUID/HLT/EPT/…)               │
 └──────────────────────────────────────────────────────────────┘
```

## Boot flow (`boot/multiboot2.asm` → `src/main.c`)

1. Multiboot2 header (magic, arch, length, checksum, tag).
2. Early 32-bit stub: build PML4/PDPT/PD with 2 MiB huge pages over the first
   1 GiB, enable **CR4.PAE**, load CR3, set **EFER.LME**, enable **CR0.PG**,
   far-jump into 64-bit code.
3. `kmain`: COM1 init → VMX checks → EPT build → VMX launch.

The linker loads the kernel at physical 1 MiB with **VMA == LMA == physical**
so every symbol doubles as its host physical address (needed to point the EPT
at the guest payload).

## VMX lifecycle (`src/vmx.c`, `src/vmx_asm.asm`)

- `cpu.c`: confirms `CPUID.1:ECX.VMX[5]`, locks `IA32_FEATURE_CONTROL` (bit 0 +
  bit 2), and adjusts CR0/CR4 against `IA32_VMX_{CR0,CR4}_FIXED0/1`.
- `vmx.c` inline-asm primitives (`vmxon`, `vmclear`, `vmptrld`, `vmread`,
  `vmwrite`, `vmlaunch`, `vmresume`) that read CF (VMfailInvalid) / ZF
  (VMfailValid) and surface `VM_INSTRUCTION_ERROR` (0x4400) on failure.
- Controls are derived from the `IA32_VMX_TRUE_*_CTLS` MSRs (KVM convention:
  `value = allowed0 | (wanted & allowed1)`), enabling secondary controls, EPT,
  and unrestricted guest.
- `vmexit_stub` (NASM) pushes the guest GPRs into `struct guest_regs`, calls
  `vmexit_dispatch`, pops them, and `VMRESUME`s.

## Memory isolation (`src/mm.c`)

- An arena allocator hands out zeroed 4 KiB frames.
- `ept_build` constructs PML4→PDPT→PD→PT and maps guest `[0, 2 MiB)` onto the
  payload's host frames with **WB (type 6)** and `R | W | X`.
- Host-only hypervisor pages are simply absent (`!Present`) from the EPT, so the
  guest physically cannot reach them — this is exactly what the Lean proof
  (`ept_host_disjointness`) asserts.

## VM-Exit handling (`src/vmexit.c`)

| Reason | Code | Action |
|--------|------|--------|
| CPUID  | 10   | emulate; `0x40000000` → `"AEGIS-VMM\0\0\0"`; advance RIP |
| HLT    | 12   | log clean halt, VMXOFF + debug-exit (port 0x501) |
| I/O | 30 | emulate `OUT 0x3F8` to host COM1; advance RIP |
| MSR read/write | 31/32 | passthrough for EFER/PAT/TSC, else 0/ignore; advance RIP |
| EPT violation | 48 | log `GPA`+`QUAL`, quarantine, VMXOFF + debug-exit |

## Limits & status

This is a demonstration hypervisor: the guest runs with a minimal VMCS (no full
TSS/IDT handoff in the guest), the host GDT/IDT are reused, and VMLAUNCH needs
real (nested) VT-x — TCG inside QEMU cannot run VMXON, so integration must run
under KVM/nested-VTX. See [FORMAL_SPEC](FORMAL_SPEC.md) for the proof mapping.
