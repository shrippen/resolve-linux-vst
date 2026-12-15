// Ein Unicode-Zeichen nach UTF-8, rein gerechnet (Pfade von Resolve, Texte aus VST3-Plugins).
#pragma once

#include <cstddef>
#include <cstdint>

constexpr size_t kUtf8Max = 4;

// Schreibt c nach out und liefert die Zahl der Bytes (1 bis 4).
inline size_t encodeUtf8(uint32_t c, char out[kUtf8Max])
{
    if (c < 0x80) {
        out[0] = char(c);
        return 1;
    }
    if (c < 0x800) {
        out[0] = char(0xC0 | (c >> 6));
        out[1] = char(0x80 | (c & 0x3F));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = char(0xE0 | (c >> 12));
        out[1] = char(0x80 | ((c >> 6) & 0x3F));
        out[2] = char(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = char(0xF0 | (c >> 18));
    out[1] = char(0x80 | ((c >> 12) & 0x3F));
    out[2] = char(0x80 | ((c >> 6) & 0x3F));
    out[3] = char(0x80 | (c & 0x3F));
    return 4;
}
