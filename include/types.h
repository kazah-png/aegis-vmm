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

struct multiboot_info {
    u32 total_size;
    u32 reserved;
    /* tags follow; parse by walking (size, 8-aligned). */
};
