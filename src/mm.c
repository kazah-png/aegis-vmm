/* mm.c — simple physical page allocator + 4-level EPT builder (SDM §28.3).
 *
 * The demo hypervisor uses a tiny static arena of zeroed 4 KiB pages to hold
 * the PML4/PDPT/PD/PT and the VMX regions; real hardware would pull frame
 * numbers from the multiboot memory map. Frame numbers are used throughout so
 * `* 4096` yields the physical address.
 */

#include "types.h"
#include "mm.h"
#include "cpu.h"
#include "serial.h"

/* --- tiny static arena (identity-mapped low memory, zeroed by boot .bss) --- */
#define ARENA_PAGES 1024u
static u64 arena_bitmap[(ARENA_PAGES + 63) / 64];

static u64 next_frame = 0x1000; /* start above common low memory */

static void mark_used(u64 frame) {
    arena_bitmap[frame / 64] |= (1ull << (frame % 64));
}

void mm_init(u64 mem_avail_top) {
    (void)mem_avail_top;
    for (u32 i = 0; i < (ARENA_PAGES + 63) / 64; i++) arena_bitmap[i] = 0;
}

void mm_next_frame(u64 *frame) {
    for (; *frame < ARENA_PAGES; (*frame)++) {
        if ((arena_bitmap[*frame / 64] & (1ull << (*frame % 64))) == 0) {
            mark_used(*frame);
            return;
        }
    }
    for (;;) hlt(); /* OOM */
}

u64 mm_alloc_page(void) {
    u64 f = next_frame;
    mm_next_frame(&next_frame);
    /* zero the page */
    u8 *p = (u8 *)(f * PAGE_SIZE);
    for (u32 i = 0; i < PAGE_SIZE; i++) p[i] = 0;
    return f;
}

void ept_set_mem_type(ept_pte_t *e, u64 type) {
    e->bits_3_5 = type & 7;
    e->present = 1;
    e->write = 1;
    e->exec = 1;
}

static ept_pte_t *new_table(u64 *frame) {
    *frame = mm_alloc_page();
    return (ept_pte_t *)(*frame * PAGE_SIZE);
}

/* Build EPT mapping guest [guest_base, guest_limit) (page-aligned) onto host
 * frames starting at host_frame. Returns the EPT pointer (with flags). */
u64 ept_build(u64 guest_base, u64 guest_limit, u64 host_frame) {
    u64 fpml4, fpdpt, fpd;
    ept_pte_t *pml4 = new_table(&fpml4);
    ept_pte_t *pdpt = new_table(&fpdpt);
    ept_pte_t *pd = new_table(&fpd);

    u64 start_page = ALIGN_DOWN(guest_base, PAGE_SIZE) >> 12;
    u64 end_page = ALIGN_UP(guest_limit, PAGE_SIZE) >> 12;

    /* Only one 4K page of the window is mapped per PD->PT in this demo's
     * linear 0..2 MiB range; for simplicity each 2 MiB PD entry uses 4K PTs.
     * We allocate one PT for the whole requested window (<= 2 MiB). */
    u64 fpt;
    ept_pte_t *pt = new_table(&fpt);

    for (u64 g = start_page, h = host_frame >> 12; g < end_page; g++, h++) {
        u64 p4 = (g >> 27) & 0x1FF;   /* PML4 index */
        u64 p3 = (g >> 18) & 0x1FF;   /* PDPT index */
        u64 p2 = (g >> 9) & 0x1FF;    /* PD index */
        u64 p1 = g & 0x1FF;           /* PT index */
        if (p3 == 0 && p2 == 0) {
            if (p4 != 0) { kprintf("[mm] EPT window exceeds demo mapping\n"); for (;;) hlt(); }
            pml4[p4].present = 1; pml4[p4].write = 1; pml4[p4].exec = 1;
            pml4[p4].phys_frame = fpdpt;
            pdpt[p3].present = 1; pdpt[p3].write = 1; pdpt[p3].exec = 1;
            pdpt[p3].phys_frame = fpd;
            pd[p2].present = 1; pd[p2].write = 1; pd[p2].exec = 1;
            pd[p2].phys_frame = fpt;
            pt[p1].present = 1; pt[p1].write = 1; pt[p1].exec = 1;
            pt[p1].phys_frame = h;
            ept_set_mem_type(&pt[p1], 6);   /* WB */
        }
    }

    u64 eptp = (fpml4 << 12) | (3ull << 3) | 6ull; /* PML4 phys | 4-level walk | WB */
    kprintf("[mm] EPT built: pml4=%#x pdpt=%#x pd=%#x pt=%#x eptp=%#x (guest %#x..%#x)\n",
            fpml4 << 12, fpdpt << 12, fpd << 12, fpt << 12, eptp, guest_base, guest_limit);
    return eptp;
}
