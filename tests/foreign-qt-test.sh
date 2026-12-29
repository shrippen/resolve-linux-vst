#!/usr/bin/env bash
# Test: Auswahllisten fremder Programme, die das Preload erben, bleiben unberührt (ripple.cpp
# ersetzt QComboBox::insertItem nur in Resolve). Baut selbst (g++ oder $CXX).
set -euo pipefail
cd "$(dirname "$0")/.."

lib=$PWD/build/libresolve-linux-vst.so
work=$(mktemp -d -p build)
trap 'rm -rf "$work"' EXIT

cxx=${CXX:-g++}
"$cxx" -shared -fPIC -DLIBRARY -o "$work/libforeign-qt.so" tests/foreign-qt.cpp
"$cxx" -o "$work/foreign" tests/foreign-qt.cpp "$work/libforeign-qt.so" -Wl,-rpath,"$PWD/$work"

got=$(RESOLVE_LINUX_VST_LOG=$work/log LD_PRELOAD=$lib "$work/foreign" || echo "Ende mit $?")
if [[ $got != 2 ]]; then
    echo "foreign-qt-test: $got Einträge statt 2: FEHLER" >&2
    exit 1
fi
echo "foreign-qt-test: Qt-6-Programm behält seine Einträge: ok"
