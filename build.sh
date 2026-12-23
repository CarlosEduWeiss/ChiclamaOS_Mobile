#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
for tool in arm-none-eabi-gcc arm-none-eabi-objcopy arm-none-eabi-nm arm-none-eabi-size cc make; do
    command -v "$tool" >/dev/null || { echo "Missing: $tool"; exit 1; }
done
if [[ ! -f /usr/include/libusb-1.0/libusb.h ]]; then
    echo "Install libusb-1.0-0-dev before building the USB host."
    exit 1
fi
rm -f .build-ok chiclama
./test.sh
pwm="${CHICLAMA_PWM_THRESHOLD:-620}"
case "$pwm" in 520|620) ;; *) echo "Use PWM threshold 520 or 620."; exit 1;; esac
flags="-DCHICLAMA_PWM_THRESHOLD=$pwm -Oz -fno-jump-tables -fno-tree-loop-distribute-patterns -fno-unwind-tables -fno-asynchronous-unwind-tables"
compiled=0
for profile in full compact lean clock; do
    extra=""
    case "$profile" in
        compact) extra="-DCHICLAMA_COMPACT";;
        lean) extra="-DCHICLAMA_COMPACT -DCHICLAMA_LEAN";;
        clock) extra="-DCHICLAMA_COMPACT -DCHICLAMA_LEAN -DCHICLAMA_NO_SHA";;
    esac
    echo "=== Building $profile profile (PWM $pwm) ==="
    make clean
    if make all TOOLCHAIN=arm-none-eabi EXTRA_CFLAGS="$flags $extra" 2>&1 | tee "build-$profile.log"; then
        compiled=1
        cp obj/payload.map "build-$profile.map"
        break
    fi
    if [[ -f obj/payload.map ]]; then
        cp obj/payload.map "build-$profile.map"
        grep -E '(__image_(start|end)[[:space:]]*=)' "build-$profile.map" || true
    fi
    if ! grep -q "image overflow" "build-$profile.log"; then
        echo "Build failed: send build-$profile.log; do not load a payload."
        exit 1
    fi
    echo "8 KiB limit reached; trying a smaller profile if available."
done
if (( ! compiled )); then
    echo "All profiles exceed the 8 KiB limit. Send build-clock.log and build-clock.map. Do not load a payload."
    exit 1
fi
arm-none-eabi-size obj/payload.elf
end=$(arm-none-eabi-nm obj/payload.elf | awk '$3=="__image_end"{print $1}')
[[ "$end" =~ ^[0-9a-fA-F]+$ ]]
(( 16#$end >= 0x70008000 && 16#$end <= 0x7000a000 ))
(( $(stat -c %s payload.bin) > 0 && $(stat -c %s payload.bin) <= 8192 ))
cc -O2 -Wall -DUSE_LIBUSB=1 -o chiclama host.c -lusb-1.0
sha256sum payload.bin
printf '%s\n' "$profile" > .build-ok
echo "ChiclamaOS Mobile 0.18 build OK ($profile profile). No device or flash accessed."
printf 'RAM occupied: %d / 8192 bytes\n' "$((16#$end-0x70008000))"
