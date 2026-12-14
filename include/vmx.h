#pragma once
/* vmx.h — Intel SDM Vol. 3C VMCS encodings, VM-Exit reasons, MSRs, VMX asm.
 * All constants follow the Intel 64 and IA-32 SDM (VMX field indexes §24.2). */

#include "types.h"

/* ---- VMX-related MSRs ---- */
#define IA32_FEATURE_CONTROL    0x00000003Au
#define   FEATURE_CTL_LOCK      (1u << 0)
#define   FEATURE_CTL_VMX_OUTSIDE_SMX (1u << 2)

#define IA32_VMX_BASIC           0x00000480u
#define IA32_VMX_PINBASED_CTLS   0x00000481u
#define IA32_VMX_PROCBASED_CTLS  0x00000482u
#define IA32_VMX_EXIT_CTLS       0x00000483u
#define IA32_VMX_ENTRY_CTLS      0x00000484u
#define IA32_VMX_MISC            0x00000485u
#define IA32_VMX_CR0_FIXED0      0x00000486u
#define IA32_VMX_CR0_FIXED1      0x00000487u
#define IA32_VMX_CR4_FIXED0      0x00000488u
#define IA32_VMX_CR4_FIXED1      0x00000489u
#define IA32_VMX_VMCS_ENUM       0x0000048Au
#define IA32_VMX_PROCBASED_CTLS2 0x0000048Bu
#define IA32_VMX_EPT_VPID_CAP    0x0000048Cu
#define IA32_VMX_TRUE_PINBASED_CTLS  0x0000048Du
#define IA32_VMX_TRUE_PROCBASED_CTLS 0x0000048Eu
#define IA32_VMX_TRUE_EXIT_CTLS  0x0000048Fu
#define IA32_VMX_TRUE_ENTRY_CTLS 0x00000490u

/* Capability MSR bit layout: low 32 = allowed-0 (clear) set, high 32 = allowed-1. */
#define ALLOWED0(x) ((u32)(x))
#define ALLOWED1(x) ((u32)((x) >> 32))

/* ---- VMCS revision / VMXON region header (bit 0 of basic: true-ctl support, bit 30:0 rev) ---- */
#define VMCS_REVISION(basic) ((u32)(basic) & 0x7FFFFFFFu)

/* ---- VMCS field encodings ---- */
enum vmcs_field {
    /* 16-bit guest */
    GUEST_ES_SELECTOR = 0x0800, GUEST_CS_SELECTOR = 0x0802,
    GUEST_SS_SELECTOR = 0x0804, GUEST_DS_SELECTOR = 0x0806,
    GUEST_FS_SELECTOR = 0x0808, GUEST_GS_SELECTOR = 0x080A,
    GUEST_LDTR_SELECTOR = 0x080C, GUEST_TR_SELECTOR = 0x080E,

    /* 64-bit (EPTP, msr bitmaps) */
    IO_BITMAP_A = 0x2000, IO_BITMAP_B = 0x2002, MSR_BITMAP = 0x2004,
    VM_EXIT_MSR_STORE_ADDR = 0x2006, VM_EXIT_MSR_LOAD_ADDR = 0x2008,
    VM_ENTRY_MSR_LOAD_ADDR = 0x200A, EXEC_VMCS_PTR = 0x200C,
    TSC_OFFSET = 0x2010, VIRTUAL_APIC_PAGE = 0x2012, APIC_ACCESS_ADDR = 0x2014,
    EOI_EXIT_BITMAP = 0x2016, EPT_POINTER = 0x201A,

    /* 32-bit controls */
    PIN_BASED_VM_EXEC_CONTROL = 0x4000,
    CPU_BASED_VM_EXEC_CONTROL = 0x4002,
    VM_EXIT_MSR_STORE_COUNT = 0x4004, VM_EXIT_MSR_LOAD_COUNT = 0x4006,
    VM_EXIT_CONTROLS = 0x400C,
    VM_ENTRY_MSR_LOAD_COUNT = 0x4014, VM_ENTRY_CONTROLS = 0x4012,
    VM_ENTRY_INTR_INFO_FIELD = 0x4016, VM_ENTRY_EXC_ERROR_CODE = 0x4018,
    VM_ENTRY_INSTR_LEN = 0x401A,
    IDT_VECTORING_INFO = 0x4008, IDT_VECTORING_ERROR_CODE = 0x400A,
    CPU_BASED_VM_EXEC_CONTROL2 = 0x401E,

