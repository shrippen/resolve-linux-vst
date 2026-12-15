#!/usr/bin/env bash
# Ziehen zwischen zwei skalierten Bildschirmen (nur lokal): startet ein unsichtbares KWin mit
# zwei Bildschirmen und Xwayland, darin tests/drag-app.cpp mit Resolves eigenem Qt, und zieht
# mit xdotool in beide Richtungen. Einmal mit Korrektur (src/drag.cpp), einmal ohne; ohne muss
# es scheitern, sonst stellt der Test den Fehler nicht mehr nach. Dazu ein fremdes Programm, das
# Qt erst mit dlopen lädt (tests/drag-host.cpp): Ziehen im selben Fenster muss dort weiter gehen.
#
#   tests/drag-screens.sh    Exit 0 = ok, 1 = Fehler, 77 = übersprungen
set -euo pipefail

root=$(dirname "$(dirname "$(readlink -f "$0")")")
bin=$root/build/drag-app
preload=$root/build/libresolve-linux-vst.so
qt=${RESOLVE_DIR:-/opt/resolve}/libs
slack=6 # Pixel: Qt rundet auf logische Pixel

skip() { echo "drag-screens: übersprungen, $*" >&2; exit 77; }

# Zieht von Bildschirm $1 nach $2 und meldet, ob das Fallenlassen dort ankam, wo die Maus stand.
drag() { # von nach log
    local x y w h tx ty k seen what number px py
    IFS='x+' read -r w h x y <<<"${screens[$1]}"
    seen=$(wc -l <"$3")
    xdotool mousemove $((x + 150)) $((y + 150)) sleep 0.3 mousedown 1 sleep 0.2
    for k in 1 2 3 4 5; do
        xdotool mousemove $((x + 150 + k * 25)) $((y + 150 + k * 10)) sleep 0.1
    done

    IFS='x+' read -r w h x y <<<"${screens[$2]}"
    tx=$((x + w / 2)) ty=$((y + h / 2))
    for k in 5 4 3 2 1 0; do
        xdotool mousemove $((tx - k * 30)) $((ty - k * 30)) sleep 0.1
    done
    xdotool mouseup 1 sleep 0.8

    read -r what number px py < <(tail -n +$((seen + 1)) "$3" | head -n 1) || true
    [[ ${what:-} == drop && $number == "$2" ]] || return 1
    ((px - tx <= slack && tx - px <= slack && py - ty <= slack && ty - py <= slack))
}

# Läuft im unsichtbaren KWin (zweiter Aufruf dieses Skripts).
inside() {
    local mode log pid direction result want fail=0
    local -a command
    echo "Xft.dpi: 240" | xrdb -merge
    mapfile -t screens < <(xrandr 2>/dev/null | grep -oE '[0-9]+x[0-9]+\+[0-9]+\+[0-9]+')
    ((${#screens[@]} == 2)) || { echo "FEHLER  ${#screens[@]} Bildschirme statt 2"; exit 1; }

    for mode in 1 0 fremd; do
        command=("$bin/resolve")
        [[ $mode == fremd ]] && command=("$bin/drag-host" "$bin/drag-app.so")
        log=$work/app-$mode.log
        RESOLVE_LINUX_VST_DRAG=$mode RESOLVE_LINUX_VST_LOG=$work/lib-$mode.log LD_PRELOAD=$preload \
            LD_LIBRARY_PATH=$qt QT_QPA_PLATFORM=xcb QT_QPA_PLATFORM_PLUGIN_PATH=$qt/plugins/platforms \
            QT_AUTO_SCREEN_SCALE_FACTOR=1 "${command[@]}" >"$log" 2>"$work/app-$mode.err" &
        pid=$!
        for _ in {1..50}; do
            grep -q ready "$log" && break
            sleep 0.1
        done
        sleep 1

        for direction in "0 1" "1 0" "0 0"; do
            # shellcheck disable=SC2086 # zwei Argumente gewollt
            if drag $direction "$log"; then result=drop; else result=refused; fi
            # Im selben Fenster klappt es immer, zwischen den Bildschirmen nur mit Korrektur.
            want=drop
            [[ $mode != 1 && $direction != "0 0" ]] && want=refused
            if [[ $result == "$want" ]]; then echo -n "ok      "; else echo -n "FEHLER  "; fail=1; fi
            echo "Korrektur $mode, Bildschirm ${direction/ / nach }: $result"
        done
        kill "$pid"
        wait "$pid" 2>/dev/null || true
    done
    echo "$fail" >"$work/result"
}

if [[ ${1:-} == inside ]]; then
    inside
    exit
fi

for tool in kwin_wayland dbus-run-session Xwayland xdotool xrandr xrdb; do
    command -v "$tool" >/dev/null || skip "kein $tool"
done
[[ -f $qt/libQt5Gui.so.5 ]] || skip "kein Resolve ($qt)"
pkg-config --exists Qt5Widgets || skip "keine Qt5-Header"
make -s -C "$root" build/drag-app/resolve build/drag-app/drag-app.so build/drag-app/drag-host

work=$(mktemp -d -p "${TMPDIR:-$HOME/.cache}")
trap 'rm -rf "$work"' EXIT
mkdir -m 700 "$work/run"
# xdotool darf ohne Rückfrage die Maus führen, nur in diesem KWin.
printf '[Xwayland]\nScale=2.5\nXwaylandEisNoPromptApps=xdotool\n' >"$work/kwinrc"

# Eigene Umgebung: nichts davon erreicht die laufende Sitzung.
env -i HOME="$work" PATH="$PATH" LANG=C.UTF-8 work="$work" RESOLVE_DIR="${RESOLVE_DIR:-/opt/resolve}" \
    XDG_CONFIG_HOME="$work" XDG_RUNTIME_DIR="$work/run" \
    timeout 90 dbus-run-session kwin_wayland --virtual --no-lockscreen --no-global-shortcuts --xwayland \
    --output-count 2 --width 3840 --height 2160 --scale 1.5 \
    --exit-with-session "$root/tests/drag-screens.sh inside" >"$work/out" 2>&1 || true
grep -E '^(ok|FEHLER)' "$work/out" || tail -n 20 "$work/out"
cat "$work"/lib-*.log 2>/dev/null | grep Ziehen || true
[[ $(cat "$work/result" 2>/dev/null) == 0 ]]
