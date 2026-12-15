# Code-Audit resolve-linux-vst, 15.12.2026, Stand 1dadb8c

## Urteil
Das Repo ist gut wartbar und in besserem Zustand als beim letzten Audit. Von den sieben Funden mit Handlungsbedarf sind fünf behoben und zwei zum Teil. Die Bestandsliste ist von 4 auf 3 Einträge geschrumpft, und die neue Korrektur für das Ziehen zwischen Bildschirmen hält sich an den Aufbau in `ARCHITECTURE.md`. Kein Fund spricht aus Sicht der Wartbarkeit gegen den Release. Am schwersten wiegt, dass der Starter eine Datei von Resolve umschreibt und dafür kein Test existiert.

## Kennzahlen
| | letztes Audit | jetzt |
|---|---|---|
| Quelldateien | 71 | 92 |
| Einträge in der Bestandsliste | 4 | 3 |
| größte Datei (Zeilen) | 688 | 688 |
| längste Funktion (Zeilen) | 153 | 153 |

Gezählt ist wie beim letzten Mal: `src/`, `tools/`, `tests/`, der Starter, `install.sh`, `start.sh` und `Makefile`, ohne die Strukturprüfung und ohne den FFmpeg-Patch. Der Zuwachs kommt vor allem aus den Aufteilungen und Tests nach dem letzten Audit. Die größte Datei ist `src/nraw_cuda.cpp`, die längste Funktion `Adapter::dispatch` in `src/vst3_dispatch.cpp`.

Die Strukturprüfung meldet 91 Dateien, keine Überschreitung und 3 Einträge in der Bestandsliste. Die Programme für die Grafikkarte (`src/nraw_cuda.cu`, `src/nraw_cuda_entropy.cuh`) misst sie weiterhin nicht.

Die drei Einträge können bleiben. `Adapter::dispatch` ist eine lange, flache Fallunterscheidung über die Befehle von Resolve. `pluginSetting` und `ElfFile::imports` sind kurze Leseschleifen knapp über der Grenze.

Grenzen dieses Audits: Gebaut und getestet wurde nicht. Geprüft ist der eingecheckte Stand 1dadb8c. Im selben Ordner lagen nicht eingecheckte Änderungen an der Zieh-Korrektur und an `resolve-check`; sie sind nicht geprüft.

## Funde

### 1. Der Starter schreibt in eine Datei von Resolve, und kein Test prüft das (Rest des alten Funds 6)
Behoben: #63, #65

Der Starter trägt die Kategorien der Plugins in Resolves eigene Plugin-Liste ein (`FXConfiguration.xml`). Er legt vorher eine Sicherung an. Ob die richtigen Werte an der richtigen Stelle landen, prüft aber kein Test. Der vorhandene Starter-Test deckt nur das Aufräumen alter Prozesse ab. Ebenfalls ohne Test ist das Format, in dem VST3-Plugins ihren Zustand im Projekt speichern. Ein Fehler dort kostet den Nutzer seine Plugin-Einstellungen.

Dazu kommt eine Doppelung: Die Regel, welche VST3-Bezeichnung zu welcher Kategorie gehört, steht einmal im Starter und einmal in der Bibliothek, mit verschiedenen Listen.

Jede Änderung an Kategorien oder am Speicherformat muss heute von Hand in Resolve geprüft werden. Vorschlag: Ein Test ruft `resolve-linux-vst categories` mit einer künstlichen Plugin-Liste auf; der Pfad lässt sich schon heute über `RESOLVE_FX_CONFIG` umstellen. Das Packen und Lesen des VST3-Zustands kommt in eine kleine eigene Datei mit Test, wie `aac_config.h`. Aufwand klein, zwei PRs. Risiko gering, weil zuerst nur Tests dazukommen. Beleg: `resolve-linux-vst:190`, `resolve-linux-vst:198`, `resolve-linux-vst:208`, `resolve-linux-vst:246`, `tests/launcher-test.sh:45`, `src/vst3_dispatch.cpp:20`, `src/vst3_dispatch.cpp:103`, `src/vst3_dispatch.cpp:125`.

### 2. Zwei Teile fragen Resolves Oberfläche direkt ab, und die Prüfung nach einem Update kennt diese Abfragen nicht
Behoben: #61

Resolves Oberfläche ist mit Qt gebaut, einem fertigen Baukasten für Fenster. Die Skalierung der Editoren und die neue Zieh-Korrektur holen sich beide Funktionen aus Qt über deren interne Namen. Jede Datei hat dafür eine eigene Suchfunktion und eine eigene Namensliste. `ARCHITECTURE.md` sieht für solche Namen `sites.h` vor, wo auch `resolve-linux-vst check` sie liest.

