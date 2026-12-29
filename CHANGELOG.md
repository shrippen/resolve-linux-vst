# Changelog

The release notes of resolve-linux-vst, newest first. Each section is the text of the release on
Gitea and GitHub and of its entry in `#changes` on the landing page (`docs/index.html`).

## [2.2.0] — 2026-12-29

### English

The Tangent Ripple works as a control panel in DaVinci Resolve on Linux.

#### New
- **Tangent Ripple.** Resolve on Linux knows Tangent's Element and Wave, but not the Ripple. Now its trackballs and dials move lift, gamma and gain in the Color page, the key pairs reset a ball or a dial, A switches the current node off and on, B is undo. Plug it in, then choose **Tangent Devices Ripple** in Preferences → System → Control Panels. `RESOLVE_LINUX_VST_RIPPLE=0` switches it off.

#### Note
- Before the first use, Linux has to let your user read the Ripple; the [README](https://github.com/shrippen/resolve-linux-vst#tangent-ripple) has the two commands.
- The entry is listed only while the Ripple is plugged in. Resolve treats it as Blackmagic's Micro Color Panel; a real one on USB goes first, and the Ripple is then not listed.
- Tested with DaVinci Resolve Studio 21.2.2.

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v2.1.0...v2.2.0

### Deutsch

Das Tangent Ripple geht unter Linux als Bedienpult in DaVinci Resolve.

#### Neu
- **Tangent Ripple.** Resolve kennt unter Linux Tangents Element und Wave, aber nicht das Ripple. Jetzt bewegen seine Kugeln und Regler Lift, Gamma und Gain auf der Color-Seite, die Tastenpaare setzen Kugel oder Regler zurück, A schaltet den aktuellen Node aus und ein, B macht rückgängig. Anstecken, dann unter Einstellungen → System → Control Panels **Tangent Devices Ripple** wählen. `RESOLVE_LINUX_VST_RIPPLE=0` schaltet es ab.

#### Hinweis
- Vor dem ersten Mal muss Linux deinem Benutzer erlauben, das Ripple zu lesen; die zwei Befehle stehen in der [README](https://github.com/shrippen/resolve-linux-vst#tangent-ripple).
- Der Eintrag steht nur in der Liste, solange das Ripple angesteckt ist. Resolve behandelt es wie Blackmagics Micro Color Panel; ein echtes am USB hat Vorrang, das Ripple steht dann nicht in der Liste.
- Getestet mit DaVinci Resolve Studio 21.2.2.

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v2.1.0...v2.2.0

## [2.1.0] — 2026-12-18

### English

Resolve shares the graphics card: renders with the NVIDIA encoder and the CorridorKey keying plug-in find room on a full card. Also 8K N-RAW decoding, AAC for renders and sound from more formats.

#### New
- **Room on the graphics card.** Resolve keeps all GPU memory it once used. While the keying service [klecks-key](https://github.com/shrippen/Klecks-Key) runs, Resolve now gives back what the service needs, so CorridorKey no longer refuses frames on a full card. The first frame after a start may still be refused a few times.
- **Renders on a full card.** H.265 NVIDIA renders (and H.264, which takes the same path, untested) stopped with "Cannot find appropriate codec for encoding the video frame" or "Failed to encode the video frame". A sixteenth of the card (1.5 GB of 24) is now kept for the encoder; klecks-key's idle model leaves the card when that is not enough. Measured: with 12 GB taken by other programs, 0 of 24 renders stopped instead of 7. `RESOLVE_LINUX_VST_VRAM=0` switches both off.
- **AAC for renders.** MP4 and QuickTime list AAC as audio codec, without an extra plug-in. `RESOLVE_LINUX_VST_AAC=0` switches it off.

#### Improved
- **8K N-RAW** (8268×4652) is decoded by resolve-linux-vst too, on the card in about 24 ms per frame; until now it always went to RED's decoder. The first three frames of each size are still compared with RED's.
- **Sound from more formats.** MKV and WebM clips with AAC, Opus, E-AC-3, DTS, MP2 or ALAC, and AC-3 or E-AC-3 in MP4 and MOV, had no sound. They play now.

#### Fixed
- AC-3 in MKV was played 1.6 times too loud and distorted; tracks that start before 0 lost their first half second; a sound track was missing at random; AAC 5.1 in MP4 and MOV had its channels swapped; after a jump, the start of AAC in MP4 was cut off.
- Plug-ins' Wine scaling: `wine-dpi-restore` skipped a last line without line end and kept damaged lines, so "not reset" came at every start.
- Building from source: `make LDFLAGS=…` dropped the main library's export list.

#### Note
- The room on the card needs klecks-key's current version (its main branch, from 18.12.2026); with an older one, CorridorKey gets no room and klecks-key's model does not leave the card for the encoder.
- Tested with DaVinci Resolve Studio 21.2.2.
- With the encoder's room, Resolve has 1.5 GB less on the card also when it is not rendering.
- Keying continuously while an 8K render runs can still stop a render now and then.

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v2.0.1...v2.1.0

### Deutsch

Resolve teilt die Grafikkarte: Renders mit dem NVIDIA-Encoder und das Keying-Plugin CorridorKey finden Platz auf einer vollen Karte. Dazu 8K-N-RAW, AAC für Renders und Ton aus mehr Formaten.

#### Neu
- **Platz auf der Grafikkarte.** Resolve behält allen Grafikspeicher, den es einmal benutzt hat. Läuft der Keying-Dienst [klecks-key](https://github.com/shrippen/Klecks-Key), gibt Resolve jetzt her, was der Dienst braucht; CorridorKey lehnt auf voller Karte keine Bilder mehr ab. Das erste Bild nach dem Start kann noch einige Male abgelehnt werden.
- **Renders auf voller Karte.** Renders mit H.265 NVIDIA (und H.264, gleicher Weg, ungetestet) brachen mit „Cannot find appropriate codec for encoding the video frame“ oder „Failed to encode the video frame“ ab. Jetzt bleibt ein Sechzehntel der Karte (1,5 von 24 GB) für den Encoder frei; reicht das nicht, räumt klecks-key sein ruhendes Modell von der Karte. Gemessen: Mit 12 GB durch andere Programme brachen 0 von 24 Renders ab statt 7. `RESOLVE_LINUX_VST_VRAM=0` schaltet beides ab.
- **AAC für Renders.** MP4 und QuickTime bieten AAC als Audio-Codec an, ohne zusätzliches Plugin. `RESOLVE_LINUX_VST_AAC=0` schaltet es ab.

#### Verbessert
- **8K-N-RAW** (8268×4652) dekodiert jetzt auch resolve-linux-vst, auf der Karte in rund 24 ms je Bild; bisher ging es immer an REDs Decoder. Die ersten drei Bilder jeder Größe werden weiter mit RED verglichen.
- **Ton aus mehr Formaten.** MKV- und WebM-Clips mit AAC, Opus, E-AC-3, DTS, MP2 oder ALAC sowie AC-3 und E-AC-3 in MP4 und MOV blieben stumm. Sie spielen jetzt.

#### Behoben
- AC-3 in MKV klang 1,6-mal zu laut und verzerrt; Spuren, die vor 0 beginnen, verloren ihre erste halbe Sekunde; eine Tonspur fehlte zufällig; bei AAC 5.1 in MP4 und MOV waren Kanäle vertauscht; nach einem Sprung fehlte bei AAC in MP4 der Anfang.
- Wine-Skalierung der Plugins: `wine-dpi-restore` übersprang eine letzte Zeile ohne Zeilenende und behielt beschädigte Zeilen, „not reset“ kam darum bei jedem Start.
- Bauen aus dem Quelltext: `make LDFLAGS=…` verwarf die Exportliste der Hauptbibliothek.

#### Hinweis
- Der Platz auf der Karte braucht die aktuelle Fassung von klecks-key (Zweig main, Stand 18.12.2026); mit einer älteren bekommt CorridorKey keinen Platz, und klecks-keys Modell räumt die Karte nicht für den Encoder.
- Getestet mit DaVinci Resolve Studio 21.2.2.
- Durch den Platz für den Encoder hat Resolve 1,5 GB weniger auf der Karte, auch wenn es nicht rendert.
- Wird während eines 8K-Renders ununterbrochen gekeyt, kann ein Render noch vereinzelt abbrechen.

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v2.0.1...v2.1.0

## [2.0.1] — 2026-12-15

### English

Dual Screen works on scaled displays: effects, sounds and clips can be dragged from one Resolve window to the other.

#### Improved
- `resolve-linux-vst check` also tests the functions for the editor scale and for dragging. If one is missing after a Resolve update, the log says so; until now plug-in windows just had the wrong size.

#### Fixed
- Dragging between Resolve's windows on two scaled screens showed the forbidden cursor, because Resolve's Qt computed the mouse position with the wrong screen. `RESOLVE_LINUX_VST_DRAG=0` switches the correction off.
- A damaged line in the file of previous Wine DPI values counted as 0, so the old value was not restored. It is now skipped and the current value is remembered.
- With Wine 9.22 or later, iZotope editors stayed small when Resolve started the first Wine session, because Wine took the lowered DPI as its base. The base is now set before the DPI changes.
- With `RESOLVE_LINUX_VST_LINKS` set to a folder of your own, the launcher deleted its contents on the first start. It now stops with a message if the folder is not empty and it did not create it. A folder it already uses is still rebuilt when the plug-ins change, so keep your own files out of it.

#### Note
- Plug-in windows under Wine 9.22 or later also need a fix in yabridge: with yabridge 5.1.1, mouse clicks land in the wrong place. Until a fixed yabridge is out, stay with Wine 9.21. There, iZotope editors ignore the mouse on screens left of or above the main one.

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v2.0.0...v2.0.1

### Deutsch

Dual Screen geht auch auf skalierten Bildschirmen: Effekte, Töne und Clips lassen sich von einem Resolve-Fenster ins andere ziehen.

#### Verbessert
- `resolve-linux-vst check` prüft auch die Funktionen für die Editorgröße und das Ziehen. Fehlt eine nach einem Resolve-Update, steht es im Log; bisher hatten Plugin-Fenster dann nur die falsche Größe.

#### Behoben
- Beim Ziehen zwischen Resolves Fenstern auf zwei skalierten Bildschirmen erschien das Verbotszeichen, weil Resolves Qt die Mausposition mit dem falschen Bildschirm berechnete. `RESOLVE_LINUX_VST_DRAG=0` schaltet die Korrektur ab.
- Eine beschädigte Zeile in der Datei der alten Wine-DPI-Werte zählte als 0, der alte Wert kam dann nicht zurück. Sie wird jetzt übergangen und der aktuelle Wert neu gemerkt.
- Mit Wine ab 9.22 blieben iZotope-Fenster klein, wenn Resolve die erste Wine-Sitzung startete, weil Wine die abgesenkte DPI als Basis nahm. Die Basis steht jetzt fest, bevor sich die DPI ändert.
- Zeigte `RESOLVE_LINUX_VST_LINKS` auf einen eigenen Ordner, löschte der Starter beim ersten Start dessen Inhalt. Jetzt bricht er mit einer Meldung ab, wenn der Ordner nicht leer ist und nicht von ihm stammt. Einen Ordner, den er schon benutzt, baut er bei geänderten Plugins weiter neu; eigene Dateien gehören nicht hinein.

#### Hinweis
- Plugin-Fenster unter Wine ab 9.22 brauchen zusätzlich eine Korrektur in yabridge: Mit yabridge 5.1.1 landen Mausklicks an der falschen Stelle. Bis ein korrigiertes yabridge erscheint, bei Wine 9.21 bleiben. Dort reagieren iZotope-Fenster auf Bildschirmen links vom oder über dem Hauptbildschirm nicht auf die Maus.

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v2.0.0...v2.0.1

## [2.0.0] — 2026-11-27

### English

Nikon N-RAW clips play and export faster: resolve-linux-vst now decodes the frames itself, on an NVIDIA graphics card, instead of leaving them to the RED decoder on the CPU. The picture is identical to RED's, bit for bit.

#### New
- Own N-RAW decoder, on by default. On an NVIDIA card (Turing or newer, driver 525 or newer) a frame takes about 5 ms and little CPU time; RED needs about 11 ms on all cores. Without a card it runs on the CPU. Export of 4.1K N-RAW to ProRes 422 UHD on a Ryzen 9 3900X with an RTX 3090: 45 to 55 instead of 35 to 40 frames per second.
- RED's colour processing and the Camera RAW settings stay as they are: only the step that unpacks a frame is replaced.
- Safety net: the first frames and every 500th are also decoded by RED and compared. On any difference, error or unknown format RED decodes again, and the log says why.

#### Note
- `RESOLVE_LINUX_VST_NRAW_DECODE=0` leaves N-RAW decoding to RED, as in 1.x.
- Tested with one camera format (4.1K, 25p). Other formats are checked against RED in the same way.

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v1.1.1...v2.0.0

### Deutsch

Nikon-N-RAW-Clips laufen und exportieren schneller: resolve-linux-vst dekodiert die Bilder jetzt selbst, auf einer NVIDIA-Grafikkarte, statt sie dem RED-Decoder auf der CPU zu überlassen. Das Bild ist mit dem von RED identisch, Bit für Bit.

#### Neu
- Eigener N-RAW-Decoder, standardmäßig an. Auf einer NVIDIA-Karte (ab Turing, Treiber ab 525) braucht ein Bild etwa 5 ms und wenig CPU-Zeit; RED braucht etwa 11 ms auf allen Kernen. Ohne Karte läuft er auf der CPU. Export von 4.1K-N-RAW nach ProRes 422 UHD auf einem Ryzen 9 3900X mit RTX 3090: 45 bis 55 statt 35 bis 40 Bilder je Sekunde.
- REDs Farbverarbeitung und die Camera-RAW-Einstellungen bleiben, wie sie sind: ersetzt wird nur der Schritt, der ein Bild auspackt.
- Sicherheitsnetz: Die ersten Bilder und jedes 500. dekodiert zusätzlich RED zum Vergleich. Bei jeder Abweichung, jedem Fehler und jedem unbekannten Format dekodiert wieder RED, und das Log nennt den Grund.

#### Hinweis
- `RESOLVE_LINUX_VST_NRAW_DECODE=0` überlässt das Dekodieren RED, wie in 1.x.
- Getestet mit einem Kameraformat (4.1K, 25p). Andere Formate werden genauso gegen RED geprüft.

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v1.1.1...v2.0.0

## [1.1.1] — 2026-11-16

### English

VST3 plug-ins with stepped controls (mode selectors, switches with several positions) tell Resolve their steps correctly.

#### Improved
- If AAC cannot adjust Resolve, the log now says why.

#### Fixed
- A VST3 control with a fixed number of positions told Resolve to move in fractional steps of size 0, so Resolve did not know where its positions were. It now reports whole-number positions from 0 to the last one.
- `./install.sh --source` failed with "Permission denied" because the script was not executable.

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v1.1.0...v1.1.1

### Deutsch

VST3-Plugins mit gestuften Reglern (Moduswahl, Schalter mit mehreren Stellungen) melden Resolve ihre Stufen richtig.

#### Verbessert
- Kann AAC Resolve nicht anpassen, nennt das Log jetzt den Grund.

#### Behoben
- Ein VST3-Regler mit fester Zahl an Stellungen sagte Resolve, er bewege sich in Bruchteil-Schritten der Größe 0; Resolve wusste so nicht, wo seine Stellungen liegen. Er meldet jetzt ganzzahlige Stellungen von 0 bis zur letzten.
- `./install.sh --source` scheiterte mit „Permission denied“, weil das Skript nicht ausführbar war.

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v1.1.0...v1.1.1

## [1.1.0] — 2026-11-16

### English

Windows plug-ins through yabridge fill their editor windows again and can be used. Tested with DaVinci Resolve Studio 21.2.

#### New
- `wine-dpi = prefix` in `plugins.conf` keeps the Wine prefix's own DPI; built in for Waves
- `resolve-linux-vst restore` also stops processes left on yabridge plug-in group sockets

#### Fixed
- Waves and iZotope editors drew only about three quarters of their window, offset to the top left, and clicks missed, whenever the Wine prefix's own DPI was not 240. Wine scales a plug-in window by the DPI its Wine session started with divided by the DPI of the plug-in; the scale is now computed from the prefix's own DPI instead of an assumed 240, and stays right when a Wine session ends and a new one starts.
- After Resolve had been closed, Waves plug-ins could fail to load ("Another process is already listening on this group's socket"): `WavesLocalServer.exe` kept the Waves group's socket. The launcher now stops such leftovers before Resolve starts and after it exits.

#### Note
- Remove a `wine-dpi` line you added under `[WaveShell*]` in `plugins.conf` as a workaround; the built-in setting now fits every prefix.
- Resolve's automation button in a plug-in window has no effect on VST plug-ins: Resolve implements it only for its own Fairlight FX.
- The library changes the Wine DPI only when Resolve is started through `resolve-linux-vst`, which sets it back afterwards. `build/editor-test` needs `RESOLVE_LINUX_VST_WINE_RESTORE` for it (see README).

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v1.0.2...v1.1.0

### Deutsch

Windows-Plugins über yabridge füllen ihre Editorfenster wieder und lassen sich bedienen. Getestet mit DaVinci Resolve Studio 21.2.

#### Neu
- `wine-dpi = prefix` in `plugins.conf` behält die eigene DPI des Wine-Prefix; eingebaut für Waves
- `resolve-linux-vst restore` beendet auch Prozesse, die auf Sockets von yabridge-Plugingruppen zurückgeblieben sind

#### Behoben
- Editoren von Waves und iZotope zeichneten nur etwa drei Viertel ihres Fensters, nach oben links versetzt, und Klicks gingen daneben, sobald die eigene DPI des Wine-Prefix nicht 240 war. Wine vergrößert ein Plugin-Fenster mit der DPI, mit der seine Wine-Sitzung startete, geteilt durch die DPI des Plugins; gerechnet wird jetzt mit der eigenen DPI des Prefix statt mit angenommenen 240, und das bleibt richtig, wenn eine Wine-Sitzung endet und eine neue startet.
- Nach dem Beenden von Resolve ließen sich Waves-Plugins teils nicht laden („Another process is already listening on this group's socket“): `WavesLocalServer.exe` hielt den Socket der Waves-Gruppe. Der Starter beendet solche Reste jetzt vor dem Start von Resolve und nach dessen Ende.

#### Hinweis
- Eine `wine-dpi`-Zeile, die du als Notlösung unter `[WaveShell*]` in `plugins.conf` eingetragen hast, wieder entfernen; die eingebaute Einstellung passt jetzt zu jedem Prefix.
- Der Automationsknopf in Resolves Plugin-Fenster wirkt bei VST-Plugins nicht: Resolve setzt ihn nur für seine eigenen Fairlight-FX um.
- Die Bibliothek ändert die Wine-DPI nur, wenn Resolve über `resolve-linux-vst` startet, der sie danach zurücksetzt. `build/editor-test` braucht dafür `RESOLVE_LINUX_VST_WINE_RESTORE` (siehe README).

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v1.0.2...v1.1.0

## [1.0.2] — 2026-10-27

### English

MiniMeters no longer takes Resolve down when its editor opens.

#### Fixed
- MiniMeters crashed Resolve when its editor opened in a project saved before the editor had ever been open (Audio-Server: every time a project was reopened). Plug-in requests for a window size of 0 are now dropped.

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v1.0.1...v1.0.2

### Deutsch

MiniMeters reißt Resolve beim Öffnen seines Editors nicht mehr mit.

#### Behoben
- MiniMeters brachte Resolve zum Absturz, wenn sich sein Editor in einem Projekt öffnete, das gespeichert wurde, bevor der Editor je offen war (Audio-Server: bei jedem erneuten Öffnen eines Projekts). Fenstergrößen von 0 aus Plugins werden jetzt ausgelassen.

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v1.0.1...v1.0.2

## [1.0.1] — 2026-10-27

### English

License housekeeping for the bundled components and a more reliable source download.

#### Fixed
- The archive now contains the license texts of FFmpeg (LGPL-2.1) and Steinberg's VST3 interfaces (MIT); the FFmpeg sources of the AAC decoder are attached to the release
- Building from source falls back to a mirror when ffmpeg.org is unreachable

All changes: https://github.com/shrippen/resolve-linux-vst/compare/v1.0.0...v1.0.1

### Deutsch

Lizenzpflege für die mitgelieferten Komponenten und ein zuverlässigerer Quellen-Download.

#### Behoben
- Das Archiv enthält jetzt die Lizenztexte von FFmpeg (LGPL-2.1) und Steinbergs VST3-Schnittstellen (MIT); die FFmpeg-Quellen des AAC-Decoders hängen am Release
- Der Bau aus den Quellen weicht auf einen Spiegel aus, wenn ffmpeg.org nicht erreichbar ist

Alle Änderungen: https://github.com/shrippen/resolve-linux-vst/compare/v1.0.0...v1.0.1

## [1.0.0] — 2026-10-27

### English

The first public release: plug-ins, AAC and N-RAW for DaVinci Resolve Studio 21.1.1 on Linux, with an installer and a self-check for Resolve updates.

#### New
- VST2 loader and VST3 adapter, so plug-ins appear in the Fairlight effects library at all
- Plug-in categories, HiDPI editor sizes and Wine DPI per plug-in
- AAC import for MP4, MOV and M4A, and complete AAC renders that browsers play
- Nikon N-RAW through Resolve's RED decoder
- `resolve-linux-vst check`: after a Resolve update it shows which hooks still match

#### Note
- Tested with Resolve Studio 21.1.1. Always start Resolve through `resolve-linux-vst`; otherwise its scanner marks all plug-ins as failed (`resolve-linux-vst rescan` fixes that).

### Deutsch

Die erste öffentliche Version: Plugins, AAC und N-RAW für DaVinci Resolve Studio 21.1.1 unter Linux, mit Installer und Selbstprüfung für Resolve-Updates.

#### Neu
- VST2-Lader und VST3-Adapter, damit Plugins überhaupt in der Fairlight-Effektbibliothek erscheinen
- Plugin-Kategorien, Editorgrößen bei HiDPI und Wine-DPI je Plugin
- AAC-Import für MP4, MOV und M4A und vollständige AAC-Renders, die Browser abspielen
- Nikon N-RAW über Resolves RED-Decoder
- `resolve-linux-vst check`: zeigt nach einem Resolve-Update, welche Einhängepunkte noch passen

#### Hinweis
- Getestet mit Resolve Studio 21.1.1. Resolve immer über `resolve-linux-vst` starten; sonst markiert sein Scanner alle Plugins als fehlerhaft (`resolve-linux-vst rescan` behebt das).
