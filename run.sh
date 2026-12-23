#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
[[ -s .build-ok && -x chiclama && -f payload.bin ]] || { echo "Run ./build.sh first."; exit 1; }
args=()
case "${1:-gui}" in
    gui) args=(gui);;
    shell) ;;
    *) echo 'Usage: ./run.sh [gui|shell]'; exit 1;;
esac
echo "Desligue/desconecte o Gradiente. Reconecte quando aparecer Waiting for connection."
exec sudo ./chiclama connect simple_da "$PWD/payload.bin" 0x70008000 chiclama "${args[@]}"
