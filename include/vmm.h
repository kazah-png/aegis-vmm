#pragma once
/* vmm.h — vCPU state, guest register frame, and VMCS configuration. */

#include "types.h"
#include "vmx.h"

/* GPR frame pushed by vmexit_stub (NASM) on every VM-Exit. */
struct guest_regs {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rdi, rsi, rbp, rbx, rdx, rcx, rax;
    /* the VMCS holds guest RSP/RIP, so they aren't pushed. */
};

struct vcpu {
    u64 vmxon_region;   /* host physical address */
    u64 vmcs_region;
    u64 eptp;           /* EPT pointer with flags */
    u64 msr_bitmap;     /* 4-page MSR-interception bitmap (host phys) */
    u64 io_bitmap_a;    /* 2-page I/O bitmap (host phys); A covers ports 0-7FFF */
    bool launched;
};

/* Serial / demo limits. */
#define GUEST_PHYS_BASE 0x00000000ull
#define GUEST_PHYS_LIMIT 0x00200000ull   /* 2 MiB guest window */

/* Entry points */
void vmm_init(void);
void vcpu_setup(struct vcpu *vc, u64 guest_entry, u64 host_rsp);
void hypervisor_enter(struct vcpu *vc, u64 guest_entry, u64 host_rsp);
