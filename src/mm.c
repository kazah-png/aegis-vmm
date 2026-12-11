/* mm.c — physical page allocator driven by the Multiboot memory map, plus the
 * 4-level EPT builder (SDM §28.3).
 *
 * At boot the kernel receives a Multiboot v1 info block (EBX). We scan its
 * available-RAM entries, pick a suitable identity-mapped region below 1 GiB,
 * and bump-allocate 4 KiB frames from it. `frame * 4096` is the host physical
 * address of any page we hand out.
 */

#include "types.h"
#include "mm.h"
#include "cpu.h"
#include "serial.h"

/* --- physical allocator range (from the mmap) --- */
static u64 p_base;   /* physical base (bytes), page-aligned */
static u64 p_frames; /* total usable frames in range */
static u64 p_next;   /* next free frame index within range */
static bool p_ready = false;

/* Pick the first available region >= 16 MiB, below 1 GiB, after the 1 MiB mark. */
static bool region_ok(u64 addr, u64 len) {
    return addr >= 0x100000ull && (addr + len) <= 0x40000000ull
        && len >= (16ull << 20);
}

void mm_init(struct multiboot_info *mbi) {
    p_ready = false;
    if (mbi && (mbi->flags & MULTIBOOT_INFO_MMAP_FLAG) && mbi->mmap_addr) {
        u8 *cursor = (u8 *)(u64)mbi->mmap_addr;
        u32 rem = mbi->mmap_length;
        while (rem >= sizeof(struct multiboot_mmap_entry)) {
            struct multiboot_mmap_entry *e = (struct multiboot_mmap_entry *)cursor;
            u32 total = e->size + 4;               /* size field + rest */
            if (total < sizeof(*e) || total > rem) break;
            if (e->type == MULTIBOOT_MMAP_AVAILABLE && region_ok(e->addr, e->len)) {
                u64 base = ALIGN_UP(e->addr, PAGE_SIZE);
                u64 avail = e->len - (base - e->addr);
                p_base = base;
                p_frames = avail / PAGE_SIZE;
                p_next = 0;
                p_ready = true;
                kprintf("[mm] mmap region base=%#llx len=%#llx (%u frames)\n",
                        base, avail, (u32)p_frames);
                break;
            }
            cursor += total;
            rem -= total;
        }
    }
    if (!p_ready) {
        /* Fallback (no mmap): bump from 8 MiB identity-mapped low memory. */
        p_base = 0x00800000ull;
        p_frames = (32ull << 20) / PAGE_SIZE;
        p_next = 0;
        p_ready = true;
        kprintf("[mm] no mmap; using fallback low-memory region\n");
    }
}

void mm_next_frame(u64 *frame) {
    if (p_next >= p_frames) {
        kprintf("[mm] OUT OF PHYSICAL MEMORY\n");
        for (;;) hlt();
    }
    *frame = (p_base / PAGE_SIZE) + p_next;
    p_next++;
}

u64 mm_alloc_page(void) {
    u64 frame = 0;
    mm_next_frame(&frame);
    u8 *p = (u8 *)(frame * PAGE_SIZE);
    for (u32 i = 0; i < PAGE_SIZE; i++) p[i] = 0;
    return frame;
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

    u64 eptp = (fpml4 << 12) | (3ull << 3) | 6ull; /* PML4 phys | 4-level | WB */
    kprintf("[mm] EPT pml4=%#llx pdpt=%#llx pd=%#llx pt=%#llx eptp=%#llx (guest %#llx..%#llx)\n",
            fpml4 << 12, fpdpt << 12, fpd << 12, fpt << 12, eptp, guest_base, guest_limit);
    return eptp;
}
