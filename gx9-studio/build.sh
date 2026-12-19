#!/bin/sh
set -eu

ROOT="$(cd "$(dirname "$0")" && pwd)"
TC_BIN="$(echo "$ROOT"/toolchain/arm-gnu-toolchain-*/bin)"
CC="$TC_BIN/arm-none-eabi-gcc"
OBJCOPY="$TC_BIN/arm-none-eabi-objcopy"
OBJDUMP="$TC_BIN/arm-none-eabi-objdump"
NM="$TC_BIN/arm-none-eabi-nm"
SIZE="$TC_BIN/arm-none-eabi-size"

mkdir -p "$ROOT/out"

CFLAGS_BASE="-mcpu=cortex-a7 -mthumb -mfloat-abi=soft -ffreestanding -nostdlib -fno-builtin -fno-common -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-function -I$ROOT/sdk -I$ROOT/src"
if [ "${GX9_EXPERIMENT:-0}" = 1 ]; then
    CFLAGS_BASE="$CFLAGS_BASE -DGX9_EXPERIMENT"
fi
CFLAGS_SZ="$CFLAGS_BASE -Oz"
CFLAGS_HOT="$CFLAGS_BASE -O2"
LDFLAGS="-T $ROOT/src/novax9_ldr.ld -nostdlib -Wl,--gc-sections -Wl,-Map=$ROOT/out/GX9LDR.map"

echo "[1/3] Compiling NOVAX9-Port v15.2 Live HUD for DC-GX9 v1.5..."
"$CC" $CFLAGS_HOT -c "$ROOT/src/gx9_grain.c" -o "$ROOT/out/gx9_grain.o"
"$CC" $CFLAGS_SZ -c "$ROOT/src/gx9_post.c"  -o "$ROOT/out/gx9_post.o"
"$CC" $CFLAGS_SZ -c "$ROOT/src/gx9_hud.c"   -o "$ROOT/out/gx9_hud.o"
"$CC" $CFLAGS_SZ $LDFLAGS \
    "$ROOT/src/novax9_entry.S" \
    "$ROOT/src/gx9_tramp.S" \
    "$ROOT/src/gx9_ldr.c" \
    "$ROOT/src/gx9_isp.c" \
    "$ROOT/src/gx9_cube.c" \
    "$ROOT/src/gx9_grade.c" \
    "$ROOT/src/gx9_ui.c" \
    "$ROOT/out/gx9_hud.o" \
    "$ROOT/out/gx9_grain.o" \
    "$ROOT/out/gx9_post.o" \
    -lgcc \
    -o "$ROOT/out/GX9LDR.elf"

echo "[2/3] Generating flat binary out/GX9LDR.BIN..."
"$OBJCOPY" -O binary "$ROOT/out/GX9LDR.elf" "$ROOT/out/GX9LDR.BIN"
"$SIZE" "$ROOT/out/GX9LDR.elf"
"$NM" -n "$ROOT/out/GX9LDR.elf" > "$ROOT/out/GX9LDR.sym"
"$OBJDUMP" -d "$ROOT/out/GX9LDR.elf" > "$ROOT/out/GX9LDR.dis"

echo "[3/3] Running strict GXLD header / memory / zero-FPU safety verification..."
python3 "$ROOT/tools/verify_gxld.py" "$ROOT/out/GX9LDR.BIN" "$ROOT/out/GX9LDR.sym" "$ROOT/out/GX9LDR.dis"
