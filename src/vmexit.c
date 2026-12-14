/* vmexit.c — deterministic VM-Exit dispatcher.
 *
 * Handlers:
 *   EXIT_REASON_CPUID (10)    emulate leaves; return "AEGIS-VMM\0\0\0" on
 *                             0x40000000; advance GUEST_RIP.
 *   EXIT_REASON_HLT (12)      guest halted -> clean teardown.
 *   EXIT_REASON_EPT_VIOLATION (48)  quarantine: log GPA + qualification, and
 *                             stop (hardware EPT blocked the access).
 *   default                   log and stop.
 */

#include "types.h"
#include "vmx.h"
#include "cpu.h"
#include "serial.h"
#include "vmm.h"

static void advance_rip(u64 len) {
    vmwrite(GUEST_RIP, vmread(GUEST_RIP) + len);
}

/* QEMU `isa-debug-exit` device: writes a value to port 0x501, exits with 0x1|.. */
static void qemu_debug_exit(u8 code) {
    u16 port = 0x501; /* > 255 -> 16-bit port, must sit in DX */
    __asm__ volatile("outb %0, %1" : : "a"(code), "d"(port));
}

static void vmxoff_and_stop(const char *why) {
    kprintf("[aegis] %s -> VMXOFF + debug-exit\n", why);
    vmxoff();
    qemu_debug_exit(0x01);
    for (;;) hlt();
}

void vmexit_dispatch(struct guest_regs *regs) {
    u64 reason = vmread(VM_EXIT_REASON) & 0xFFFFu;

    switch (reason) {
    case EXIT_REASON_CPUID: {
        u32 leaf = (u32)regs->rax;
        if (leaf == 0x40000000) {
            /* hypervisor interface: EBX:ECX:EDX = "AEGIS-VMM\0\0\0" */
            regs->rax = 0x40000000;                 /* max hypervisor leaf */
            regs->rbx = 0x49474541;                 /* AEGI */
            regs->rcx = 0x4D562D53;                 /* S-VM */
            regs->rdx = 0x0000004D;                 /* M\0\0\0 */
            kprintf("[vmexit] CPUID 0x40000000 -> \"AEGIS-VMM\"\n");
        } else {
            /* Other leaves: pass through the host's real answer. */
            struct cpuid_result r = cpuid(leaf);
            regs->rax = r.eax; regs->rbx = r.ebx;
            regs->rcx = r.ecx; regs->rdx = r.edx;
            kprintf("[vmexit] CPUID %#x -> %#x %#x %#x %#x\n",
                    leaf, r.eax, r.ebx, r.ecx, r.edx);
        }
        advance_rip(vmread(VM_EXIT_INSTR_LEN));
        break;
    }
    case EXIT_REASON_IO: {
        /* EXIT_QUALIFICATION: bit0 = direction (0 IN, 1 OUT); bits 16:31 = port. */
        u32 qual = (u32)vmread(EXIT_QUALIFICATION);
        u32 port = (qual >> 16) & 0xFFFFu;
        bool is_out = (qual & 1u) != 0;
        if (is_out && port == 0x3F8) {
            serial_putc((char)(regs->rax & 0xFF));   /* emulate guest COM1 OUT */
        } else {
            kprintf("[vmexit] IO %s port %#x size=%u\n", is_out ? "OUT" : "IN",
                    port, (qual >> 2) & 3u);
        }
        advance_rip(vmread(VM_EXIT_INSTR_LEN));
        break;
    }
    case EXIT_REASON_HLT:
        kprintf("[vmexit] guest HLT: clean halt\n");
        vmxoff_and_stop("guest-halt");
        break;

    case EXIT_REASON_MSR_READ:
    case EXIT_REASON_MSR_WRITE: {
        /* RCX = MSR index; RAX:RDX = data. Passthrough for the MSRs a
         * 64-bit guest actually needs; ignore the rest as 0. */
        u32 msr = (u32)(vmread(EXIT_QUALIFICATION) & 0xFFFFFFFFu);
        if (reason == EXIT_REASON_MSR_READ) {
            u64 v = 0;
            switch (msr) {
            case 0x10u:       v = rdmsr(0x10); break;       /* TSC */
            case 0x277u:      v = rdmsr(0x277); break;      /* IA32_PAT */
            case 0xC0000080u: v = rdmsr(0xC0000080); break; /* EFER */
            default:          v = 0; break;
            }
            regs->rax = (u32)v;
            regs->rdx = (u32)(v >> 32);
            kprintf("[vmexit] MSR read %#x -> %#llx\n", msr, v);
        } else {
            u64 v = ((u64)(u32)regs->rdx << 32) | (u32)regs->rax;
            switch (msr) {
            case 0x277u:      wrmsr(0x277, v); break;
            case 0xC0000080u: wrmsr(0xC0000080, v); break;
            default:          break;                        /* ignore */
            }
            kprintf("[vmexit] MSR write %#x = %#llx\n", msr, v);
        }
        advance_rip(vmread(VM_EXIT_INSTR_LEN));
        break;
    }

    case EXIT_REASON_EPT_VIOLATION: {
        u64 gpa = vmread(GUEST_PHYSICAL_ADDRESS);
        u64 qual = vmread(EXIT_QUALIFICATION);
        kprintf("[aegis] EPT VIOLATION BLOCKED: GPA=0x%x QUAL=%#x\n", gpa, qual);
        kprintf("[aegis] out-of-window guest access quarantined by hardware EPT\n");
        vmxoff_and_stop("ept-violation");
        break;
    }
    default:
        kprintf("[vmexit] unhandled exit reason %d; halting\n", (int)reason);
        vmxoff_and_stop("unhandled");
        break;
    }
}
