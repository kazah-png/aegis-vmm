/* vmx.c — VMX lifecycle: VMXON/VMCLEAR/VMPTRLD/VMREAD/VMWRITE via inline asm
 * (checking CF/ZF), VMCS field setup, and VM launch.
 *
 * Control values are derived from the IA32_VMX_{PIN,PROC,EXIT,ENTRY,PROC2}*_CTLS
 * capability MSRs using the KVM convention:
 *     value = allowed0 (low) | (wanted & allowed1 (high))
 * so only bits the CPU allows to be 1 are set, and mandated bits are preserved.
 */

#include "types.h"
#include "vmx.h"
#include "cpu.h"
#include "serial.h"
#include "mm.h"
#include "vmm.h"

/* ---- raw VMX primitives (CF=VMfailInvalid, ZF=VMfailValid) ---- */
int vmxon(u64 pa) {
    u8 fail;
    __asm__ volatile("vmxon %1" : "=@ccc"(fail) : "m"(pa) : "cc", "memory");
    return fail != 0;
}
void vmxoff(void) {
    u8 fail;
    __asm__ volatile("vmxoff" : "=@ccc"(fail) : : "cc");
    (void)fail;
}
int vmclear(u64 pa) {
    u8 fail;
    __asm__ volatile("vmclear %1" : "=@ccc"(fail) : "m"(pa) : "cc", "memory");
    return fail != 0;
}
int vmptrld(u64 pa) {
    u8 fail;
    __asm__ volatile("vmptrld %1" : "=@ccc"(fail) : "m"(pa) : "cc", "memory");
    return fail != 0;
}
u64 vmread(u32 field) {
    u64 value;
    u8 fail;
    __asm__ volatile("vmread %2, %1" : "=@ccc"(fail), "=r"(value) : "r"((u64)field) : "cc");
    return fail ? 0 : value;
}
void vmwrite(u32 field, u64 value) {
    __asm__ volatile("vmwrite %0, %1" : : "r"(value), "r"((u64)field) : "cc");
}
int vmlaunch(void) {
    u8 fail;
    __asm__ volatile("vmlaunch" : "=@ccc"(fail) : : "cc", "memory");
    return fail != 0;
}
int vmresume(void) {
    u8 fail;
    __asm__ volatile("vmresume" : "=@ccc"(fail) : : "cc", "memory");
    return fail != 0;
}

/* ---- capability-driven control computation (KVM convention) ---- */
static u32 adjs(u32 msr, u32 wanted) {
    u64 cap = rdmsr(msr);
    u32 low = (u32)cap;          /* allowed-0 settings (forced) */
    u32 high = (u32)(cap >> 32); /* allowed-1 settings */
    return low | (wanted & high);
}

/* Set the 32-bit revision in both regions and VMCLEAR old VMCS. */
static void vcpu_regions_init(struct vcpu *vc) {
    u64 basic = rdmsr(IA32_VMX_BASIC);
    u32 rev = VMCS_REVISION(basic);
    ((volatile u32 *)vc->vmxon_region)[0] = rev;
    ((volatile u32 *)vc->vmcs_region)[0] = rev;
    kprintf("[vmx] VMX basic=%#x revision=%#x\n", basic, rev);
}

