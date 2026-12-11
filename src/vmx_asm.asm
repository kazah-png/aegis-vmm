; src/vmx_asm.asm
; Low-level VM-Exit stub (NASM). The processor switches to the host RIP on
; every VM-Exit; we push the guest GPRs into the struct guest_regs layout
; (r15@0 ... rax@112, matching include/vmm.h), call vmexit_dispatch(), pop, and
; VMRESUME. Guest RSP/RIP live in the VMCS and are not stored here.
;
; NOTE: the VMXON/VMCLEAR/VMPTRLD/VMLAUNCH/VMRESUME/VMREAD/VMWRITE primitives
; are implemented in src/vmx.c as inline assembly (the operand order there is
; easier to keep correct than in NASM).

BITS 64
section .text

global vmexit_stub
extern vmexit_dispatch

; ---------------------------------------------------------------------------
; vmexit_stub — called on every VM-Exit (host RIP). Preserves guest GPRs and
; hands a struct guest_regs* to C.
; push order is chosen so that r15 ends up at [rsp] == field 0.
; ---------------------------------------------------------------------------
vmexit_stub:
    push rax
    push rcx
    push rdx
    push rbx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov   rdi, rsp          ; &guest_regs
    call  vmexit_dispatch
    add   rsp, (15 * 8)     ; pop the 15 GPRs
    vmresume                ; back to the guest at (possibly advanced) RIP

section .note.GNU-stack noalloc noexec nowrite progbits
