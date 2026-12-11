/* AEGIS-VMM linker script.
 *
 * Loads the kernel at physical 1 MiB with a 1:1 identity mapping for the first
 * 1 GiB (the boot assembly installs 2 MiB huge pages for that window), so every
 * symbol's VMA equals its host physical address. That lets the EPT map guest
 * physical memory straight onto kernel data (e.g. the guest payload blob).
 */

OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)

PHDRS {
    text PT_LOAD FLAGS(5);   /* R+X */
    data PT_LOAD FLAGS(6);   /* R+W */
}

SECTIONS {
    . = 0x00100000;

    .multiboot : ALIGN(8) {
        KEEP(*(.multiboot))
    } :text

    .text : ALIGN(0x1000) {
        *(.text .text.*)
    } :text

    .rodata : ALIGN(0x1000) {
        *(.rodata .rodata.*)
    } :text

    .data : ALIGN(0x1000) {
        __data_start = .;
        *(.data .data.*)
        __data_end = .;
    } :data

    .bss : ALIGN(0x1000) {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        . += 16K;                 /* 16 KiB kernel stack */
        __stack_top = .;
        __bss_end = .;
    } :data

    /* Flat guest payload blob (kept as a raw object; copied to guest phys). */
    . = ALIGN(0x1000);
    .guest : {
        __guest_start = .;
        *(.data._binary_guest_bin_start .guest_blob)  /* provided by guest-obj.o */
        KEEP(*(.data*))
        __guest_end = .;
    } :data

    /DISCARD/ : {
        *(.comment .note* .eh_frame*)
    }
}
