/* cpu.c — VMX capability checks, IA32_FEATURE_CONTROL lock, and fixed CR0/CR4
 * adjustment against the IA32_VMX_*_FIXED0/1 MSRs (SDM Vol. 3C §34.4.1). */

#include "types.h"
#include "cpu.h"
#include "serial.h"
#include "vmx.h"

bool cpu_vmx_available(void) {
    /* CPUID.1:ECX.VMX[5] */
    struct cpuid_result r = cpuid(1);
    return (r.ecx & (1u << 5)) != 0;
}

void cpu_lock_feature_control(void) {
    u64 fc = rdmsr(IA32_FEATURE_CONTROL);
    if (fc & FEATURE_CTL_LOCK) {
        kprintf("[cpu] IA32_FEATURE_CONTROL already locked: %#x\n", fc);
        if (!(fc & FEATURE_CTL_VMX_OUTSIDE_SMX)) {
            kprintf("[cpu] ERROR: VMX outside SMX not enabled\n");
            for (;;) hlt();
        }
        return;
    }
    wrmsr(IA32_FEATURE_CONTROL,
          FEATURE_CTL_LOCK | FEATURE_CTL_VMX_OUTSIDE_SMX);
    kprintf("[cpu] IA32_FEATURE_CONTROL locked + VMX outside SMX\n");
}

void cpu_fixed_cr_adjust(void) {
    /* CR0: cr0 = (cr0 & fixed1) | fixed0 */
    u64 c0m = rdmsr(IA32_VMX_CR0_FIXED0);
    u64 c0M = rdmsr(IA32_VMX_CR0_FIXED1);
    u64 c0 = read_cr0();
    c0 = (c0 & c0M) | c0m;
    write_cr0(c0);

    u64 c4m = rdmsr(IA32_VMX_CR4_FIXED0);
    u64 c4M = rdmsr(IA32_VMX_CR4_FIXED1);
    u64 c4 = read_cr4();
    c4 = (c4 & c4M) | c4m;
    write_cr4(c4);

    kprintf("[cpu] fixed CR0=%#x CR4=%#x\n", c0, c4);
}

void cpu_check_vmx(void) {
    if (!cpu_vmx_available()) {
        kprintf("[cpu] FATAL: VMX (CPUID.1:ECX.VMX) not available\n");
        for (;;) hlt();
    }
    cpu_lock_feature_control();
    cpu_fixed_cr_adjust();
    /* Ensure EFER.LME for long-mode guest baseline (we run host in long mode). */
}
