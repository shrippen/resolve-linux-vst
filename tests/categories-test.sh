#!/usr/bin/env bash
# Test von `resolve-linux-vst categories` ohne Resolve: künstliche FXConfiguration.xml
# (RESOLVE_FX_CONFIG) und künstlicher Link-Ordner (RESOLVE_LINUX_VST_LINKS mit .entries). HOME,
# XDG_STATE_HOME und alle Dateien liegen in einem eigenen Ordner; die Konfiguration des Nutzers
# bleibt unberührt.
#
# Erwartete Masken (Bit i = Eintrag i der Tabelle resolve_categories, Wert 2^i):
#   Dynamics 8, EQ 16, Instrument 128, Mastering 256, Metering 512, Multi Effect 1024,
#   Restoration 4096, Reverb 16384, Delay 4, Spatial 64, Surround 32768, Tools 65536.
set -euo pipefail

here=$(dirname "$(readlink -f "$0")")
root=$(dirname "$here")
work=$(mktemp -d -p "${TMPDIR:-$HOME/.cache}")
trap 'rm -rf "$work"' EXIT
links=$work/links
cfg=$work/fx/FXConfiguration.xml
mkdir -p "$links" "$work/home" "$work/state" "$work/fx"

fail=0
check() { # Beschreibung, erwartet, tatsächlich
    if [[ $2 == "$3" ]]; then
        echo "categories-test: $1: ok"
        return
    fi
    echo "categories-test: $1: erwartet '$2', war '$3': FEHLER" >&2
    fail=1
}

run() {
    HOME=$work/home XDG_STATE_HOME=$work/state RESOLVE_FX_CONFIG=$cfg RESOLVE_LINUX_VST_LINKS=$links \
        "$root/resolve-linux-vst" categories 2>"$work/err" || { cat "$work/err" >&2; return 1; }
}

# Eintrag der Plugin-Liste: Pfad (schon XML-maskiert), FileTime, Category, CategoryMask.
plugin() {
    printf '  <Plugin>\n    <Path>%s</Path>\n    <FileTime>%s</FileTime>\n    <Category>%s</Category>\n    <CategoryMask>%s</CategoryMask>\n    <Name>x</Name>\n  </Plugin>\n' "$@"
}

mask() { # Pfad (XML-maskiert) → CategoryMask
    awk -v p="<Path>$1</Path>" '
        index($0, p) { hit = 1 }
        hit && /<CategoryMask>/ { gsub(/[^0-9]/, ""); print; exit }' "$cfg"
}

# Einträge des Starters: Pfad, Quelle, Klassen-ID, VST3-Unterkategorien (VST2: ID leer).
tab=$'\t'
entry() { printf '%s\t%s\t%s\t%s\n' "$1" "/q/$1" "${2:-}" "${3:-}"; }
{
    entry "VST3/dyn.vst" id1 "Fx|Dynamics"
    entry "VST3/multi.vst" id2 "Fx|Filter|Generator"       # Filter → EQ, Generator → Tools
    entry "VST3/ana.vst" id3 "Fx|Analyzer"                 # Analyzer → Metering
    entry "VST3/fxs.vst" id4 "Effects|Up-Downmix"          # Multi Effect + Surround
    entry "VST3/field.vst" id9 "Fx|Sound Field"            # → Surround
    entry "VST3/rev.vst" id5 "Fx|Reverb|Delay"
    entry "VST3/none.vst" id6 "Fx"                         # keine Kategorie: bleibt 0
    entry "VST3/set.vst" id7 "Fx|Dynamics"                 # in Resolve schon gesetzt
    entry "VST3/Tom & Jerry's \"Q\" <x>.vst" id8 "Fx|EQ"   # XML-Zeichen im Pfad
    entry "syn.vst"                                        # VST2
    entry "mas.vst"
    entry "res.vst"
    entry "met.vst"
    entry "spa.vst"
    entry "room.vst"
    entry "sur.vst"
    entry "gen.vst"
    entry "nocat.vst"
} >"$links/.entries"

xml_name="VST3/Tom &amp; Jerry&apos;s &quot;Q&quot; &lt;x&gt;.vst"
write_config() {
    {
        printf '<?xml version="1.0" encoding="UTF-8"?>\n<FXConfiguration>\n'
        plugin "$links/VST3/dyn.vst" 100 0 0
        plugin "$links/VST3/multi.vst" 100 0 0
        plugin "$links/VST3/ana.vst" 100 0 0
        plugin "$links/VST3/fxs.vst" 100 0 0
        plugin "$links/VST3/field.vst" 100 0 0
        plugin "$links/VST3/rev.vst" 100 0 0
        plugin "$links/VST3/none.vst" 100 0 0
        plugin "$links/VST3/set.vst" 100 0 5
        plugin "$links/$xml_name" 100 0 0
        plugin "$links/syn.vst" 100 2 0   # VST2: <Category> 2 = Synth → Instrument
        plugin "$links/mas.vst" 100 4 0   # 4 → Mastering
        plugin "$links/res.vst" 100 8 0   # 8 → Restoration
        plugin "$links/met.vst" 100 3 0   # 3 → Metering
        plugin "$links/spa.vst" 100 5 0   # 5 → Spatial
        plugin "$links/room.vst" 100 6 0  # 6 → Reverb
        plugin "$links/sur.vst" 100 7 0   # 7 → Surround
        plugin "$links/gen.vst" 100 11 0  # 11 → Tools
        plugin "$links/nocat.vst" 100 0 0
        plugin "/anderswo/fremd.vst" 100 2 0   # außerhalb des Link-Ordners
        printf '</FXConfiguration>\n'
    } >"$cfg"
}

