; guest/payload.asm — bare-metal guest payload, assembled as a flat binary and
; copied into EPT guest physical memory at GPA 0x00000000 (the hypervisor maps
; the guest window [0, 2 MiB) onto this blob). Runs in 64-bit mode.
;
; It (1) probes a hypervisor signature on CPUID leaf 0x40000000, (2) writes a
; boot banner to COM1 (0x3F8) — which in this demo passes straight through to
; the real UART, and (3) performs an intentional out-of-bounds load from
; GPA 0x00500000 to force a hardware EPT Violation (exit reason 48).

BITS 64
org 0

section .text
global _start
_start:
    ; ---- (1) hypervisor signature probe ----
    mov   eax, 0x40000000
    cpuid                        ; VM-Exit(10) -> VMM returns "AEGIS-VMM\0\0\0" in ebx:ecx:edx
    ; ---- (2) boot banner to COM1 ----
    lea   rsi, [msg_boot]
.print:
    lodsb
    test  al, al
    jz    .done
    mov   dx, 0x3F8
    out   dx, al                 ; pass-through to physical UART
    jmp   .print
.done:
    ; ---- (2b) MSR read/write (intercepted by the msr-bitmap; exits 31/32) ----
    mov   ecx, 0x10
    rdmsr                  ; read TSC -> edx:eax
    mov   ecx, 0x277       ; IA32_PAT
    mov   eax, 0x12345678
    xor   edx, edx
    wrmsr
    ; ---- (3) out-of-bounds load: 0x00500000 is OUTSIDE [0, 0x200000) ----
    mov   rax, qword [0x00500000]   ; triggers EPT Violation (exit 48)
    ; should never reach here if the hypervisor quarantines correctly:
    hlt

section .rodata
msg_boot:
    db "AEGIS-VMM guest: hypervisor leaf OK; now triggering OOB load", 13, 10, 0
