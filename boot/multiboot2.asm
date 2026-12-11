; boot/multiboot2.asm
; AEGIS-VMM 64-bit boot: Multiboot2 header, early 32-bit stub, GDT64, PAE,
; 4-level identity map (2 MiB huge pages over the first 1 GiB), EFER.LME,
; long-mode switch, then jump to kmain (src/main.c).
;
; Assemble: nasm -f elf64

BITS 32
section .multiboot
align 8
mb2_header_start:
    dd 0xE85250D6                ; magic
    dd 0                         ; architecture: 32-bit (protected) i386
    dd mb2_header_end - mb2_header_start   ; header length
    dd -(0xE85250D6 + 0 + (mb2_header_end - mb2_header_start)) ; checksum
    ; informational request tag (type 1): want basic memory info (tag 4)
    dw 1
    dw 12
    dd 4
    .tag_end:
    dw 0
    dw 8
    dd 8
mb2_header_end:

section .text
bits 32

global _start
extern kmain

; ---------------------------------------------------------------------------
; Minimal flat GDT (stored in 32-bit space, far-jumped before long mode).
; ---------------------------------------------------------------------------
align 8
gdt_start:
    dq 0x0000000000000000            ; null
gdt_code32:
    dq 0x00CF9A000000FFFF            ; 32-bit code, base 0, 4K-gran
gdt_data:
    dq 0x00CF92000000FFFF            ; 32-bit data
gdt_code64:
    dq 0x00AF9A000000FFFF            ; 64-bit code (L=1)
gdt_data64:
    dq 0x00CF92000000FFFF            ; 64-bit data
gdt_end:
gdt_ptr:
    dw gdt_end - gdt_start - 1
    dd gdt_start

; ---------------------------------------------------------------------------
; Early page tables: PML4[0] -> PDPT[0] -> PD with 2 MiB huge pages mapping
; the first 1 GiB identity (PAE requires 32-byte alignment; we place them in
; .bss so we zero + set up at runtime).
; ---------------------------------------------------------------------------
section .bss
align 4096
pml4:
    resb 4096
pdpt:
    resb 4096
pd_low:
    resb 4096

section .text

_start:
    ; EAX has the Multiboot2 magic (0x36d76289) — save for kmain (EBX = info ptr).
    ; We keep EBX (boot info) and pass it as an argument to kmain.
    mov   edi, ebx                  ; arg0 = multiboot info pointer

    ; ---- build 64-bit page tables ----
    cld
    ; zero PML4, PDPT, PD
    lea   edi, [pml4]
    mov   ecx, (4096*3)/4
    xor   eax, eax
rep stosd

    ; PML4[0] -> PDPT (present|rw, bit1 = write, bit7 = PS not here; just PRESENT|WR)
    lea   eax, [pdpt]
    or    eax, 3
    mov   dword [pml4], eax
    ; PDPT[0] -> PD
    lea   eax, [pd_low]
    or    eax, 3
    mov   dword [pdpt], eax

    ; PD[0..511] -> 2 MiB huge pages covering 0..1 GiB
    lea   edi, [pd_low]
    mov   eax, 0x00000087           ; present|write|PS(1<<7) | 4K? no: 0x87 = P|RW|PS
    xor   ecx, ecx
.set_pt:
    mov   dword [edi + ecx*8], eax
    add   eax, 0x200000
    inc   ecx
    cmp   ecx, 512
    jne   .set_pt

    ; ---- enable PAE ----
    mov   eax, cr4
    or    eax, (1 << 5)             ; CR4.PAE
    mov   cr4, eax

    ; ---- load PML4 into CR3 ----
    lea   eax, [pml4]
    mov   cr3, eax

    ; ---- enable EFER.LME ----
    mov   ecx, 0xC0000080           ; MSR_EFER
    rdmsr
    or    eax, (1 << 8)             ; LME
    wrmsr

    ; ---- enable paging ----
    mov   eax, cr0
    or    eax, (1 << 31) | (1 << 0) ; PG | PE
    mov   cr0, eax

    ; ---- far jump into 64-bit code ----
    lgdt  [gdt_ptr]
    jmp   0x08:.long_mode           ; gdt_code64 selector = 0x08

BITS 64
.long_mode:
    mov   ax, 0x10                  ; gdt_data64
    mov   ds, ax
    mov   es, ax
    mov   fs, ax
    mov   gs, ax
    mov   ss, ax

    ; ---- 16 KiB stack (in .bss, set up by linker) ----
    mov   rsp, __stack_top

    ; kmain(void *mbi /* in edi already */)
    call  kmain
.halt:
    cli
    hlt
    jmp   .halt

section .note.GNU-stack noalloc noexec nowrite progbits
