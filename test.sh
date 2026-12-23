#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cc -std=c99 -Wall -Wextra -Werror test_ui.c -o "$T/test"
"$T/test"
cc -std=c99 -Wall -Wextra -Werror test_clock.c -o "$T/clock"
"$T/clock"
for profile in full compact lean clock; do
    flags=()
    case "$profile" in
        compact) flags=(-DCHICLAMA_COMPACT);;
        lean) flags=(-DCHICLAMA_COMPACT -DCHICLAMA_LEAN);;
        clock) flags=(-DCHICLAMA_COMPACT -DCHICLAMA_LEAN -DCHICLAMA_NO_SHA);;
    esac
    cc -std=c99 -ffreestanding -fsyntax-only \
       -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
       "${flags[@]}" entry.c
    echo "PASS: C syntax $profile"
    cc -std=c99 -O2 -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast "${flags[@]}" test_crypto.c -o "$T/crypto"
    "$T/crypto"
done
cc -std=c99 -DUSE_LIBUSB=0 -O2 host.c -o "$T/host-serial-test"
echo 'PASS: host shared code and serial fallback build (no device accessed)'