Findet die Skalierung ihre Funktionen nicht, rechnet sie ohne Meldung mit dem Faktor 1. Bringt Resolve ein anderes Qt mit, haben die Editoren dann die falsche Größe. Im Protokoll steht kein Grund dafür, und die Prüfung meldet nichts. Die Anleitung sagt dagegen, `check` prüfe alle Stellen; die Abfragen der Skalierung fehlen dort in der Tabelle.

Vorschlag: Alle Qt-Namen stehen einmal in `sites.h`, eine gemeinsame Suchfunktion nutzt sie, `check` prüft sie mit, und ein Fehlschlag kommt einmal ins Protokoll. Die Meldung im Protokoll ist neues Verhalten und gehört in einen eigenen PR. Aufwand klein. Risiko gering. Das Ziehen prüft `make drag-test`, die Skalierung nur ein Lauf in Resolve. Beleg: `src/scale.cpp:10`, `src/scale.cpp:30`, `src/scale.cpp:44`, `src/scale.cpp:49`, `src/drag.cpp:44`, `src/drag.cpp:58`, `src/sites.h:78`, `tools/resolve-check.cpp:156`, `docs/HOW-IT-WORKS.md:283`.

### 3. Ein neuer Test muss an vier Stellen der Bauanleitung eingetragen werden
Behoben: #58

Das `Makefile` ist die Bauanleitung des Projekts. Jeder Test steht dort viermal: als Bauregel, in der Liste der nötigen Programme, in der Liste der Aufrufe und in der Aufräumliste. Wer den Aufruf vergisst, hat einen Test, der nie läuft, und niemand merkt es. Auch die Liste, welche Datei von welcher abhängt, wird von Hand gepflegt und hat schon eine Lücke: Zwei N-RAW-Tests bauen `log.cpp` ein, werden bei einer Änderung daran aber nicht neu gebaut. Außerdem steht dieselbe kleine Prüffunktion `expect` in zwölf Testdateien.

Das verteuert jeden neuen Test und jede neue Datei. Vorschlag: eine einzige Liste der Tests, aus der Bauen, Aufrufen und Aufräumen folgen. Die Abhängigkeiten schreibt der Compiler selbst, und `expect` steht einmal in `tests/`. Aufwand klein. Risiko gering: Der Vergleich der Testausgabe vorher und nachher zeigt, ob etwas fehlt. Beleg: `Makefile:14`, `Makefile:46`, `Makefile:90`, `Makefile:128`, `Makefile:133`, `Makefile:140`, `Makefile:156`, `Makefile:177`, `tests/nev-test.cpp:13`, `tests/aac-test.cpp:13`.

### 4. Der N-RAW-Decoder hat einen zweiten Weg über die Grafikkarte, der fast nie gebraucht wird
Behoben: #59

Im Normalfall rechnet die Grafikkarte das ganze Bild. Im Code heißt das Stufe B. Daneben gibt es noch Stufe A: Der Prozessor macht die erste Hälfte, die Karte die zweite. Stufe A springt nur ein, wenn Stufe B ein Bild ablehnt, etwa bei einem ungewöhnlichen Aufbau oder wenn die Karte gerade besetzt ist. Der Bildvergleich mit RED läuft über Stufe B. Kein Test prüft Stufe A gezielt.

Stufe A braucht eigene Aufrufe in der Schnittstelle zur Karte, eine eigene Speicherart und einen eigenen Ablauf, verteilt auf vier Dateien. Wer die Schnittstelle oder die Speicherverwaltung ändert, muss sie mitziehen. Vorschlag: Stufe A entfernen. Lehnt die Karte ein Bild ab, dekodiert es ganz der Prozessor, was er ohnehin kann. Das Bild bleibt gleich, nur solche Ausnahmebilder können langsamer werden. Aufwand mittel. Risiko: prüfbar nur mit `make nraw-test` auf dem Rechner des Eigentümers. Beleg: `src/nraw_decode.cpp:273`, `src/nraw_decode.cpp:297`, `src/nraw_decode.cpp:421`, `src/nraw_decode.cpp:441`, `src/nraw_gpu.cpp:117`, `src/nraw_gpu.cpp:134`, `src/nraw_gpu.h:115`, `src/nraw_cuda.cpp:409`, `src/nraw_cuda.cpp:578`, `src/nraw_cuda.cpp:610`.

### 5. Der Aufruf von REDs Decoder wird als neun einzelne Werte durch fünf Funktionen gereicht
Behoben: #62

Die Funktion in Resolves RED-Bibliothek nimmt neun Werte entgegen. Beide Betriebsarten, der eigene Decoder und der Messmodus, reichen diese neun Werte einzeln weiter, in derselben Reihenfolge.

