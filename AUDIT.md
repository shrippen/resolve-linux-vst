# Code-Audit resolve-linux-vst, 29.12.2026, Stand 00e946e

## Urteil
Das Repo ist gut wartbar und seit dem letzten Audit besser geworden. Alle neun Funde vom 18.12. sind behoben. Neu ist auf diesem Branch der Tangent Ripple als Bedienpult. Er steht in `ARCHITECTURE.md`, hält die Schichten ein und hat einen Test mit nachgebautem Gerät. Er bringt aber einen schweren Fehler mit: Programme mit Qt 6, die aus Resolve heraus starten, können abstürzen (Fund 1). Das muss vor dem Merge behoben sein. Die übrigen vier Funde sind kleine Aufräumarbeiten.

## Kennzahlen
| | letztes Audit | jetzt |
|---|---|---|
| Quelldateien | 134 | 142 |
| Einträge in der Bestandsliste | 3 | 3 |
| größte Datei (Zeilen) | 629 | 624 |
| längste Funktion (Zeilen) | 153 | 153 |

Gezählt ist wie beim letzten Mal: `src/`, `tools/`, `tests/`, der Starter, `install.sh`, `start.sh` und `Makefile`, ohne die Strukturprüfung und den FFmpeg-Patch. Die größte Datei ist jetzt `src/nraw_cuda.cpp`. `src/sites.cpp` ist von 629 auf 412 Zeilen geschrumpft. Die längste Funktion ist weiter `Adapter::dispatch` in `src/vst3_dispatch.cpp`. Die Strukturprüfung meldet laut Auftrag 139 Dateien, keine Überschreitung und 3 Einträge in der Bestandsliste.

Zwei Einträge der Bestandsliste können bleiben: `Adapter::dispatch` ist lang, aber eine flache Fallunterscheidung, und `pluginSetting` liegt knapp über der Grenze. Der dritte, `ElfFile::imports`, kann mit Fund 4 wegfallen.

**Was geprüft wurde:** Der Stand 00e946e wurde außerhalb des Repos gebaut, ohne den Teil für die Grafikkarte. `make test` lief ohne Fehler durch. Resolve, Wine, die Grafikkarte und ein echter Ripple liefen nicht.

**Änderungen während des Audits:** Im Arbeitsordner kamen nicht committete Änderungen dazu, unter anderem in `src/ripple.cpp`, `src/drag.cpp` und `src/sites.h`. Bewertet ist der committete Stand, auch die Zeilenangaben gelten dafür. Wo die Änderungen einen Fund berühren, steht es dabei.

## Funde

### 1. Programme mit Qt 6, die aus Resolve heraus starten, können abstürzen
Behoben: #100

Qt ist der Baukasten für Fenster und Bedienelemente, Resolve benutzt Version 5. Für den Eintrag „Tangent Devices Ripple“ ersetzt die Bibliothek die Qt-Funktion, die Auswahllisten füllt. Der Ersatz gilt auch in jedem Programm, das Resolve startet und das die Bibliothek erbt. Er liest den Text jedes Eintrags so, wie Qt 5 ihn ablegt, und fragt erst danach, ob das Programm überhaupt Resolve ist. Qt 6 legt Texte anders ab.

Nachgestellt mit einem kleinen Programm, das eine Auswahlliste füllt:

| Programm | ohne Bibliothek | mit Bibliothek |
|---|---|---|
| Qt 5.15 | läuft | läuft |
| Qt 6.12 | läuft | stürzt beim ersten Eintrag ab |

Ein Ripple muss dafür nicht angeschlossen sein. `RESOLVE_LINUX_VST_RIPPLE=0` hilft nicht, weil auch der Schalter erst nach dem Lesen geprüft wird.

