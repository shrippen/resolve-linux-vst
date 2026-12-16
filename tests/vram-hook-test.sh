#!/usr/bin/env bash
# Test der VRAM-Reserve als vorgeladene Bibliothek, mit nachgebauter libcudart.so.12, ohne Karte
# und ohne Resolve. Baut selbst (g++ oder $CXX), braucht build/libresolve-linux-vst-vram.so.
set -euo pipefail
cd "$(dirname "$0")/.."

lib=$PWD/build/libresolve-linux-vst-vram.so
work=$(mktemp -d -p build)
trap 'rm -rf "$work"' EXIT
fail=0

cxx=${CXX:-g++}
"$cxx" -shared -fPIC -fvisibility=hidden -Wl,-soname,libcudart.so.12 -Wl,--version-script=tests/fake-cudart.map \
    -o "$work/libcudart.so.12" tests/fake-cudart.cpp
"$cxx" -o "$work/resolve" tests/vram-hook-test.cpp -ldl

# Hält die Reserve wie klecks-key: gesperrt, solange der Befehl läuft.
mkdir -p "$work/run/klecks-key"
reserve=$work/run/klecks-key/reserve
echo "1 4000 FFFF:FF:1F.0" >"$reserve"

expect() { # Beschreibung, erwartet, Pausen vor den Versuchen…
    local what=$1 want=$2 got
    shift 2
    got=$(XDG_RUNTIME_DIR=$work/run RESOLVE_LINUX_VST_LOG=$work/log LD_PRELOAD=$lib \
        timeout 10 "${lock[@]}" "$work/resolve" "$work/libcudart.so.12" "$@" || echo "Ende mit $?")
    if [[ $got == "$want" ]]; then
        echo "vram-hook-test: $what: ok"
        return
    fi
    echo "vram-hook-test: $what: $got statt $want: FEHLER" >&2
    fail=1
}

lock=(env)
expect "Reserve ohne Sperre gilt nicht" 000 0 300 300
lock=(flock "$reserve")
expect "nach einer Absage bekommt der Aufrufer den Speicher" 20 0 0
expect "auch wenn er sich Zeit lässt" 2020 0 300 300 300
exit "$fail"
