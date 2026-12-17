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

constexpr size_t kRoomBase = 128 * kMiB;

// Platz, den NVIDIAs Encoder für diese Bildgröße findet: das Doppelte des Gemessenen (HEVC:
// UHD 128 MiB, 8K 507 MiB, also 16 Byte je Bildpunkt) und ein Sockel für kleine Bilder.
inline size_t encoderRoom(size_t width, size_t height)
{
    constexpr size_t kBytesPerPixel = 32;
    return kRoomBase + width * height * kBytesPerPixel;
}

// Platz für einen Puffer: etwas mehr, weil freier Speicher in Stücken liegt.
inline size_t bufferRoom(size_t bytes)
{
    return kRoomBase + bytes;
}

// Soll Resolve "Speicher voll" hören? Auf die Absage hin gibt Resolve einen Teil seines Vorrats frei. Das einmal
// je Pause: Länger, und Resolve füllt ihn wieder auf; gemessen wurde mit 20 ms nichts langsamer.
class RefusalRule {
public:
    static constexpr double kPause = 0.02; // Sekunden

    bool refuse(size_t free, size_t wanted, size_t needed, double now)
    {
        if (needed == 0 || free >= wanted + needed || now - last_ < kPause) {
            return false;
        }

        last_ = now;
        return true;
    }

private:
    double last_ = -kPause;
};