Vorschlag: Die Funktion nur in Resolves eigener Liste eingebundener Funktionen austauschen, wie es AAC beim Rendern schon tut, und vorher auf Qt 5 prüfen. Dazu gehört ein Test mit einem Qt-6-Programm. Genau das steht in den nicht committeten Änderungen; damit lief das Qt-6-Programm hier durch. Ob der Eintrag in Resolve danach noch erscheint, ist nicht geprüft. Aufwand klein. Risiko mittel, weil nur ein Versuch in Resolve die Liste zeigt. Beleg: `src/ripple.cpp:126`, `src/ripple.cpp:201`, `src/ripple.cpp:214`, `src/ripple.cpp:117`, `src/patch.h`.

### 2. Das Wissen über Resolves Qt liegt verstreut
Behoben: #101

Drei Teile greifen ohne Qts eigene Dateien auf Qt zu: Skalierung, Ziehen und Ripple.

- **Aufbau der Daten:** Er steht in `ripple.cpp`, `drag.cpp` und `drag_pos.h`.
- **Prüfung der Version:** Nur das Ziehen prüft sie, der Ripple nicht. Das hat Fund 1 mit verursacht.
- **Suche nach Qt-Funktionen:** Sie steht als ausgeführter Code in `sites.h`. Laut `ARCHITECTURE.md` findet `sites` nur Stellen in Resolve und hält Namen.
- **Suche nach dem Original einer ersetzten Funktion:** `nextQt` in `sites.h` und `real` in `x11.cpp` tun dasselbe.

Bringt Resolve ein neues Qt, muss man alle diese Stellen kennen. Für FFmpeg gibt es mit `ffmpeg60.h` schon eine gemeinsame Stelle. Vorschlag: eine Datei `src/qt5.h` mit Aufbau, Versionsprüfung und Suche. Die Suche nach dem Original bekommt den Namen der Bibliothek übergeben und gilt dann auch für `x11.cpp`. Die nicht committeten Änderungen prüfen beim Ripple die Version und verlegen `nextQt` nach `drag.cpp`; die Doppelung mit `x11.cpp` bleibt. Aufwand klein. Risiko gering: `drag-pos-test`, `scale-test` und `make drag-test` decken Teile ab. Beleg: `src/ripple.cpp:47`, `src/ripple.cpp:65`, `src/drag.cpp:30`, `src/drag.cpp:56`, `src/drag_pos.h:8`, `src/sites.h:146`, `src/sites.h:155`, `src/x11.cpp:26`.

### 3. Beschreibungen kennen den Ripple noch nicht überall
Behoben: #100

- `process.h` und `ARCHITECTURE.md` zählen auf, welche Teile nur in Resolve selbst laufen: AAC, N-RAW und Ziehen. Der Ripple und die VRAM-Reserve fehlen.
- Der Abschnitt „Known deviations“ nennt, was ohne automatischen Test ist. Der Eintrag in Resolves Liste und der Ersatz für Blackmagics Dienst fehlen dort. Getestet sind nur die Umrechnung und die Schleife zwischen Gerät und Resolve.
- Der Kopf von `resolve_linux_vst.cpp` verweist für das Lesen von Programmdateien noch auf `sites.cpp`. Seit #96 steht das in `elf_file.cpp`.

Wer sich darauf verlässt, hält den Ripple für besser abgesichert, als er ist, oder sucht in der falschen Datei. Vorschlag: die drei Stellen ergänzen, am besten noch auf diesem Branch. Aufwand klein. Risiko keines. Beleg: `src/process.h:20`, `ARCHITECTURE.md:29`, `ARCHITECTURE.md:135`, `src/resolve_linux_vst.cpp:11`, `src/ripple.cpp:117`, `src/vram_reserve.cpp:354`.

### 4. Der Leser für Programmdateien prüft den Dateikopf dreimal
Behoben: #101

`elf_file.cpp` liest aus Programmdateien, welche Funktionen sie anbieten und einbinden. Drei Funktionen beginnen mit demselben Block: Kopf lesen, Größe prüfen, Tabelle der Abschnitte holen. `ElfFile::imports` sucht außerdem in sich verschachtelt noch die Version einer Funktion und steht deshalb in der Bestandsliste.

