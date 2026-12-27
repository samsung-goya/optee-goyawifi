#!/usr/bin/env bash
# Pack shim, OP-TEE, kernel and device trees into a boot.img for the SM-T110.
#   mkbootimg.sh KERNEL_BUILD_DIR RAMDISK [OUTPUT]
# MODE=tee (default) boots through OP-TEE. MODE=dev adds a watchdog, and falls
# back to booting without OP-TEE if the previous boot was not marked good.
set -euo pipefail
[ $# -ge 2 ] || { sed -n '2,5s/^# //p' "$0" >&2; exit 1; }
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
KOUT="$1"
RAMDISK="$2"
OUT="$HERE/out"
BOOTIMG="${3:-$OUT/boot-optee.img}"
MODE="${MODE:-tee}"
CROSS="${CROSS_COMPILE:-arm-linux-gnu-}"
DTS="$KOUT/arch/arm/boot/dts/marvell"
mkdir -p "$OUT"

"${CROSS}gcc" -Os -marm -march=armv7-a -mfloat-abi=soft -ffreestanding -fno-pic \
	-fno-stack-protector -fno-builtin -fno-tree-loop-distribute-patterns \
	-mno-unaligned-access -Wall -Wextra -Werror -nostdlib \
	-Wl,--build-id=none,-z,noexecstack,-T,"$HERE/shim/shim.lds" \
	-o "$OUT/shim.elf" "$HERE/shim/start.S" "$HERE/shim/shim.c"
"${CROSS}objcopy" -O binary "$OUT/shim.elf" "$OUT/shim.bin"

python3 - "$MODE" "$OUT/shim.bin" "$OUT/optee/core/tee-raw.bin" \
	"$KOUT/arch/arm/boot/zImage" "$DTS/pxa986-samsung-goyawifi-optee.dtb" \
	"$DTS/pxa986-samsung-goyawifi.dtb" "$OUT/kernel.bin" <<'PY'
import struct, sys
mode, shim, tee, zimage, tdtb, pdtb, out = sys.argv[1:]
rd = lambda p: open(p, 'rb').read()
pad = lambda b, n: b + b'\0' * (-len(b) % n)
flags = {'tee': 1, 'dev': 3}[mode]
z, dtb, plain = rd(zimage), rd(tdtb), rd(pdtb)
assert len(z) % 4 == 0 and struct.unpack_from('<I', z, 0x2c)[0] == len(z), 'zImage size'
teeb = pad(rd(tee), 4)
size = (max(len(dtb), len(plain)) + 3) & ~3
dtb, plain = (d.ljust(size, b'\0') for d in (dtb, plain))
img = pad(rd(shim), 4096)
tee_off = len(img); img = pad(img + teeb, 4096)
k_off = len(img); img += z
d_off = len(img); img += dtb
a_off = len(img); img += plain
img = bytearray(img)
struct.pack_into('<I', img, 0x2c, len(img))
struct.pack_into('<8I', img, 0x30, flags, tee_off, len(teeb), 0x16800000,
                 k_off, d_off, a_off, size)
open(out, 'wb').write(img)
PY

mkbootimg --kernel "$OUT/kernel.bin" --ramdisk "$RAMDISK" \
	--base 0x10000000 --kernel_offset 0x00008000 \
	--ramdisk_offset 0x01000000 --second_offset 0x00f00000 \
	--tags_offset 0x00000100 --pagesize 2048 -o "$BOOTIMG"
size=$(stat -c%s "$BOOTIMG")
[ "$size" -le $((16 << 20)) ] || { echo "ERROR: $BOOTIMG exceeds the 16 MiB partition" >&2; exit 1; }
echo "Built $BOOTIMG ($size bytes)"