Nach einem Resolve-Update ist genau diese Liste das, was sich ändern kann. Dann sind rund ein Dutzend Stellen in vier Dateien gleich zu ändern. Vertauscht jemand zwei Werte gleicher Art, baut das Programm trotzdem. Vorschlag: Die neun Werte kommen in einen gemeinsamen Datensatz, und nur eine Stelle ruft REDs Funktion damit auf. Aufwand klein. Risiko: Für das Einhängen gibt es keinen automatischen Test, nur einen Lauf in Resolve mit N-RAW-Material. Beleg: `src/nraw_watch.h:14`, `src/nraw.cpp:100`, `src/nraw.cpp:121`, `src/nraw.cpp:132`, `src/nraw.cpp:151`, `src/nraw.cpp:155`, `src/nraw_probe.h:8`, `src/nraw_probe.cpp:22`, `src/nraw_probe.cpp:146`, `src/nraw_probe.cpp:165`.

### 6. Die AAC-Datei erledigt drei Aufgaben
Behoben: #64

`src/aac.cpp` tut drei Dinge, die sich aus verschiedenen Gründen ändern:
- Sie liefert Resolve den fehlenden AAC-Decoder.
- Sie ergänzt beim Rendern die fehlende Beschreibung der Tonspur.
- Sie ändert Resolves Leser für MP4 und MOV im Speicher.

Alle drei hängen an Version 6 von FFmpeg, der Bibliothek, mit der Resolve Ton und Video liest. Die zugehörigen Zahlen stehen über die Datei verteilt und noch einmal in `resolve-check`. Wechselt Resolve auf ein neueres FFmpeg, muss man alle 446 Zeilen lesen, um sie zu finden. Vorschlag: Das Rendern und der Eingriff in den Leser kommen je in eine eigene Datei, und alle FFmpeg-Zahlen stehen in einer gemeinsamen Kopfdatei. Aufwand mittel. Risiko: Die Eingriffe selbst haben keinen Test; nach dem Umbau braucht es einen Import und ein Rendern mit AAC in Resolve. Beleg: `src/aac.cpp:67`, `src/aac.cpp:119`, `src/aac.cpp:167`, `src/aac.cpp:224`, `src/aac.cpp:271`, `src/aac.cpp:319`, `src/aac.cpp:339`, `tools/resolve-check.cpp:138`, `tools/resolve-check.cpp:145`.

### 7. Kleine Hilfen und das Laden eines Plugins sind mehrfach gebaut
Behoben: #66, #67

- **Umwandeln von Text in UTF-8:** steht zweimal.
- **Suche nach dem eigenen Ordner der Bibliothek:** steht zweimal und geht verschieden mit Verknüpfungen um.
- **Suche nach dem Programmteil einer geladenen Bibliothek:** steht zweimal in derselben Datei.
- **Zerlegen des N-RAW-Paketkopfs:** steht zweimal auf der Prozessorseite.
- **Abschalten mit dem Wert 0:** Fünf Teile lesen ihren Schalter je selbst. Nur zwei davon schreiben das Abschalten ins Protokoll.
- **Laden von Plugins:** Eine Funktion enthält den Weg für VST2 und den für VST3 mit denselben Schritten. Sie ist genau 80 Zeilen lang, das ist die erlaubte Grenze. Ein weiterer Schritt müsste in beide Wege und sprengt sie.

Wer eine dieser Regeln ändert, muss die zweite Stelle kennen. Vorschlag: jede Hilfe einmal in einer Datei unter den Funktionen, und das Laden in einen VST2-Teil, einen VST3-Teil und die gemeinsamen Schritte zerlegen. Aufwand klein, am besten zwei PRs. Risiko gering für die Hilfen. Das Laden prüft nur `editor-test` oder Resolve. Beleg: `src/resolve_linux_vst.cpp:37`, `src/vst3_host.cpp:21`, `src/aac.cpp:75`, `src/nraw_gpu.cpp:45`, `src/sites.cpp:145`, `src/sites.cpp:183`, `src/nraw_entropy.cpp:227`, `src/nraw_entropy.cpp:330`, `src/drag.cpp:53`, `src/aac.cpp:93`, `src/nev.cpp:126`, `src/nraw.cpp:53`, `src/editor_size.cpp:98`, `src/resolve_linux_vst.cpp:105`.

### 8. Die Datei mit den alten DPI-Werten wird noch immer nach zwei Regeln gelesen (Rest des alten Funds 3)
Behoben: #60

Die Wine-DPI ist die Bildschirmauflösung, die Wine einem Windows-Plugin meldet. Den alten Wert merkt sich die Bibliothek in einer Datei. Das Lesen steht jetzt an einer Stelle, hat dort aber einen Schalter mit zwei Verhalten. Das Werkzeug zum Zurücksetzen lehnt einen unlesbaren Wert ab, die Bibliothek macht daraus 0. Der Kommentar nennt das bewusst, weil der Umbau das Verhalten nicht ändern durfte.

