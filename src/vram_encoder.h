// Was Resolve für den Hardware-Encoder der Grafikkarte (NVENC) am Speicherpool vorbei belegt
// (vram_encoder.cpp).
#pragma once

#include <cstddef>

// Ruft `need` mit den Bytes, die gleich frei sein müssen, dann NVIDIAs Funktion, dann `done` mit
// denselben Bytes. Nur für Aufrufe aus dem Hauptprogramm. false, wenn es dlsym nicht einbindet.
bool watchEncoder(void (*need)(size_t bytes), void (*done)(size_t bytes));
