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
        } else if (leaf == 0) {
            regs->rax = 0x16;
            regs->rbx = 0x756E6547;                 /* Genu */
            regs->rcx = 0x6C65746E;                 /* ntel */
            regs->rdx = 0x49656E69;                 /* ineI */
        } else {
            regs->rax = 0; regs->rbx = 0; regs->rcx = 0; regs->rdx = 0;
        }
        advance_rip(vmread(VM_EXIT_INSTR_LEN));
        break;
    }
    case EXIT_REASON_HLT:
        kprintf("[vmexit] guest HLT: clean halt\n");
        vmxoff_and_stop("guest-halt");
        break;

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