    /* 32-bit read-only / data */
    VM_INSTRUCTION_ERROR = 0x4400, VM_EXIT_REASON = 0x4402,
    VM_EXIT_INTR_INFO = 0x4404, VM_EXIT_INTR_ERRCODE = 0x4406,
    VM_EXIT_INSTR_LEN = 0x440C,
    VMX_ABORT_REASON = 0x4408,

    /* 64-bit exit data */
    GUEST_PHYSICAL_ADDRESS = 0x2400,

    /* natural-width guest/host state */
    CR0_GUEST_HOST_MASK = 0x6000, CR4_GUEST_HOST_MASK = 0x6002,
    GUEST_LINEAR_ADDRESS = 0x640A,
    EXIT_QUALIFICATION = 0x6400,
    GUEST_CR3 = 0x6800, GUEST_CR4 = 0x6802,
    GUEST_RSP = 0x681C, GUEST_RIP = 0x681E, GUEST_RFLAGS = 0x6820,
    GUEST_ES_BASE = 0x6804, GUEST_CS_BASE = 0x6808, GUEST_SS_BASE = 0x680C,
    GUEST_DS_BASE = 0x6810, GUEST_FS_BASE = 0x6814, GUEST_GS_BASE = 0x6818,
    GUEST_LDTR_BASE = 0x681C, GUEST_TR_BASE = 0x6820,
    GUEST_GDTR_BASE = 0x6824, GUEST_IDTR_BASE = 0x6828,
    GUEST_DR7 = 0x682C, GUEST_SYSENTER_ESP = 0x682C,
    GUEST_SYSENTER_EIP = 0x682E, GUEST_SYSENTER_CS = 0x682A,
    HOST_CR0 = 0x6C00, HOST_CR3 = 0x6C02, HOST_CR4 = 0x6C04,
    HOST_FS_BASE = 0x6C06, HOST_GS_BASE = 0x6C08, HOST_TR_BASE = 0x6C0A,
    HOST_GDTR_BASE = 0x6C0C, HOST_IDTR_BASE = 0x6C0E,
    HOST_SYSENTER_ESP = 0x6C10, HOST_SYSENTER_EIP = 0x6C12,
    HOST_RSP = 0x6C14, HOST_RIP = 0x6C16,
};

/* ---- VM-Exit reasons ---- */
enum exit_reason {
    EXIT_REASON_EXCEPTION = 0,
    EXIT_REASON_EXTERNAL_INT = 1,
    EXIT_REASON_CPUID = 10,
    EXIT_REASON_HLT = 12,
    EXIT_REASON_VMCALL = 18,
    EXIT_REASON_IO = 30,
    EXIT_REASON_MSR_READ = 31,
    EXIT_REASON_MSR_WRITE = 32,
    EXIT_REASON_EPT_VIOLATION = 48,
};

/* ---- Processor-based (primary) control bits ---- */
#define CPU_BASED_HLT_EXITING            (1u << 7)
#define CPU_BASED_CR3_LOAD_EXITING       (1u << 15)
#define CPU_BASED_CR3_STORE_EXITING      (1u << 16)
#define CPU_BASED_CR8_LOAD_EXITING       (1u << 19)
#define CPU_BASED_CR8_STORE_EXITING      (1u << 20)
#define CPU_BASED_USE_MSR_BITMAPS        (1u << 28)
#define CPU_BASED_USE_IO_BITMAPS          (1u << 25)
#define CPU_BASED_CPUID_EXITING          (1u << 10)
#define CPU_BASED_ACTIVATE_SECONDARY     (1u << 31)

/* ---- Secondary (procbased2) control bits ---- */
#define SECONDARY_ENABLE_EPT             (1u << 1)
#define SECONDARY_ENABLE_UNRESTRICTED_GUEST (1u << 7)

/* ---- Pin / Exit / Entry control bits ---- */
#define PIN_EXT_INT_EXIT                 (1u << 0)
#define EXIT_HOST_ADDR_SPACE             (1u << 9)

/* ---- VMX assembly entry points (src/vmx_asm.asm) ---- */
int  vmxon(u64 vmxon_phys);
void vmxoff(void);
int  vmclear(u64 vmcs_phys);
int  vmptrld(u64 vmcs_phys);
u64  vmread(u32 field);
void vmwrite(u32 field, u64 value);
int  vmlaunch(void);
int  vmresume(void);
void vmexit_stub(void);      /* see src/vmexit.c */

/* ---- vmexit.c ---- */
struct guest_regs;             /* defined in vmm.h */
void vmexit_dispatch(struct guest_regs *regs);
