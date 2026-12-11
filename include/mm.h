#pragma once
/* mm.h — physical page allocator + 4-level EPT structures (SDM Vol. 3C §28.3). */

#include "types.h"

/* ---- EPT page-table entry format (SDM Figure 28-1) ---- */
struct ept_pte {
    u64 present : 1;     /* bit 0  */
    u64 write   : 1;     /* bit 1  */
    u64 exec    : 1;     /* bit 2  */
    u64 bits_3_5 : 3;    /* memory type (3 bits, bit 3..5) */
    u64 igonre6     : 1;
    u64 phys_frame  : 40; /* bits 12..51 */
    u64 available   : 3;
    u64 bits_56_62  : 7;
    u64 sup_visor   : 1;   /* bit 63 */
} __attribute__((packed));

typedef struct ept_pte ept_pte_t;

STATIC_ASSERT(sizeof(struct ept_pte) == 8, ept_pte_size);

extern u64 g_guest_phys_base;
extern u64 g_guest_phys_limit;

void mm_init(struct multiboot_info *mbi);
void mm_next_frame(u64 *frame);
u64  mm_alloc_page(void);              /* returns a frame number (page-sized) */
u64  ept_build(u64 guest_base, u64 guest_limit, u64 host_frame);
void ept_set_mem_type(ept_pte_t *p, u64 type);
