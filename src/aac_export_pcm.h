// Tonwerte, wie Resolve sie Export-Plugins liefert, als Gleitkomma (aac_export.cpp). Eigene Datei,
// damit tests/aac-export-test.cpp sie ohne Resolve prüft.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// Ein Wert, kleinstes Byte zuerst, mit 2, 3 oder 4 Byte; isFloat nur mit 4.
inline float pcmToFloat(const uint8_t *at, int bytes, bool isFloat)
{
    if (isFloat) {
        float value;
        memcpy(&value, at, sizeof value);
        return value;
    }
    uint32_t value = 0; // linksbündig in 32 Bit
    memcpy(reinterpret_cast<uint8_t *>(&value) + 4 - bytes, at, size_t(bytes));
    return float(int32_t(value)) / 2147483648.0f;
}
