// Ein Polster auf der Grafikkarte: Speicher, den die Bibliothek selbst belegt und erst hergibt,
// wenn Resolves Encoder ihn braucht (Grund in vram_reserve.cpp).
#pragma once

#include <cstddef>

// Was das Polster von CUDA braucht. `use` macht die Karte zu der des rufenden Threads.
struct BallastCard {
    bool (*use)(int device);
    bool (*memory)(size_t *free, size_t *total);
    void *(*take)(size_t size); // null: voll
    void (*give)(void *memory);
    size_t (*keep)(); // was ein anderes Programm auf dieser Karte noch braucht: Das bleibt frei
};

// Füllt das Polster auf der Karte `device` im Hintergrund und nach jedem Verbrauch wieder. Nur der erste Aufruf zählt.
void startBallast(const BallastCard &card, int device);

// Gibt mindestens `size` Bytes her, oder alles, was noch da ist, und wartet, bis sie frei sind. Rückgabe: wie viele.
size_t giveBallast(size_t size);

// Was am vollen Polster fehlt, 0 vor startBallast.
size_t missingBallast();
