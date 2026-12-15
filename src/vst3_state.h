// VST3-Zustand im Projekt: Packen und Lesen des Chunks, rein gerechnet ohne VST3-SDK und Log.
// Eigene Datei, damit tests/vst3-state-test.cpp sie ohne den Rest der Bibliothek baut. Das
// Byteformat steckt in den Projekten der Nutzer und darf sich nicht ändern:
//
//   'R3VS' (int32) | Version 1 (int32) | Länge Komponente (int32) | Daten | Länge Controller (int32) | Daten
//
// Alle int32 in Byte-Reihenfolge des Rechners (little endian auf x86).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vst3 {

constexpr int32_t kChunkMagic = 0x52335653; // 'R3VS'
constexpr int32_t kChunkVersion = 1;
constexpr size_t kChunkInt = 4;

// Die beiden Teile des Zustands, als Zeiger in den gelesenen Chunk.
struct StateParts {
    const char *comp = nullptr;
    size_t compSize = 0;
    const char *ctrl = nullptr;
    size_t ctrlSize = 0;
};

// Hängt den Chunk an out an (ohne ihn vorher zu leeren).
inline void packState(std::vector<char> &out, const std::vector<char> &comp, const std::vector<char> &ctrl)
{
    auto put = [&out](int32_t v) {
        out.insert(out.end(), reinterpret_cast<char *>(&v), reinterpret_cast<char *>(&v) + kChunkInt);
    };
    put(kChunkMagic);
    put(kChunkVersion);
    put(int32_t(comp.size()));
    out.insert(out.end(), comp.begin(), comp.end());
    put(int32_t(ctrl.size()));
    out.insert(out.end(), ctrl.begin(), ctrl.end());
}

// Liest den Chunk. Falsch bei falscher Kennung, abgeschnittenen Daten und negativen oder zu
// großen Längen. Die Version wird gelesen, aber nicht geprüft; Daten nach dem Controller-Teil
// bleiben unbeachtet.
inline bool unpackState(const char *data, long size, StateParts *out)
{
    if (!data || size < 0) {
        return false;
    }
    const size_t total = size_t(size);

    // Liest ein int32 an pos; pos + 4 kann nicht überlaufen, weil pos <= total bleibt.
    auto get = [&](size_t pos, int32_t &v) {
        if (pos > total || total - pos < kChunkInt) {
            return false;
        }
        memcpy(&v, data + pos, kChunkInt);
        return true;
    };
    int32_t magic, version, compSize, ctrlSize;
    if (!get(0, magic) || magic != kChunkMagic || !get(4, version) || !get(8, compSize) || compSize < 0) {
        return false;
    }
    const size_t ctrlLen = 12 + size_t(compSize);
    if (!get(ctrlLen, ctrlSize) || ctrlSize < 0) {
        return false;
    }
    const size_t ctrlData = ctrlLen + kChunkInt;
    if (total - ctrlData < size_t(ctrlSize)) {
        return false;
    }
    out->comp = data + 12;
    out->compSize = size_t(compSize);
    out->ctrl = data + ctrlData;
    out->ctrlSize = size_t(ctrlSize);
    return true;
}

} // namespace vst3
