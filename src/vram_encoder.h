// Was Resolve für den Hardware-Encoder der Grafikkarte (NVENC) am Speicherpool vorbei belegt
// (vram_encoder.cpp).
#pragma once

#include <cstddef>

// Gibt Speicher her, der sofort frei ist: mindestens so viele Bytes, oder was noch da ist. Rückgabe: wie viele.
using GiveMemory = size_t (*)(size_t bytes);

// Ruft `need` mit den Bytes, die gleich frei sein müssen, dann NVIDIAs Funktion, dann `done` mit
// denselben Bytes; für Bildpuffer vorher `give`, solange das etwas hergibt. Nur für Aufrufe aus dem Hauptprogramm. false, wenn es dlsym nicht einbindet.
bool watchEncoder(void (*need)(size_t bytes), void (*done)(size_t bytes), GiveMemory give);
