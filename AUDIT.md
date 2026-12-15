# Code-Audit resolve-linux-vst, 15.12.2026, Stand 9c2bb6c (`main` a705136 mit der Vorbereitung von 2.0.1)

## Urteil
Das Repo ist gut wartbar und besser als beim letzten Audit. Die neun Funde von damals sind im Kern behoben, die größte Datei ist geschrumpft, und 14 Dateien sind dazugekommen, vor allem kleine Tests und getrennte Aufgaben. Die neue Korrektur für Wine (#69) hält sich an den Aufbau in `ARCHITECTURE.md` und hat einen Test. Am schwersten wiegt Fund 1: Der Starter löscht bei jeder Änderung einen ganzen Ordner, dessen Ort der Nutzer selbst einstellen kann, und kein Test deckt das ab. Das war schon vor 2.0.1 so. Es sollte vor dem Release entschieden werden, weil dabei eigene Dateien verloren gehen können.

## Kennzahlen
| | letztes Audit | jetzt |
|---|---|---|
| Quelldateien | 92 | 106 |
| Einträge in der Bestandsliste | 3 | 3 |
| größte Datei (Zeilen) | 688 | 619 |
| längste Funktion (Zeilen) | 153 | 153 |

Gezählt ist wie beim letzten Mal: `src/`, `tools/`, `tests/`, der Starter, `install.sh`, `start.sh` und `Makefile`, ohne die Strukturprüfung und ohne den FFmpeg-Patch. Die größte Datei ist `src/nraw_cuda.cpp`, die längste Funktion `Adapter::dispatch` in `src/vst3_dispatch.cpp`.

Die mitgelieferte Ausgabe der Strukturprüfung meldet 105 Dateien, keine Überschreitung und 3 Einträge in der Bestandsliste. Die Programme für die Grafikkarte (`src/nraw_cuda.cu`, `src/nraw_cuda_entropy.cuh`) misst sie nicht.

Die drei Einträge der Bestandsliste können bleiben. `Adapter::dispatch` ist eine lange, flache Fallunterscheidung über die Befehle von Resolve. `pluginSetting` und `ElfFile::imports` liegen knapp über der Grenze.

Grenzen dieses Audits: Der Code ist gelesen, nicht vollständig getestet. Gelaufen sind nur `wine-restore-test` und `wine-hold-test` (beide grün) und zwei kleine Proben zu den Funden 1 und 2. Resolve, Wine und die Grafikkarte liefen nicht.

## Funde

### 1. Der Starter löscht den Ordner mit den Plugin-Verknüpfungen ungeprüft, und kein Test deckt diesen Teil ab
Behoben: #70

Der Starter sammelt alle Plugins und legt in einem Ordner Verknüpfungen für Resolve an. Ändert sich die Liste, löscht er den ganzen Ordner und baut ihn neu. Den Ort kann der Nutzer mit `RESOLVE_LINUX_VST_LINKS` selbst festlegen. Ob der Ordner wirklich vom Starter stammt, prüft er nicht. In einer Probe lag eine fremde Datei in so einem Ordner; nach `resolve-linux-vst link` war sie weg. Wer dort aus Versehen seinen eigenen Plugin-Ordner einträgt, verliert dessen Inhalt. Die README warnt davor nicht.

Für diesen Teil gibt es keinen Test. Ungeprüft sind auch die Regeln für doppelte Namen, die Liste der ausgeblendeten Plugins und der Aufbau der VST3-Einträge, auf den sich Starter und Bibliothek geeinigt haben. `ARCHITECTURE.md` nennt diese Lücke nicht. Jede Änderung an der Plugin-Suche muss deshalb von Hand in Resolve geprüft werden.

Vorschlag: zuerst ein Test für `resolve-linux-vst link` mit künstlichen Plugins in einem eigenen Ordner. Danach in einem eigenen PR die Regel, dass der Starter nur einen leeren Ordner oder einen mit seiner eigenen Liste `.entries` löscht und sonst mit einer Meldung abbricht. Aufwand klein, zwei PRs. Risiko gering, weil der Test zuerst kommt. Beleg: `resolve-linux-vst:37`, `resolve-linux-vst:101`, `resolve-linux-vst:155`, `resolve-linux-vst:158`, `resolve-linux-vst:162`, `tests/launcher-test.sh:46`, `README.md:214`, `ARCHITECTURE.md:124`.

### 2. Die Datei mit den alten DPI-Werten wird weiter nach zwei Regeln gelesen (Rest des alten Funds 8)
Die Wine-DPI ist die Bildschirmauflösung, die Wine einem Windows-Plugin meldet. Den Wert vor Resolve merkt sich die Bibliothek in einer Datei, ein Werkzeug stellt ihn danach wieder her. Ein unlesbarer Wert gilt seit #60 auf beiden Seiten als ungültig. Die Datei selbst gehen aber weiterhin zwei Schleifen durch, die sich in zwei Fällen widersprechen:

- **Die letzte Zeile ist nicht abgeschlossen:** Die Bibliothek hält den Wert für gemerkt. Das Werkzeug übergeht die Zeile und löscht danach die Datei. Der alte Wert kommt nicht zurück.
- **Eine Zeile ist beschädigt:** Die Bibliothek übergeht sie. Das Werkzeug behält sie für den nächsten Lauf, obwohl sie nie lesbar wird. Die Meldung „not reset“ erscheint dann bei jedem Start.

Beides ist selten, es braucht eine abgebrochene oder beschädigte Datei. Wer das Format ändert, muss aber beide Schleifen kennen. Vorschlag: Eine Funktion zerlegt die Datei in gültige Einträge, und beide Seiten benutzen sie; unlesbare Zeilen werden einmal gemeldet und entfernt. Das ändert das Verhalten und braucht deshalb einen eigenen PR. Aufwand klein. Risiko gering, ein Test ist da; er schreibt heute die Regel für die letzte Zeile fest und muss mit geändert werden. Beleg: `src/wine_restore.h:75`, `src/wine_restore.h:80`, `src/wine_restore.h:99`, `src/wine_restore.h:104`, `tools/wine-dpi-restore.cpp:44`, `tests/wine-restore-test.cpp:79`.

### 3. Eine Zahl der Grafikkarten-Bibliothek steht in zwei Dateien und wird von Hand gleich gehalten
Die Grafikkarte rechnet in Gruppen von 256 gleichzeitigen Arbeitern. Diese Zahl steht einmal im steuernden Teil und einmal im Programm für die Karte. Verbunden sind beide nur durch einen Kommentar. Die übrigen gemeinsamen Formatzahlen stehen seit dem vorletzten Audit einmal in `nraw_gpu.h`.

Wer die Gruppengröße zum Beschleunigen nur an einer Stelle ändert, baut ohne Fehlermeldung eine Bibliothek, die Teile des Bildes nicht oder falsch rechnet. Das zeigt erst der Test auf dem Rechner des Eigentümers oder der Bildvergleich mit RED. Vorschlag: Die Zahl kommt nach `nraw_gpu.h`, und beide Teile nehmen sie von dort. Aufwand klein. Risiko gering; prüfbar mit `make nraw-test` auf dem Rechner des Eigentümers. Beleg: `src/nraw_cuda.cpp:46`, `src/nraw_cuda.cpp:525`, `src/nraw_cuda.cpp:527`, `src/nraw_cuda_entropy.cuh:19`, `src/nraw_gpu.h:38`.

### 4. Einige kleine Hilfen sind wieder doppelt
- **Ordner für Testdateien:** Der neue Test aus #69 enthält eine Kopie der Funktion `tempBase` samt Kommentar aus einem älteren Test.
- **Prüffunktion der Tests:** `tests/expect.h` gibt es seit #58. Drei Tests haben trotzdem noch eine eigene Fassung derselben Funktion.
- **AAC-Beschreibung ablegen:** Das Einlesen und das Rendern holen sich Speicher aus FFmpeg und kopieren die Beschreibung hinein, mit denselben Schritten in zwei Dateien.

Wer eine dieser Regeln ändert, muss die anderen Stellen kennen. Vorschlag: `tempBase` in eine gemeinsame Datei in `tests/`, die drei Tests auf `expect.h` umstellen und das Ablegen als eine Funktion in den AAC-Teil. Aufwand klein. Risiko gering bei den Tests. Den AAC-Teil prüfen nur ein Import und ein Rendern in Resolve. Beleg: `tests/plugin-conf-test.cpp:24`, `tests/wine-hold-test.cpp:26`, `tests/process-test.cpp:25`, `tests/nraw-curves-test.cpp:10`, `tests/nraw-decision-test.cpp:10`, `src/aac_mov.cpp:202`, `src/aac_render.cpp:50`.

### 5. Zwei Beschreibungen hinken nach, und kleine Reste liegen herum
- `ARCHITECTURE.md` und `wine_reg.h` sagen, `wine_reg` lese, schreibe und lösche nur den DPI-Wert. Seit #69 startet die Datei auch ein kleines Wine-Programm, das die Basis der Sitzung festlegt.
- Mit `RESOLVE_FX_CONFIG` lässt sich der Ort von Resolves Plugin-Liste umstellen. Die Variable fehlt in der README; `REVIEW.md` zählt das als Fehler.
- Zwei Zahlen der VST2-Schnittstelle und zwei Namen im Programm für die Grafikkarte benutzt niemand.

Wer den Beschreibungen glaubt, sucht den neuen Wine-Aufruf an der falschen Stelle. Vorschlag: die Sätze ergänzen, die Variable beschreiben und die Reste entfernen. Aufwand klein. Risiko keines. Beleg: `ARCHITECTURE.md:26`, `src/wine_reg.h:1`, `src/wine_reg.cpp:117`, `resolve-linux-vst:190`, `src/vst2.h:101`, `src/vst2.h:102`, `src/nraw_cuda_entropy.cuh:35`, `src/nraw_cuda_entropy.cuh:42`.

## Seit dem letzten Audit
Seit dem Audit vom 15.12.2026 (Stand 1dadb8c) kamen die Korrektur für das Ziehen zwischen Bildschirmen (#57), die PRs zu den neun Funden (#58 bis #68), die Wine-Korrektur (#69) und die Vorbereitung von 2.0.1 dazu. Kein Fund ist als abgelehnt vermerkt. Der Stand ist am Code geprüft.

- **Alter Fund 1, Tests für Kategorien und VST3-Zustand:** behoben mit #63 und #65. Die dort erwähnte Doppelung der Kategorien ist geblieben (`resolve-linux-vst:198`, `src/vst3_dispatch.cpp:19`). Sie ist hier kein neuer Fund: Die beiden Listen übersetzen in verschiedene Ziele, und welche Kategorie der Starter einträgt, entscheidet allein seine eigene.
- **Alter Fund 2, Namen aus Qt:** behoben mit #61. Alle Namen stehen in `src/sites.h`, `check` prüft sie, und ein Fehlen steht im Protokoll.
- **Alter Fund 3, Tests im `Makefile`:** behoben mit #58. Ein neuer Test wird an einer Stelle eingetragen. Reste der Prüffunktion nennt Fund 4.
- **Alter Fund 4, zweiter Weg über die Grafikkarte:** behoben mit #59.
- **Alter Fund 5, neun einzelne Werte:** behoben mit #62. Nur noch eine Stelle ruft REDs Funktion, mit Test für die Reihenfolge.
- **Alter Fund 6, drei Aufgaben in der AAC-Datei:** behoben mit #64. Dabei blieb die kleine Doppelung aus Fund 4.
- **Alter Fund 7, mehrfach gebaute Hilfen:** behoben mit #66 und #67. Das Abschalten mit 0 wird jetzt an einer Stelle gelesen. Ins Protokoll schreiben es weiterhin nur AAC und das Ziehen; N-RAW und die Rahmenkorrektur bleiben stumm (`src/nev.cpp:125`, `src/nraw.cpp:52`, `src/editor_size.cpp:101`).
- **Alter Fund 8, Datei der alten DPI-Werte:** zum Teil behoben mit #60. Ein unlesbarer Wert zählt nicht mehr als 0. Der Rest ist jetzt Fund 2.
- **Alter Fund 9, überholte Beschreibungen:** behoben mit #68. Fund 5 nennt andere Stellen.

Neu sind die Funde 1 und 3 bis 5. Fund 1 und Fund 3 bestanden schon beim letzten Audit und wurden dort nicht genannt.
