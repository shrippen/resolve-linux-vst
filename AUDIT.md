# Code-Audit resolve-linux-vst, 18.12.2026, Stand 7f64258

## Urteil
Das Repo ist weiter gut wartbar. Seit dem letzten Audit kamen drei größere Teile dazu: Ton aus MKV und WebM, AAC beim Rendern und die Bibliothek, die auf der Grafikkarte Platz für klecks-key und für Resolves Encoder freihält. Das sind 28 Quelldateien mehr. Alle drei stehen in `ARCHITECTURE.md`, halten die Schichten ein und haben Tests für ihre Regeln. Die Bestandsliste ist nicht gewachsen, keine Funktion ist länger geworden. Schlechter ist ein Punkt: Die neuen Teile haben kleine Hilfen ein zweites oder drittes Mal gebaut. Dazu gehören das Ablegen der Spurbeschreibung für FFmpeg, der Zugriff auf FFmpegs Felder und die Liste der Funktionen, die in Resolve ersetzt werden. Seit dem letzten Audit wurde kein Fund behoben, die vier offenen stehen unten wieder.

## Kennzahlen
| | letztes Audit | jetzt |
|---|---|---|
| Quelldateien | 106 | 134 |
| Einträge in der Bestandsliste | 3 | 3 |
| größte Datei (Zeilen) | 619 | 629 |
| längste Funktion (Zeilen) | 153 | 153 |

Gezählt ist wie beim letzten Mal: `src/`, `tools/`, `tests/`, der Starter, `install.sh`, `start.sh` und `Makefile`. Nicht mitgezählt sind die Strukturprüfung und der FFmpeg-Patch. Die größte Datei ist jetzt `src/sites.cpp`, die längste Funktion weiterhin `Adapter::dispatch` in `src/vst3_dispatch.cpp`. Die Strukturprüfung meldet laut Auftrag 131 Dateien, keine Überschreitung und 3 Einträge in der Bestandsliste.

Die drei Einträge der Bestandsliste können bleiben. `Adapter::dispatch` ist eine lange, flache Fallunterscheidung über die Befehle von Resolve. `pluginSetting` und `ElfFile::imports` liegen knapp über der Grenze.

Grenzen dieses Audits: Der Code ist gelesen, nicht vollständig getestet. Gebaut und gelaufen sind außerhalb des Repos vier Tests ohne Resolve: `vram-rule-test`, `sound-rule-test`, `aac-export-test` und `sites-test`, alle grün. Resolve, Wine und die Grafikkarte liefen nicht.

## Funde

### 1. Die Namen der Funktionen, die in Resolves eigener Liste ersetzt werden, stehen an bis zu vier Stellen
Behoben: #90
Für AAC beim Rendern und für den Platz des Encoders tauscht die Bibliothek fünf Funktionen in Resolves Liste eingebundener Funktionen aus: `dlopen`, `__xstat`, `readdir`, `opendir` und `dlsym`. Ihre Namen stehen als Text im jeweiligen Teil und ein zweites Mal von Hand im Prüfwerkzeug `resolve-linux-vst check`. Die drei Speicherfunktionen von CUDA (`cudaMalloc` und zwei weitere) stehen sogar vierfach: in `sites.h`, in `vram.map`, als Funktionen in `vram_reserve.cpp` und noch einmal von Hand im Prüfwerkzeug. Für Qt und den Scanner hatte das vorletzte Audit genau das bemängelt. Seitdem stehen deren Namen einmal in `sites.h`, und das Prüfwerkzeug liest sie von dort.

Wer eine weitere Funktion austauscht, etwa `readdir64`, muss das Prüfwerkzeug von Hand nachziehen. Vergisst er es, meldet `check` nach einem Resolve-Update „alles passt“, obwohl der Export still ausfällt. Vorschlag: Die Namen kommen als Listen nach `sites.h`. Die Teile und das Prüfwerkzeug nehmen sie von dort, das Prüfwerkzeug geht die CUDA-Namen über `kVramFunctions` durch. Aufwand klein. Risiko gering, `sites-test` und `aac-export-test` sind da. Beleg: `src/aac_export.cpp:395`, `src/aac_export.cpp:398`, `src/vram_encoder.cpp:136`, `tools/resolve-check.cpp:190`, `tools/resolve-check.cpp:199`, `src/sites.h:127`, `src/vram.map:5`, `src/vram_reserve.cpp:467`.

### 2. Der Zugriff auf Resolves FFmpeg ist dreimal gebaut
Behoben: #88
FFmpeg ist die Bibliothek, mit der Resolve Ton liest und schreibt. Die Bibliothek greift ohne FFmpegs eigene Dateien auf deren Daten zu, über feste Abstände, die einmal in `ffmpeg60.h` stehen. Um diese Abstände herum ist aber vieles mehrfach da:

