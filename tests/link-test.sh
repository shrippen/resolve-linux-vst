#!/usr/bin/env bash
# Test von `resolve-linux-vst link` ohne Resolve und ohne echte Plugins: Der Starter läuft als
# Kopie neben einem künstlichen build/vst3-classes, das die Klassen aus der Datei `classes` im
# Bundle liest. HOME und alle Ordner liegen in einem eigenen Ordner.
set -euo pipefail

here=$(dirname "$(readlink -f "$0")")
root=$(dirname "$here")
work=$(mktemp -d -p "${TMPDIR:-$HOME/.cache}")
trap 'rm -rf "$work"' EXIT
links=$work/links
mkdir -p "$work/app/build" "$work/home/.config/resolve-linux-vst"
cp "$root/resolve-linux-vst" "$work/app/"
printf '#!/bin/sh\ncat "$1/classes"\n' >"$work/app/build/vst3-classes"
chmod +x "$work/app/build/vst3-classes"

fail=0
check() { # Beschreibung, erwartet, tatsächlich
    if [[ $2 == "$3" ]]; then
        echo "link-test: $1: ok"
        return
    fi
    echo "link-test: $1: erwartet '$2', war '$3': FEHLER" >&2
    fail=1
}

run() {
    env -u XDG_DATA_HOME -u XDG_CONFIG_HOME -u XDG_CACHE_HOME -u XDG_STATE_HOME HOME="$work/home" \
        VST_PATH="$work/a:$work/b" VST3_PATH="$work/v3" RESOLVE_LINUX_VST_LINKS="$links" \
        "$work/app/resolve-linux-vst" link 2>"$work/err"
}

printf 'int VSTPluginMain(void) { return 0; }\n' >"$work/vst2.c"
"${CC:-cc}" -shared -fPIC -o "$work/vst2.so" "$work/vst2.c"
printf 'int other(void) { return 0; }\n' >"$work/other.c"
"${CC:-cc}" -shared -fPIC -o "$work/other.so" "$work/other.c"

vst2() { # Pfad unter $work
    mkdir -p "$(dirname "$work/$1")"
    cp "$work/vst2.so" "$work/$1"
}

vst3() { # Bundle unter $work/v3, Klassen als Zeilen ID<Tab>Name<Tab>Unterkategorien
    mkdir -p "$work/v3/$1"
    printf '%s\n' "${@:2}" >"$work/v3/$1/classes"
}

# Alle Verknüpfungen und Klassen-Dateien, eine je Zeile, ohne den Ordner davor.
tree() { (cd "$links" && find . \( -type l -o -name class \) -printf '%P\n' | LC_ALL=C sort); }

tab=$'\t'
vst2 a/eq.so
vst2 a/carla.vst/rack.so # Ordner auf .vst verlieren die Endung
vst2 b/eq.so             # gleicher Name, anderer Suchpfad
vst2 a/hidden.so
cp "$work/other.so" "$work/a/library.so" # kein Plugin
vst3 One.vst3 "id1${tab}One${tab}Fx|EQ"
vst3 Shell.vst3 "id2${tab}Comp/Stereo${tab}Fx" "id3${tab}Gate${tab}Fx" "id4${tab}Gate${tab}Fx"
printf 'hidden.vst # nicht zeigen\n' >"$work/home/.config/resolve-linux-vst/ignore"

run
check "Einträge" "VST3/One.vst/bundle
VST3/One.vst/class
VST3/Shell/Comp-Stereo.vst/bundle
VST3/Shell/Comp-Stereo.vst/class
VST3/Shell/Gate (id4).vst/bundle
VST3/Shell/Gate (id4).vst/class
VST3/Shell/Gate.vst/bundle
VST3/Shell/Gate.vst/class
carla/rack.vst
eq (b).vst
eq.vst" "$(tree)"
check "VST2 zeigt auf die Bibliothek" "$work/b/eq.so" "$(readlink "$links/eq (b).vst")"
check "VST3 zeigt auf das Bundle" "$work/v3/Shell.vst3" "$(readlink "$links/VST3/Shell/Gate.vst/bundle")"
check "Klassen-ID" id3 "$(<"$links/VST3/Shell/Gate.vst/class")"
check "Meldung" "resolve-linux-vst: 3 VST2 and 4 VST3 plug-ins in $links" "$(<"$work/err")"

run
check "ohne Änderung bleibt der Ordner" "resolve-linux-vst: plug-ins unchanged (7 in $links)" "$(<"$work/err")"

rm "$work/a/eq.so"
run
check "entferntes Plugin verschwindet" "carla/rack.vst eq.vst" "$(tree | grep -v VST3 | tr '\n' ' ' | sed 's/ $//')"
check "gleicher Name zeigt jetzt auf das andere" "$work/b/eq.so" "$(readlink "$links/eq.vst")"

# Ein Ordner, der nicht vom Starter stammt (RESOLVE_LINUX_VST_LINKS falsch gesetzt), bleibt.
links=$work/own
mkdir "$links"
echo wichtig >"$links/project.txt"
status=0
run || status=$?
check "fremder Ordner: Abbruch" 1 "$status"
check "fremder Ordner: Inhalt bleibt" "project.txt" "$(ls -A "$links")"
check "fremder Ordner: Meldung" "resolve-linux-vst: $links was not created by resolve-linux-vst and is not empty. Set RESOLVE_LINUX_VST_LINKS to another folder, or delete this one if it holds only plug-in links" "$(<"$work/err")"

links=$work/empty
mkdir "$links"
run
check "leerer Ordner wird benutzt" "eq.vst" "$(ls "$links" | grep eq)"

# Bricht ein Lauf beim Anlegen ab, erkennt der nächste seinen Ordner wieder.
links=$work/aborted
mkdir "$work/bin"
printf '#!/bin/sh\nexit 1\n' >"$work/bin/ln"
chmod +x "$work/bin/ln"
PATH=$work/bin:$PATH run || true
status=0
run || status=$?
check "nach Abbruch beim Anlegen" "0 eq.vst" "$status $(ls "$links" | grep eq)"

# Ebenso beim Löschen: rm löscht hier nur die Liste und bricht dann ab.
printf '#!/bin/sh\nfor f; do case $f in -*) ;; *) /bin/rm -f "$f/.entries" ;; esac; done\nexit 1\n' >"$work/bin/rm"
chmod +x "$work/bin/rm"
/bin/rm "$work/bin/ln"
vst2 a/new.so
PATH=$work/bin:$PATH run || true
status=0
run || status=$?
check "nach Abbruch beim Löschen" "0 new.vst" "$status $(ls "$links" | grep new)"

# Sind nach einem Abbruch keine Plugins mehr da, verschwinden auch die alten Verknüpfungen.
printf '#!/bin/sh\ncase $3 in */bundle) exit 1 ;; esac\nexec /bin/ln "$@"\n' >"$work/bin/ln"
chmod +x "$work/bin/ln"
/bin/rm "$work/bin/rm" "$work/a/new.so"
vst2 a/zz.so
PATH=$work/bin:$PATH run || true
/bin/rm -r "$work/a" "$work/b" "$work/v3"
run
check "nach Abbruch ohne Plugins" ".entries" "$(ls -A "$links")"

exit "$fail"
