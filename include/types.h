#pragma once
/* types.h — freestanding fixed-width types, alignment and bitfield helpers. */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed char        i8;
typedef signed short       i16;
typedef signed int         i32;
typedef signed long long   i64;
typedef int                bool;

#define true  1
#define false 0

#define NULL ((void *)0)

#define ALIGN_UP(x, a) (((x) + ((a) - 1)) & ~((a) - 1))
#define ALIGN_DOWN(x, a) ((x) & ~((a) - 1))
#define PAGE_SIZE 0x1000u
#define PAGE_2MB  0x200000u

#define STATIC_ASSERT(c, name) typedef char _static_assert_##name[(c) ? 1 : -1]

/* Multiboot2 boot information tag helpers. */
#define MULTIBOOT2_MAGIC 0x36d76289u
#define MB2_TAG_END 0u
#define MB2_TAG_BASIC_MEMINFO 4u

struct mb2_tag {
    u32 type;
    u32 size;
};

/* Multiboot v1 boot information structure (the boot asm passes EBX). */
#define MULTIBOOT_INFO_MMAP_FLAG (1u << 6)  /* bit 6: memory map provided */

struct multiboot_info {
    u32 flags;
    u32 mem_lower;
    u32 mem_upper;
    u32 boot_device;
    u32 cmdline;
    u32 mods_count;
    u32 mods_addr;
    u32 syms1, syms2, syms3, syms4;
    u32 mmap_length;
    u32 mmap_addr;
    u32 drives_length;
    u32 drives_addr;
    u32 config_table;
    u32 boot_loader_name;
    u32 apm_table;
    u32 vbe_control_info;
    u32 vbe_mode_info;
    u16 vbe_mode;
    u16 vbe_interface_seg;
    u16 vbe_interface_off;
    u16 vbe_interface_len;
} __attribute__((packed));

/* One Multiboot memory-map entry; `type` 1 = available RAM. */
struct multiboot_mmap_entry {
    u32 size;          /* bytes (excluding size) */
    u64 addr;
    u64 len;
    u32 type;
} __attribute__((packed));
#define MULTIBOOT_MMAP_AVAILABLE 1u