- **Feldzugriff:** Die kleine Hilfe `field`, die einen Wert an einem Abstand liest, steht gleich gebaut in drei Dateien. `aac_mov.cpp` rechnet dasselbe noch von Hand.
- **Spurbeschreibung ablegen:** FFmpeg-Speicher holen, die Beschreibung hineinkopieren, Länge eintragen. Das stand beim letzten Audit zweimal da und steht jetzt dreimal, der MKV-Teil kam dazu.
- **Nummern der Tonformate:** `sound_rule.h` schreibt FFmpegs Nummern für Sample-Formate (Zeile 60 bis 74) als nackte Zahlen. Eine davon (8 = Gleitkomma getrennt je Kanal) steht schon als Konstante in `ffmpeg60.h`. Laut `ARCHITECTURE.md` stehen alle von FFmpeg 6.0 abhängigen Nummern in `ffmpeg60.h`.
- **Kennung „aac “:** Sie steht zweimal, in `sound_rule.h` und in `aac_export.cpp`.

Bringt Resolve ein neues FFmpeg, soll `ffmpeg60.h` die eine Stelle sein, die man anpasst. Heute muss man außerdem drei Ablageschritte und eine Formattabelle finden. Vorschlag: `field` und eine Funktion zum Ablegen der Spurbeschreibung kommen nach `ffmpeg60.h` oder in eine kleine Datei daneben. Die Formatnummern werden dort Konstanten, `aac_export.cpp` nimmt die Kennung aus `sound_rule.h`. Aufwand klein. Risiko mittel: Die reinen Regeln haben Tests (`sound-rule-test`, `aac-test`). Ob Import, MKV-Ton und Rendern danach noch gehen, zeigt nur ein Versuch in Resolve. Beleg: `src/aac_encoder.cpp:16`, `src/aac_render.cpp:24`, `src/sound_mkv.cpp:267`, `src/aac_mov.cpp:233`, `src/aac_mov.cpp:268`, `src/aac_render.cpp:50`, `src/sound_mkv.cpp:344`, `src/sound_rule.h:57`, `src/ffmpeg60.h:34`, `src/sound_rule.h:22`, `src/aac_export.cpp:39`.

### 3. Die Datei mit den alten DPI-Werten wird weiter nach zwei Regeln gelesen (offen aus dem letzten Audit, Fund 2)
Behoben: #89
Die Wine-DPI ist die Bildschirmauflösung, die Wine einem Windows-Plugin meldet. Den Wert vor Resolve merkt sich die Bibliothek in einer Datei, ein Werkzeug stellt ihn danach wieder her. Bibliothek und Werkzeug gehen die Datei mit zwei verschiedenen Schleifen durch. Die beiden widersprechen sich weiterhin in zwei Fällen:

- **Die letzte Zeile ist nicht abgeschlossen:** Die Bibliothek hält den Wert für gemerkt, das Werkzeug übergeht ihn. Der alte Wert kommt dann nicht zurück.
- **Eine Zeile ist beschädigt:** Die Bibliothek übergeht sie, das Werkzeug behält sie. Die Meldung „not reset“ kommt dann bei jedem Start.

Seit dem letzten Audit hat sich der Code nicht geändert. Wer das Format ändert, muss beide Schleifen kennen. Vorschlag: Eine Funktion zerlegt die Datei in gültige Einträge, beide Seiten benutzen sie. Das ändert das Verhalten, also ein eigener PR. Aufwand klein. Risiko gering, ein Test ist da und muss mit geändert werden. Beleg: `src/wine_restore.h:75`, `src/wine_restore.h:80`, `src/wine_restore.h:99`, `src/wine_restore.h:104`, `tools/wine-dpi-restore.cpp:44`, `tests/wine-restore-test.cpp:79`.

### 4. Eine Zahl der Grafikkarten-Bibliothek steht weiter in zwei Dateien (offen aus dem letzten Audit, Fund 3)
Behoben: #91
Die Grafikkarte rechnet beim N-RAW-Dekodieren in Gruppen von 256 gleichzeitigen Arbeitern. Diese Zahl steht im steuernden Teil und im Programm für die Karte. Verbunden sind beide Stellen nur durch einen Kommentar.

Wer die Zahl nur an einer Stelle ändert, baut ohne Fehlermeldung eine Bibliothek, die Teile des Bildes falsch rechnet. Vorschlag: Die Zahl kommt nach `nraw_gpu.h`, wo die übrigen gemeinsamen Zahlen schon stehen. Aufwand klein. Risiko gering, prüfbar mit `make nraw-test` auf dem Rechner des Eigentümers. Beleg: `src/nraw_cuda.cpp:46`, `src/nraw_cuda.cpp:530`, `src/nraw_cuda.cpp:532`, `src/nraw_cuda_entropy.cuh:19`.

