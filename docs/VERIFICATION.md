# Verification status

What is proven/built by CI, and what still needs a real (nested-)VT-x host to
run the hypervisor fully.

## Proven and built on GitHub Actions (ubuntu-24.04)

| Check | How | Result |
|-------|-----|--------|
| Formal EPT isolation | `cd formal && lake build` (Lean 4.36, no Mathlib) | ✅ `EptModel`, `Isolation`, `IsolationTest`, `Main` type-check; zero `sorry`/`axiom` |
| Kernel compiles | `make` (`gcc -Wall -Wextra -Werror`) | ✅ ELF64 Multiboot2 kernel + flat guest payload |
| Bootable ISO | `make iso` (`grub-mkrescue` + `xorriso` + `mtools`) | ✅ `aegis-vmm.iso` |
| ISO boots GRUB | `make test-qemu` (QEMU TCG, headless) | ✅ GRUB loads the menu; a real kernel run needs nested VT-x |

## What TCG cannot do

QEMU's TCG emulator does not implement `VMXON`/`VMLAUNCH`/`VMRESUME` or nested
VT-x, so under TCG the kernel boots up to the point of entering VMX and stops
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