Mit einer beschädigten Zeile rechnet die Bibliothek mit der Auflösung 0 weiter. Wer das Format ändert, muss beide Regeln bedenken. Vorschlag: nur noch die strenge Regel. Ein unlesbarer Wert gilt als nicht vorhanden und kommt ins Protokoll. Das ändert das Verhalten und braucht deshalb einen eigenen PR mit Test. Aufwand klein. Risiko gering, ein Test für das Lesen ist da. Beleg: `src/wine_restore.h:41`, `src/wine_restore.h:46`, `src/wine_dpi.cpp:105`, `src/wine_base.h:16`, `tools/wine-dpi-restore.cpp:39`.

### 9. Einige Beschreibungen sind überholt, und kleine Reste liegen herum
Behoben: #68

- `nraw_decode.h` sagt, die Karte rechne nur die Stufen nach dem Auspacken. Sie packt inzwischen auch aus.
- `nraw_decode.cpp` nennt sich „Referenzdecoder“, ist aber seit 2.0.0 der normale Decoder.
- `process.h` und `ARCHITECTURE.md` nennen als Nutzer der Frage „läuft hier Resolve?“ nur AAC und N-RAW. Die Zieh-Korrektur nutzt sie auch.
- `ARCHITECTURE.md` verweist für die fehlenden Tests auf Fund 6 dieses Berichts. Das ist jetzt Fund 1.
- Die Umgebungsvariable `RESOLVE_LINUX_VST_LIB` steht nur im Starter und fehlt in der README. Zwei Zahlen der VST2-Schnittstelle nutzt niemand, und in `nraw_entropy.cpp` steht ein leerer Abschnitt.

Wer den Beschreibungen glaubt, sucht an der falschen Stelle. Vorschlag: die Sätze richtigstellen, die Reste entfernen und die Variable beschreiben oder streichen. Aufwand klein. Risiko keines. Beleg: `src/nraw_decode.h:24`, `src/nraw_decode.cpp:1`, `src/process.h:17`, `ARCHITECTURE.md:28`, `ARCHITECTURE.md:125`, `resolve-linux-vst:26`, `src/vst2.h:41`, `src/vst2.h:85`, `src/nraw_entropy.cpp:75`.

## Seit dem letzten Audit
Seit dem Audit vom 26.11.2026 (Stand 0f6bcd2) kamen elf PRs zu den Funden (#45 bis #55), der Release 2.0.0 (#56) und die Korrektur für das Ziehen zwischen zwei skalierten Bildschirmen dazu. Kein Fund ist als abgelehnt vermerkt. Die PRs haben ihre Funde im alten Bericht nicht abgehakt, obwohl der Ablauf das vorsieht. Der folgende Stand ist deshalb am Code geprüft.

- **Alter Fund 1, feste Zahlen des N-RAW-Formats:** behoben mit #46. Die Zahlen und die Pakettabelle stehen einmal in `src/nraw_gpu.h`, und der Bau prüft die Tabellen. Offen ist eine Kleinigkeit: Der Paketkopf wird zweimal zerlegt, siehe Fund 7.
- **Alter Fund 2, zwei Betriebsarten in einer Datei:** behoben mit #50. Der Messmodus steht in `src/nraw_probe.cpp`, der gemeinsame Teil in `src/nraw_watch.cpp`.
- **Alter Fund 3, Datei der alten DPI-Werte:** zum Teil behoben mit #47. Die Sonderwerte haben Namen, und das Lesen steht an einer Stelle. Die zwei Regeln sind geblieben, jetzt Fund 8.
- **Alter Fund 4, zwei Aufgaben der Wine-DPI:** behoben mit #48. Das Werkzeug baut nur noch `src/wine_reg.cpp` und das Protokoll mit ein und zeigt seine Fehlergründe.
- **Alter Fund 5, Fensterzugriff in der Editorgröße:** behoben mit #52. Er steht in `src/editor_frame.cpp`, mit einer Funktion nach außen.
- **Alter Fund 6, fehlende Tests:** zum Teil behoben mit #49, #51, #53 und #54. Getestet sind jetzt die Entscheidung im N-RAW-Einhängen, die Editorgröße, die N-RAW-Namen und die AAC-Angaben. Offen sind die Kategorien im Starter und der VST3-Zustand, jetzt Fund 1. Der Bildvergleich mit RED läuft weiterhin nur auf dem Rechner des Eigentümers.
- **Alter Fund 7, falsche Beschreibungen:** behoben mit #45. Fund 9 nennt andere Stellen.
- **Alter Fund 8, Bestandsliste:** war ohne Handlungsbedarf. Der Eintrag `xcb` ist mit #52 entfallen, die übrigen drei bleiben in Ordnung.

#55 hat kleinere Anmerkungen aus den Reviews dieser PRs nachgezogen. Neu sind die Funde 2 bis 7 und 9.