### 5. Die Datei der VRAM-Reserve macht fünf Dinge, und die Absprache mit klecks-key ist auf zwei Dateien verteilt
Behoben: #92
`vram_reserve.cpp` (480 Zeilen) tut fünf Dinge:

- Sie fängt Resolves Speicheranfragen an die Grafikkarte ab.
- Sie liest die Reserve-Datei von klecks-key.
- Sie fragt den Grafiktreiber, wie viel klecks-key schon belegt.
- Sie steuert das Polster für den Encoder.
- Sie entscheidet, wann klecks-key die Karte verlassen soll.

Was klecks-key betrifft, liegt auf zwei Dateien verteilt. Der Ordner `$XDG_RUNTIME_DIR/klecks-key` und die Reserve-Datei stehen in `vram_reserve.cpp`. Der Name `key.sock` und die Frage „park“ stehen in `key_service.cpp`. Laut `ARCHITECTURE.md` ist `key_service.*` der Teil, der mit klecks-key spricht. Die Abfrage, auf welcher Karte Resolve gerade arbeitet, steht zudem zweimal in derselben Datei.

Ändert klecks-key seinen Ordner oder das Format der Reserve, muss man beide Dateien kennen. Wer die Regel für Absagen ändern will, liest sich durch das Treiberlesen hindurch. Vorschlag: Alles über klecks-key (Ordner, Reserve-Datei, belegter Speicher, Bitte zu gehen) kommt nach `key_service.*`. `vram_reserve.cpp` behält das Abfangen und die Entscheidung. Aufwand mittel. Risiko gering: `tests/vram-hook-test.sh` prüft Reserve, Encoder und das Verlassen der Karte mit einer nachgebauten CUDA-Bibliothek. Beleg: `src/vram_reserve.cpp:102`, `src/vram_reserve.cpp:116`, `src/vram_reserve.cpp:137`, `src/vram_reserve.cpp:148`, `src/vram_reserve.cpp:254`, `src/vram_reserve.cpp:326`, `src/key_service.cpp:70`, `ARCHITECTURE.md:37`.

### 6. Den Eintrag einer eingebundenen Funktion findet das Repo auf zwei Wegen, und `sites.cpp` wächst mit jedem Teil
Behoben: #96 (zwei Suchen bleiben, in `elf_file.cpp`: Speicher für das laufende Programm, Datei für geladene Bibliotheken; Grund im PR)
Für AAC beim Rendern kam `replaceImport` in `patch.cpp` dazu. Die Funktion sucht in Resolves Liste eingebundener Funktionen den Eintrag zu einem Namen. Genau das tut `ElfFile::importSlot` in `sites.cpp` schon, dort aus der Datei statt aus dem Speicher. Die VRAM-Bibliothek benutzt beide Wege nebeneinander. `sites.cpp` hat außerdem zwei Aufgaben: die Byte-Muster für Resolve und ein allgemeiner Leser für Programmdateien (ELF), etwa 200 Zeilen. Mit dem MKV-Teil ist die Datei auf 629 Zeilen gewachsen, die Grenze liegt bei 800.

Ändert Resolve die Art, wie es Funktionen einbindet, sind zwei Suchen anzupassen. Der nächste größere Teil mit Mustern bringt `sites.cpp` an die Grenze. Vorschlag: Das Lesen von Programmdateien (`ElfFile`, `runningImage`, `loadedImage`) kommt in eine eigene Datei unter `sites`. `replaceImport` sucht den Eintrag über diese Datei und schreibt dann nur noch. Aufwand mittel. Risiko gering, `sites-test`, `patch-test` und `aac-export-test` decken beide Wege ab. Beleg: `src/patch.cpp:284`, `src/patch.cpp:315`, `src/sites.cpp:173`, `src/sites.cpp:199`, `src/sites.cpp:305`, `src/vram_reserve.cpp:444`, `src/vram_encoder.cpp:136`.

### 7. Zwei Bibliotheken werden am gemeinsamen Bauschema vorbei gebaut
Behoben: #93
Das `Makefile` hat ein Schema: Jedes Programm wird aus Einzelteilen gebaut, und der Compiler merkt sich selbst, welche Dateien eingebunden sind. Die VRAM-Bibliothek und die CUDA-Bibliothek gehen daran vorbei; ihre Linker-Einstellungen sind dreimal von Hand abgeschrieben. Nur bei der VRAM-Bibliothek sind die eingebundenen Dateien von Hand aufgezählt, die Liste stimmt heute. `tests/vram-hook-test.sh` baut die Testprogramme noch einmal mit eigenen Befehlen.

