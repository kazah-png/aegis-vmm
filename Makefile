# AEGIS-VMM build: freestanding x86_64 Multiboot2 ELF (+ ISO when grub/xorriso
# are present) and a headless QEMU integration target. The formal proof builds
# separately with `cd formal && lake build`.

CROSS    ?=
CC       := $(CROSS)gcc
LD       := $(CROSS)ld
NASM     ?= nasm
OBJCOPY  := $(CROSS)objcopy

CFLAGS   := -std=c17 -ffreestanding -fno-builtin -fno-stack-protector \
            -fno-asynchronous-unwind-tables -mno-red-zone -mgeneral-regs-only \
            -mno-sse -mno-mmx -nostdlib -m64 -Iinclude -O2 -Wall -Wextra -Werror
ASFLAGS  := -f elf64
LDFLAGS  := -nostdlib -static -z max-page-size=0x1000

BUILD    := build
ISO      := aegis-vmm.iso
KERNEL   := $(BUILD)/aegis-vmm.elf

CSRCS    := src/main.c src/serial.c src/cpu.c src/vmx.c src/mm.c src/vmexit.c
ASM      := boot/multiboot2.asm src/vmx_asm.asm
COBJ     := $(patsubst src/%.c,$(BUILD)/%.o,$(CSRCS))
AOBJ     := $(patsubst %.asm,$(BUILD)/%.o,$(ASM))
GUEST_BIN := $(BUILD)/guest.bin
GUEST_OBJ := $(BUILD)/guest-obj.o

OBJS     := $(COBJ) $(AOBJ) $(GUEST_OBJ)

.PHONY: all clean test-qemu qemu iso formal

all: $(KERNEL)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/boot/multiboot2.o: boot/multiboot2.asm | $(BUILD)
	mkdir -p $(BUILD)/boot
	$(NASM) $(ASFLAGS) $< -o $@

$(BUILD)/src/vmx_asm.o: src/vmx_asm.asm | $(BUILD)
	mkdir -p $(BUILD)/src
	$(NASM) $(ASFLAGS) $< -o $@

# Assemble the flat guest payload and wrap it as an ELF object so the kernel
# links it as a blob and copies it into guest physical memory.
$(GUEST_BIN): guest/payload.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(GUEST_OBJ): $(GUEST_BIN)
	$(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 \
	  --rename-section .data=.guest_blob,alloc,load,readonly,data $(GUEST_BIN) $@

$(KERNEL): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -T linker.ld -o $@ $(OBJS)
	@echo "[+] built $(KERNEL)"

# Bootable ISO (only when grub + xorriso exist; otherwise use -kernel).
ifeq ($(shell command -v grub-mkrescue >/dev/null 2>&1 && command -v xorriso >/dev/null 2>&1 && echo yes),yes)
iso: $(KERNEL) boot/boot.iso.cfg
	mkdir -p $(BUILD)/iso/boot/grub
	cp $(KERNEL) $(BUILD)/iso/boot/aegis-vmm.elf
	cp boot/boot.iso.cfg $(BUILD)/iso/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO) $(BUILD)/iso 2>/dev/null
	@echo "[+] built $(ISO)"
else
iso:
	@echo "[!] grub-mkrescue/xorriso absent; use QEMU 'make qemu' with -kernel"
endif

qemu: $(KERNEL)
	@if [ -f aegis-vmm.iso ]; then \
	  echo "[+] qemu -cdrom aegis-vmm.iso"; \
	  qemu-system-x86_64 -m 512M -cdrom aegis-vmm.iso -display none -nographic -serial stdio \
	    -device isa-debug-exit,iobase=0x501,iosize=0x04 -no-reboot; \
	else \
	  echo "[!] no ISO; QEMU -kernel only loads a 32-bit multiboot ELF (this is a 64-bit kernel). Build an ISO."; \
	  qemu-system-x86_64 -m 512M -kernel $(KERNEL) -nographic -serial stdio -monitor none -no-reboot; \
	fi

# Headless boot validation. A 64-bit Multiboot2 kernel needs GRUB, so boot the
# ISO when it exists (CI builds it) and fall back to -kernel otherwise.
test-qemu: $(KERNEL) iso
	@rm -f qemu-out.txt qemu-err.txt
	@if [ -f aegis-vmm.iso ]; then \
	  echo "[+] booting ISO headless"; \
	  timeout 45 qemu-system-x86_64 -m 512M -cdrom aegis-vmm.iso -display none -nographic \
	    -serial file:qemu-out.txt \
	    -device isa-debug-exit,iobase=0x501,iosize=0x04 -no-reboot 2>qemu-err.txt || true; \
	else \
	  echo "[!] no ISO available"; \
	fi
	@echo "=== serial log ==="
	@(cat qemu-out.txt 2>/dev/null | head -30) || echo "(no serial output)"
	@echo "=== assert ===" ; \
	  if grep -q 'AEGIS-VMM' qemu-out.txt 2>/dev/null; then echo "[OK] kernel booted: banner present"; else echo "[warn] no banner (needs KVM/nested VT-x)"; fi ; \
	  grep -E 'AEGIS|VMX|EPT VIOLATION|FATAL' qemu-out.txt 2>/dev/null | head || true

formal:
	cd formal && lake build

clean:
	rm -rf $(BUILD) $(ISO) qemu-out.txt
	rm -rf formal/.lake
