#!/usr/bin/env bash
# build-local.sh — build AEGIS-VMM on a machine without a GNU cross/gcc toolchain
# (e.g. Windows + LLVM + NASM). Uses clang --target=x86_64-elf + ld.lld + nasm.
#
# Requires:
#   nasm        (on PATH or set NASM=...)
#   clang/lld   (on PATH or set CLANG=..., LD=...)
#   llvm-objcopy
#
# Usage:  bash scripts/build-local.sh
# Output: build-local/aegis-vmm.elf  (Multiboot2 ELF64 kernel)
set -euo pipefail
cd "$(dirname "$0")/.."

NASM=${NASM:-$(command -v nasm || echo nasm)}
CLANG=${CLANG:-$(command -v clang || echo clang)}
LD=${LD:-$(command -v ld.lld || echo ld.lld)}
OBJCOPY=${OBJCOPY:-$(command -v llvm-objcopy || echo llvm-objcopy)}
OUT=build-local
INC=-Iinclude
CFLAGS="--target=x86_64-elf -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-asynchronous-unwind-tables -mno-red-zone -mgeneral-regs-only -mno-sse \
  -mno-mmx -nostdlib -m64 $INC -O2 -Wall -Wextra -Werror"

rm -rf "$OUT"; mkdir -p "$OUT"

echo "== nasm (boot + vmx stub) =="
"$NASM" -f elf64 boot/multiboot2.asm -o "$OUT/multiboot.o"
"$NASM" -f elf64 src/vmx_asm.asm   -o "$OUT/vmx_asm.o"

echo "== guest payload -> .guest_blob =="
"$NASM" -f bin guest/payload.asm -o "$OUT/guest.bin"
"$OBJCOPY" -I binary -O elf64-x86-64 \
  --rename-section .data=.guest_blob,alloc,load,readonly,data \
  "$OUT/guest.bin" "$OUT/guest.o"

echo "== clang (C sources) =="
for c in main serial cpu vmx mm vmexit; do
  "$CLANG" $CFLAGS -c "src/$c.c" -o "$OUT/$c.o"
done

echo "== ld.lld =="
"$LD" -nostdlib -static -T linker.ld -o "$OUT/aegis-vmm.elf" \
  "$OUT/multiboot.o" "$OUT/vmx_asm.o" "$OUT/guest.o" \
  "$OUT/main.o" "$OUT/serial.o" "$OUT/cpu.o" "$OUT/vmx.o" "$OUT/mm.o" "$OUT/vmexit.o"

echo "[+] built $OUT/aegis-vmm.elf ($(stat -c%s "$OUT/aegis-vmm.elf" 2>/dev/null || wc -c < "$OUT/aegis-vmm.elf") bytes)"