Bindet `vram_reserve.cpp` künftig eine neue Datei ein, ohne dass jemand sie in `Makefile:108` einträgt, baut `make` nach deren Änderung nicht neu. Der Test läuft dann gegen eine veraltete Bibliothek. Eine neue Linker-Einstellung muss an drei Stellen stehen. Vorschlag: Die VRAM-Bibliothek kommt in das Schema (`PROGRAM`, mit eigener Exportliste), die gemeinsamen Linker-Einstellungen in eine Variable. Aufwand klein. Risiko gering, `make test` baut und prüft sie. Beleg: `Makefile:7`, `Makefile:89`, `Makefile:107`, `Makefile:108`, `Makefile:110`, `tests/vram-hook-test.sh:13`.

### 8. Kleine Hilfen der Tests sind weiter doppelt, eine mehr als zuvor (offen aus dem letzten Audit, Fund 4)
Behoben: #94
`tests/expect.h` bietet die Prüffunktion der Tests. Drei Tests haben trotzdem eine eigene Fassung, der neue `vram-rule-test` kam dazu. Die Funktion `tempBase` für Testordner steht weiter zweimal, mit gleichem Kommentar. Den AAC-Teil des alten Funds übernimmt hier Fund 2.

Wer die Ausgabe der Tests ändert, muss alle Kopien finden. Vorschlag: `tempBase` in eine gemeinsame Datei in `tests/`, die drei Tests auf `expect.h`. Aufwand klein. Risiko keines. Beleg: `tests/vram-rule-test.cpp:10`, `tests/nraw-curves-test.cpp:10`, `tests/nraw-decision-test.cpp:13`, `tests/plugin-conf-test.cpp:24`, `tests/wine-hold-test.cpp:26`.

### 9. Beschreibungen hinken nach, kleine Reste liegen herum (offen aus dem letzten Audit, Fund 5, ergänzt)
Behoben: #95
- `ARCHITECTURE.md` und `wine_reg.h` sagen weiter, `wine_reg` lese, schreibe und lösche nur den DPI-Wert. Seit #69 startet die Datei auch ein kleines Wine-Programm.
- `RESOLVE_FX_CONFIG` stellt den Ort von Resolves Plugin-Liste um und fehlt weiter in der README. `REVIEW.md` zählt das als Fehler.
- Neu: Die Liste der Tests in `ARCHITECTURE.md` nennt den Test der VRAM-Bibliothek mit nachgebauter CUDA-Bibliothek (`vram-hook-test.sh`) nicht, obwohl `make test` ihn ausführt.
- Zwei Namen im Programm für die Grafikkarte benutzt niemand: `KINDS` und `F_LAYOUT`. Ebenso zwei Zahlen der VST2-Schnittstelle, `kVstParameterUsesFloatStep` und `kVstParameterSupportsDisplayIndex`.

Wer den Beschreibungen glaubt, sucht an der falschen Stelle oder übersieht einen Test. Vorschlag: die Sätze ergänzen, die Variable beschreiben, die Reste entfernen. Aufwand klein. Risiko keines. Beleg: `ARCHITECTURE.md:26`, `ARCHITECTURE.md:47`, `src/wine_reg.h:1`, `resolve-linux-vst:205`, `Makefile:150`, `src/nraw_cuda_entropy.cuh:33`, `src/nraw_cuda_entropy.cuh:40`, `src/vst2.h:101`, `src/vst2.h:102`.

## Seit dem letzten Audit
Seit dem Audit vom 15.12.2026 (Bericht in 0d6ca70) sind gemergt: #76 (Resolve 21.2.2 als getestet), #81 (Platz für klecks-key auf der Grafikkarte), #82 (N-RAW in 8K), #83 (Ton aus MKV, WebM und MP4), #84 (AAC beim Rendern) sowie #85 und #86 (Platz für Resolves Encoder). Keiner davon behebt einen Fund. Kein Fund ist als abgelehnt vermerkt. Der Stand ist am Code geprüft.

- **Alter Fund 1, Starter löscht den Plugin-Ordner:** behoben mit #70, vor dem letzten Bericht. `tests/link-test.sh` läuft in `make test`.
- **Alter Fund 2, Datei der alten DPI-Werte:** offen, unverändert, jetzt Fund 3.
- **Alter Fund 3, Zahl 256 an zwei Stellen:** offen, jetzt Fund 4. Die Zeilen in `nraw_cuda.cpp` haben sich durch #82 verschoben, die Doppelung ist geblieben.
- **Alter Fund 4, doppelte kleine Hilfen:** offen. Der Teil zu den Tests ist jetzt Fund 8 und um `vram-rule-test` gewachsen. Der Teil zum Ablegen der AAC-Beschreibung ist in Fund 2 aufgegangen, mit einer dritten Kopie im MKV-Teil.
- **Alter Fund 5, überholte Beschreibungen und Reste:** offen, jetzt Fund 9, ergänzt um die Liste der Tests.

Neu sind die Funde 1, 2, 5, 6 und 7. Alle stammen aus den PRs seit dem letzten Audit (#81 bis #86).
