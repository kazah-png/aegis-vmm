#pragma once
/* cpu.h — control-register / MSR / CPUID access and GDT/IDT/TSS descriptors. */

#include "types.h"

/* Control registers */
static inline u64 read_cr0(void) { u64 v; __asm__ volatile("mov %%cr0, %0" : "=r"(v)); return v; }
static inline u64 read_cr2(void) { u64 v; __asm__ volatile("mov %%cr2, %0" : "=r"(v)); return v; }
static inline u64 read_cr3(void) { u64 v; __asm__ volatile("mov %%cr3, %0" : "=r"(v)); return v; }
static inline u64 read_cr4(void) { u64 v; __asm__ volatile("mov %%cr4, %0" : "=r"(v)); return v; }
static inline void write_cr0(u64 v) { __asm__ volatile("mov %0, %%cr0" : : "r"(v) : "memory"); }
static inline void write_cr3(u64 v) { __asm__ volatile("mov %0, %%cr3" : : "r"(v) : "memory"); }
static inline void write_cr4(u64 v) { __asm__ volatile("mov %0, %%cr4" : : "r"(v) : "memory"); }

/* MSRs */
static inline u64 rdmsr(u32 msr) {
    u32 lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((u64)hi << 32) | lo;
}
static inline void wrmsr(u32 msr, u64 v) {
    u32 lo = (u32)v, hi = (u32)(v >> 32);
    __asm__ volatile("wrmsr" : : "a"(lo), "d"(hi), "c"(msr) : "memory");
}

/* CPUID */
struct cpuid_result { u32 eax, ebx, ecx, edx; };
static inline struct cpuid_result cpuid(u32 leaf) {
    struct cpuid_result r;
    __asm__ volatile("cpuid"
                     : "=a"(r.eax), "=b"(r.ebx), "=c"(r.ecx), "=d"(r.edx)
                     : "a"(leaf));
    return r;
}

static inline void cpu_pause(void) { __asm__ volatile("pause"); }
static inline void hlt(void) { __asm__ volatile("hlt"); }
static inline void cli(void) { __asm__ volatile("cli"); }
static inline void sti(void) { __asm__ volatile("sti"); }
static inline void lgdt(void *p) { __asm__ volatile("lgdt %0" : : "m"(*(u16 *)p)); }
static inline void lidt(void *p) { __asm__ volatile("lidt %0" : : "m"(*(u16 *)p)); }

/* Descriptor entry types */
struct gdt_entry {
    u16 limit_low;
    u16 base_low;
    u8  base_mid;
    u8  access;
    u8  granularity;
    u8  base_high;
} __attribute__((packed));

struct gdtr {
    u16 limit;
    u64 base;
} __attribute__((packed));

struct idt_entry {
    u16 off_low;
    u16 sel;
    u8  ist;
    u8  flags;
    u16 off_mid;
    u32 off_high;
    u32 zero;
} __attribute__((packed));

struct idtr {
    u16 limit;
    u64 base;
} __attribute__((packed));

static inline u64 sgdt_base(void) { struct gdtr g; __asm__ volatile("sgdt %0" : "=m"(g)); return g.base; }
static inline u64 sidt_base(void) { struct idtr d; __asm__ volatile("sidt %0" : "=m"(d)); return d.base; }

void cpu_check_vmx(void);
void cpu_fixed_cr_adjust(void);
void cpu_lock_feature_control(void);
bool cpu_vmx_available(void);