# Ohne Datei: kein Fehler, nichts angelegt.
rm -f "$cfg"
status=0
run || status=$?
check "ohne Konfiguration kein Fehler" 0 "$status"
check "ohne Konfiguration keine Sicherung" "" "$(ls "$work/fx")"

write_config
cp "$cfg" "$work/original"
run

check "VST3 Dynamics" 8 "$(mask "$links/VST3/dyn.vst")"
check "VST3 Filter+Generator" 65552 "$(mask "$links/VST3/multi.vst")"
check "VST3 Analyzer" 512 "$(mask "$links/VST3/ana.vst")"
check "VST3 Effects+Up-Downmix" 33792 "$(mask "$links/VST3/fxs.vst")"
check "VST3 Sound Field" 32768 "$(mask "$links/VST3/field.vst")"
check "VST3 Reverb+Delay" 16388 "$(mask "$links/VST3/rev.vst")"
check "VST3 ohne Kategorie" 0 "$(mask "$links/VST3/none.vst")"
check "gesetzte Maske bleibt" 5 "$(mask "$links/VST3/set.vst")"
check "XML-Zeichen im Pfad (EQ)" 16 "$(mask "$links/$xml_name")"
check "VST2 Synth" 128 "$(mask "$links/syn.vst")"
check "VST2 Mastering" 256 "$(mask "$links/mas.vst")"
check "VST2 Restoration" 4096 "$(mask "$links/res.vst")"
check "VST2 Metering" 512 "$(mask "$links/met.vst")"
check "VST2 Spatial" 64 "$(mask "$links/spa.vst")"
check "VST2 Reverb" 16384 "$(mask "$links/room.vst")"
check "VST2 Surround" 32768 "$(mask "$links/sur.vst")"
check "VST2 Tools" 65536 "$(mask "$links/gen.vst")"
check "VST2 ohne Kategorie" 0 "$(mask "$links/nocat.vst")"
check "Plugin außerhalb des Link-Ordners" 0 "$(mask /anderswo/fremd.vst)"
check "Meldung" "resolve-linux-vst: categories set for 15 plug-ins" "$(<"$work/err")"

# Außer den Masken bleibt die Datei bytegleich.
norm() { sed 's#<CategoryMask>[0-9]*<#<CategoryMask>N<#' "$1"; }
check "übriger Inhalt bytegleich" "$(norm "$work/original")" "$(norm "$cfg")"
if cmp -s <(tail -c1 "$work/original") <(tail -c1 "$cfg"); then
    check "letztes Byte" ok ok
else
    check "letztes Byte" ok geändert
fi

check "Sicherung enthält das Original" "" "$(cmp "$work/original" "$cfg.resolve-linux-vst.bak" 2>&1 || true)"
cp "$cfg" "$work/after1"

# Zweiter Lauf ohne Änderung: nichts zu tun, Datei und Sicherung bleiben.
run
check "zweiter Lauf ohne Änderung" "" "$(cmp "$work/after1" "$cfg" 2>&1 || true)"
check "zweiter Lauf: keine Meldung" "" "$(<"$work/err")"

# Maske von Hand in Resolve geändert (Dynamics → 99) und von Resolve wieder auf 0 gesetzt
# (Plugin gleiche FileTime): bleibt, wie der Nutzer es ließ.
sed -i '/dyn.vst/,/<\/Plugin>/ s#<CategoryMask>8<#<CategoryMask>99<#' "$cfg"
sed -i '/rev.vst/,/<\/Plugin>/ s#<CategoryMask>16388<#<CategoryMask>0<#' "$cfg"
run
check "von Hand geänderte Maske bleibt" 99 "$(mask "$links/VST3/dyn.vst")"
check "von Hand auf 0 gesetzte Maske bleibt" 0 "$(mask "$links/VST3/rev.vst")"

# Neue FileTime (Resolve hat das Plugin neu gescannt, Maske 0): wird neu gesetzt.
sed -i '/rev.vst/,/<\/Plugin>/ s#<FileTime>100<#<FileTime>200<#' "$cfg"
run
check "neue FileTime setzt neu" 16388 "$(mask "$links/VST3/rev.vst")"
check "Meldung nach neuer FileTime" "resolve-linux-vst: categories set for 1 plug-ins" "$(<"$work/err")"
check "Sicherung nur einmal (bleibt das Original)" "" "$(cmp "$work/original" "$cfg.resolve-linux-vst.bak" 2>&1 || true)"
check "keine Temporärdatei übrig" "FXConfiguration.xml FXConfiguration.xml.resolve-linux-vst.bak" "$(ls "$work/fx" | tr '\n' ' ' | sed 's/ $//')"

exit "$fail"
