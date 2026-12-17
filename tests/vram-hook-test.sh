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
# Wie Resolve mit CUDA verbunden, mit einem veränderten Aufruf, und ohne CUDA: Dann lädt sie
# erst ein Plugin.
mkdir "$work/late" "$work/changed" "$work/pie"
"$cxx" -pie -fPIE -fcf-protection=none -o "$work/pie/resolve" tests/vram-hook-test.cpp "$work/libcudart.so.12" -Wl,-rpath,"$PWD/$work" -ldl -pthread
"$cxx" -no-pie -fcf-protection=none -DCHANGED -o "$work/changed/resolve" tests/vram-hook-test.cpp "$work/libcudart.so.12" -Wl,-rpath,"$PWD/$work" -ldl -pthread
"$cxx" -no-pie -fcf-protection=none -o "$work/resolve" tests/vram-hook-test.cpp "$work/libcudart.so.12" -Wl,-rpath,"$PWD/$work" -ldl -pthread
"$cxx" -no-pie -fcf-protection=none -Wl,--unresolved-symbols=ignore-all -o "$work/late/resolve" tests/vram-hook-test.cpp -ldl -pthread

# Hält die Reserve wie klecks-key: gesperrt, solange der Befehl läuft.
mkdir -p "$work/run/klecks-key"
reserve=$work/run/klecks-key/reserve
echo "1 4000 FFFF:FF:1F.0" >"$reserve"

expect() { # Beschreibung, erwartet, Programm, Stelle, Pausen vor den Versuchen…
    local what=$1 want=$2 got
    shift 2
    got=$(env ${runtime:+XDG_RUNTIME_DIR="$runtime"} RESOLVE_LINUX_VST_LOG=$work/log LD_PRELOAD=$lib \
        timeout 10 "${lock[@]}" "$@" || echo "Ende mit $?")
    if [[ $got == "$want" ]]; then
        echo "vram-hook-test: $what: ok"
        return
    fi
    echo "vram-hook-test: $what: $got statt $want: FEHLER" >&2
    fail=1
}

unset XDG_RUNTIME_DIR
runtime=$work/run
lock=(env)
expect "Reserve ohne Sperre gilt nicht" 000 "$work/resolve" again 0 300 300
export FAKE_FREE=100
expect "Encoder bei voller Karte: Resolve macht vorher Platz, danach gilt nichts mehr" 00 "$work/resolve" encode 5
expect "Resolve macht keinen: der Fehler geht weiter, ohne zu hängen" 100 "$work/resolve" encode 0
expect "Bildpuffer des Encoders bei voller Karte" 00 "$work/resolve" pitch 5
expect "Resolve macht keinen Platz: auch dieser Fehler geht weiter" 20 "$work/resolve" pitch 0
runtime=
expect "ohne XDG_RUNTIME_DIR ebenso" 00 "$work/resolve" encode 5
runtime=$work/run
export FAKE_FREE=5000
expect "Encoder bei freier Karte" 00 "$work/resolve" encode 5
unset FAKE_FREE
lock=(flock "$reserve")
expect "nach einer Absage bekommt der Aufrufer den Speicher" 20 "$work/resolve" again 0 0
expect "auch wenn er sich Zeit lässt" 2020 "$work/resolve" again 0 300 300 300
expect "keine Absage, wo Resolve nicht erneut fragt" 000 "$work/resolve" once 0 300 300
expect "keine Absage für ein Plugin" 000 "$work/resolve" "$work/libcudart.so.12" 0 300 300
expect "CUDA erst später geladen" 000 "$work/late/resolve" "$work/libcudart.so.12" 0 300 300

: >"$work/log"
expect "keine Absage, wenn ein Aufruf anders aussieht" 000 "$work/changed/resolve" again 0 300 300
if grep -q 'nicht gefunden (cudaMallocArray)' "$work/log"; then
    echo "vram-hook-test: das Protokoll sagt es: ok"
else
    echo "vram-hook-test: kein Hinweis im Protokoll: FEHLER" >&2
    fail=1
fi

: >"$work/log"
expect "keine Absage, wenn Resolve ein PIE ist" 000 "$work/pie/resolve" again 0 300 300
if grep -q 'PIE' "$work/log"; then
    echo "vram-hook-test: auch das steht im Protokoll: ok"
else
    echo "vram-hook-test: PIE: kein Hinweis im Protokoll: FEHLER" >&2
    fail=1
fi
exit "$fail"