Wer die Prüfung gegen beschädigte Dateien verschärft, muss drei Stellen ändern. Vorschlag: eine Hilfe, die die geprüfte Tabelle liefert, und eine eigene Funktion für die Versionssuche. Der Eintrag in der Bestandsliste sollte damit wegfallen. Aufwand klein. Risiko gering: `sites-test` läuft ohne Resolve, `resolve-linux-vst check` prüft gegen das echte Programm. Beleg: `src/elf_file.cpp:109`, `src/elf_file.cpp:138`, `src/elf_file.cpp:159`, `src/elf_file.cpp:184`, `structure.baseline`.

### 5. Beim Ton sind kleine Reste doppelt geblieben
Behoben: #101

Fund 2 des letzten Audits hat den Zugriff auf FFmpeg zusammengelegt. Drei Reste sind noch da:

- Die Beschreibung einer Byte-Liste aus Resolve (`ByteVector`) steht gleich in zwei Dateien.
- FFmpegs Speicherfunktion `av_mallocz` wird an drei Stellen einzeln gesucht.
- `aac_mov.cpp` vergleicht Resolves Formattabelle mit vier nackten Zahlen. Zwei davon (AC-3 und ALAC) stehen als Konstanten in `sound_rule.h`.

Der Schaden ist gering, solange Resolve seine Bausteine nicht wechselt. Vorschlag: beim nächsten Eingriff in den Ton miterledigen, kein eigener PR nötig. `storeExtradata` kann die Speicherfunktion selbst suchen, die fehlenden Kennungen kommen nach `sound_rule.h`. Aufwand klein. Risiko gering, Import und Rendern danach einmal in Resolve versuchen. Beleg: `src/aac_mov.cpp:138`, `src/sound_mkv.cpp:155`, `src/aac_mov.cpp:266`, `src/aac_render.cpp:44`, `src/sound_mkv.cpp:297`, `src/aac_mov.cpp:183`, `src/sound_rule.h`.

## Sicherheit
Entfällt, weil das Programm keine Verbindungen von anderen Geräten annimmt; seine Sockets sind lokale Dateien.

## Seit dem letzten Audit
Seit dem Audit vom 18.12.2026 (Stand 7f64258) sind #87 bis #99 gemergt: der Bericht selbst (#87), die Behebung der Funde (#88 bis #96), Release 2.1.0 (#97), die Landing Page (#98) und die README (#99). Der Tangent Ripple liegt auf diesem Branch und ist noch nicht gemergt.

| Alter Fund | Stand |
|---|---|
| 1. Namen ersetzter Funktionen an bis zu vier Stellen | behoben mit #90 |
| 2. Zugriff auf FFmpeg dreimal gebaut | behoben mit #88, kleine Reste in Fund 5 |
| 3. Datei der alten DPI-Werte nach zwei Regeln gelesen | behoben mit #89 |
| 4. Zahl 256 in zwei Dateien | behoben mit #91 |
| 5. VRAM-Reserve macht fünf Dinge | behoben mit #92 |
| 6. Zwei Wege zum Eintrag einer Funktion, `sites.cpp` wächst | behoben mit #96; zwei Suchen bleiben bewusst, der Grund steht im PR |
| 7. Zwei Bibliotheken am Bauschema vorbei | behoben mit #93 |
| 8. Doppelte Testhilfen | behoben mit #94 |
| 9. Überholte Beschreibungen und Reste | behoben mit #95 |

Kein Fund ist als abgelehnt vermerkt.

**Offene Issues:** #71 bis #74 stehen noch auf offen, obwohl ihre Funde behoben sind (#71 mit #89, #72 mit #91, #73 mit #88 und #94, #74 mit #95). Sie können geschlossen werden. #77 bis #80 warten auf yabridge und Wine und sind keine Audit-Funde.

Alle fünf Funde sind neu. Fund 1 kommt vom Ripple, die Funde 2 und 3 zum großen Teil. Die Funde 4 und 5 betreffen älteren Code.
