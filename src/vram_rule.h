// VRAM-Reserve: die reinen Regeln (Hintergrund in vram_reserve.cpp). Eigene Datei, damit
// tests/vram-rule-test.cpp sie ohne CUDA und ohne Resolve baut.
#pragma once

#include <cstddef>
#include <cstdio>

constexpr size_t kMiB = 1024 * 1024;

// Was ein anderes Programm auf der Karte braucht: "<PID> <MiB> <PCI-Adresse>",
// z. B. "4711 4600 0000:0D:00.0".
struct Reserve {
    unsigned pid;
    size_t bytes;
    char card[32];
};

inline bool parseReserve(const char *text, Reserve *out)
{
    size_t mib = 0;
    if (sscanf(text, "%u %zu %31s", &out->pid, &mib, out->card) != 3) {
        return false;
    }

    out->bytes = mib * kMiB;
    return true;
}

// So viel muss noch frei bleiben: Was das Programm schon belegt, fehlt ihm nicht mehr.
inline size_t stillNeeded(size_t reserve, size_t used)
{
    return used < reserve ? reserve - used : 0;
}

// Soll Resolve "Speicher voll" hören? Auf die Absage hin leert Resolve seinen Vorrat und fragt
// nach rund 4 ms erneut. Abgesagt wird nur, solange dabei etwas frei wird; was Resolve dann noch
// will, braucht es wirklich, und es bekommt es. Sonst stünde dort "Your GPU memory is full".
//
//   frei 1000, verlangt 100, nötig 4000: Absage, Resolve leert den Vorrat
//   frei 3500: hat geholfen, noch eine Absage
//   frei 3500: hilft nicht mehr, gewährt; nach kPause wird wieder gefragt
class RefusalRule {
public:
    static constexpr double kPause = 0.25; // Sekunden

    bool refuse(size_t free, size_t wanted, size_t needed, double now)
    {
        if (needed == 0 || free >= wanted + needed) {
            return false;
        }

        const bool helped = free > lastFree_;
        const bool paused = now - lastRefusal_ >= kPause;
        if (!helped && !paused) {
            return false;
        }

        lastFree_ = free;
        lastRefusal_ = now;
        return true;
    }

private:
    size_t lastFree_ = 0;
    double lastRefusal_ = -kPause;
};
