#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright The bb2droid Authors
# Builds q20-emmc-init as a static ARMv7 program with the clang and the static bionic of an Android build that has run,
# without starting the Android build system: build-static.sh <source tree> <out folder of that build> <result>
set -eu
T=$1 O=$2 R=$3
here=$(cd "$(dirname "$0")" && pwd)
V=android_arm_armv7-a-neon_krait
L=$O/soong/.intermediates/bionic/libc
P=$T/prebuilts/clang/host/linux-x86/clang-r416183b
C=$T/prebuilts/clang/host/linux-x86/clang-r416183b1
B=$T/bionic/libc
E=$(find "$L/crtend_android/$V" -name '*.o' | head -n 1)
for f in "$L/crtbegin_static/$V/crtbegin_static.o" "$L/libc/${V}_static/libc.a" "$E"; do [ -f "$f" ] || { echo "missing: $f" >&2; exit 1; }; done
w=$(mktemp -d)
trap 'rm -rf "$w"' EXIT
"$C/bin/clang" --target=armv7a-linux-androideabi30 -march=armv7-a -O2 -Wall -Wextra -Werror -fno-stack-protector -nostdinc \
	-isystem "$(echo "$C"/lib64/clang/*/include)" -isystem "$B/include" -isystem "$B/kernel/uapi/asm-arm" \
	-isystem "$B/kernel/uapi" -isystem "$B/kernel/android/uapi" -c "$here/q20-emmc-init.c" -o "$w/o"
"$C/bin/ld.lld" -static --gc-sections --fatal-warnings -o "$w/init" "$L/crtbegin_static/$V/crtbegin_static.o" "$w/o" --start-group \
	"$L/libc/${V}_static/libc.a" "$P/lib64/clang/12.0.5/lib/linux/libclang_rt.builtins-arm-android.a" \
	"$P/lib64/clang/12.0.5/lib/linux/arm/libunwind.a" --end-group "$E"
"$C/bin/llvm-strip" "$w/init"
cat "$w/init" > "$R"
chmod 755 "$R"