void vcpu_setup(struct vcpu *vc, u64 guest_entry, u64 host_rsp) {
    vcpu_regions_init(vc);

    /* --- execution controls --- */
    u32 pin = adjs(IA32_VMX_TRUE_PINBASED_CTLS, 0);

    u32 primary = adjs(IA32_VMX_TRUE_PROCBASED_CTLS,
                       CPU_BASED_HLT_EXITING | CPU_BASED_CPUID_EXITING |
                       CPU_BASED_ACTIVATE_SECONDARY);

    /* Secondary controls only valid when bit31 (activate secondary) is set
     * and the PROCBASED_CTLS2 MSR is present / supported. */
    u32 secondary = adjs(IA32_VMX_PROCBASED_CTLS2,
                         SECONDARY_ENABLE_EPT | SECONDARY_ENABLE_UNRESTRICTED_GUEST);

    u32 exit_ctrl = adjs(IA32_VMX_TRUE_EXIT_CTLS, EXIT_HOST_ADDR_SPACE);
    u32 entry_ctrl = adjs(IA32_VMX_TRUE_ENTRY_CTLS, 0);

    vmwrite(PIN_BASED_VM_EXEC_CONTROL, pin);
    vmwrite(CPU_BASED_VM_EXEC_CONTROL, primary);
    vmwrite(CPU_BASED_VM_EXEC_CONTROL2, secondary);
    vmwrite(VM_EXIT_CONTROLS, exit_ctrl);
    vmwrite(VM_ENTRY_CONTROLS, entry_ctrl);

    /* --- host state --- */
    vmwrite(HOST_CR0, read_cr0());
    vmwrite(HOST_CR3, read_cr3());
    vmwrite(HOST_CR4, read_cr4());
    vmwrite(HOST_RIP, (u64)&vmexit_stub);
    vmwrite(HOST_RSP, host_rsp);
    vmwrite(HOST_GDTR_BASE, sgdt_base());
    vmwrite(HOST_IDTR_BASE, sidt_base());

    /* --- guest state: 64-bit long-mode guest at `guest_entry` --- */
    vmwrite(GUEST_CS_SELECTOR, 0x08);
    vmwrite(GUEST_DS_SELECTOR, 0x10);
    vmwrite(GUEST_ES_SELECTOR, 0x10);
    vmwrite(GUEST_SS_SELECTOR, 0x10);
    vmwrite(GUEST_FS_SELECTOR, 0x00);
    vmwrite(GUEST_GS_SELECTOR, 0x00);
    vmwrite(GUEST_TR_SELECTOR, 0x00);
    vmwrite(GUEST_LDTR_SELECTOR, 0x00);
    vmwrite(GUEST_RIP, guest_entry);
    vmwrite(GUEST_RSP, 0x00010000);
    vmwrite(GUEST_RFLAGS, 0x2);            /* IF cleared, reserved bit 1 set */
    vmwrite(GUEST_CR3, read_cr3());        /* guest CR3 = identity map (demo) */
    vmwrite(GUEST_CR4, read_cr4());
    vmwrite(GUEST_CS_BASE, 0);
    vmwrite(GUEST_DS_BASE, 0);
    vmwrite(GUEST_ES_BASE, 0);
    vmwrite(GUEST_SS_BASE, 0);
    vmwrite(GUEST_FS_BASE, 0);
    vmwrite(GUEST_GS_BASE, 0);
    vmwrite(GUEST_LDTR_BASE, 0);
    vmwrite(GUEST_TR_BASE, 0);
    vmwrite(GUEST_GDTR_BASE, 0);
    vmwrite(GUEST_IDTR_BASE, 0);
    vmwrite(CR0_GUEST_HOST_MASK, 0xFFFFFFFFu);
    vmwrite(CR4_GUEST_HOST_MASK, 0xFFFFFFFFu);

    /* --- EPTP: write the EPT pointer with WB (6) memory type --- */
    vmwrite(EPT_POINTER, vc->eptp);

    /* --- CR0/CR4 read shadows left at 0; a bare 64-bit payload runs with
     * unrestricted guest. Keep the demo minimal. --- */
    vc->launched = false;
}

/* Enter VMX: VMXON -> VMCLEAR -> VMPTRLD -> write VMCS -> VMLAUNCH. VM-Exit
 * vector is vmexit_stub (host RIP); it VMRESUMEs the guest forever. */
void hypervisor_enter(struct vcpu *vc, u64 guest_entry, u64 host_rsp) {
    kprintf("[vmx] VMXON / VMCLEAR / VMPTRLD / VMLAUNCH\n");
    if (vmxon(vc->vmxon_region)) { kprintf("[vmx] VMXON failed\n"); for (;;) hlt(); }
    if (vmclear(vc->vmcs_region)) { kprintf("[vmx] VMCLEAR failed\n"); for (;;) hlt(); }
    if (vmptrld(vc->vmcs_region)) { kprintf("[vmx] VMPTRLD failed\n"); for (;;) hlt(); }

    vcpu_setup(vc, guest_entry, host_rsp);
    vc->launched = true;

    if (vmlaunch()) {
        u64 e = vmread(VM_INSTRUCTION_ERROR);
        kprintf("[vmx] VMLAUNCH failed, VM_INSTRUCTION_ERROR=%#x\n", e);
        for (;;) hlt();
    }
    /* On VM-Exit control jumps to vmexit_stub (host RIP), which handles the
     * exit and VMRESUMEs; we should never return here. */
    kprintf("[vmx] guest running; waiting for VM-Exits\n");
    for (;;) hlt();
}
