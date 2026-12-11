/* main.c — kernel entrypoint. Boot asm jumps here in 64-bit long mode after
 * building the identity map. We: init serial, verify VMX, lock FEATURE_CONTROL,
 * adjust fixed CR0/CR4, build the EPT, and launch the guest via VMX.
 */

#include "types.h"
#include "serial.h"
#include "cpu.h"
#include "vmx.h"
#include "mm.h"
#include "vmm.h"

/* The flat guest payload (guest/payload.asm -> .guest_blob via objcopy; its
 * bounds are defined by linker.ld as __guest_start/__guest_end). */
extern char __guest_start[];
extern char __guest_end[];

static u8 host_stack[4096] __attribute__((aligned(16)));
static struct vcpu vc;

void kmain(void *mbi) {
    (void)mbi;
    serial_init();
    kprintf("\n=== AEGIS-VMM micro-hypervisor ===\n");
    kprintf("host: %s\n", "x86_64 (Long Mode)");

    cpu_check_vmx();
    mm_init((struct multiboot_info *)mbi);

    /* Host physical address of the payload blob == its VMA (identity map). */
    u64 blob = (u64)(unsigned long)__guest_start;
    u64 blob_end = (u64)(unsigned long)__guest_end;
    kprintf("[aegis] guest payload @ %#lx size=%lu bytes\n", blob, blob_end - blob);

    vc.vmxon_region = (u64)mm_alloc_page() << 12;
    vc.vmcs_region = (u64)mm_alloc_page() << 12;
    vc.eptp = ept_build(GUEST_PHYS_BASE, GUEST_PHYS_LIMIT, blob);

    kprintf("[aegis] launching guest at GPA %#lx (window %#lx..%#lx)\n",
            GUEST_PHYS_BASE, GUEST_PHYS_BASE, GUEST_PHYS_LIMIT);

    hypervisor_enter(&vc, GUEST_PHYS_BASE, (u64)&host_stack[sizeof host_stack]);

    kprintf("[aegis] unexpected return from hypervisor\n");
    for (;;) hlt();
}
