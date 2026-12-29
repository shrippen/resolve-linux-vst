// Tangent Ripple: die reine Übersetzung seiner Berichte in Pakete von Resolves Panel-Protokoll
// (Hintergrund in ripple.cpp). Eigene Datei, damit tests/ripple-test.cpp sie ohne Gerät baut.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

// Bericht des Ripple: Tasten, dann je Einheit (links, Mitte, rechts) Ball x, Ball y, Regler,
// alles relativ (int8, rechts und oben positiv), am Ende ein leeres Byte.
constexpr size_t kRippleReport = 11;
constexpr size_t kRippleUnits = 3;
constexpr size_t kRippleUnitSize = 3;

// Paket in Resolves Protokoll, little endian: Ziel, Befehl, Bedienelement, 0 (je u16), Länge der
// Nutzdaten (u32), Nutzdaten.
constexpr size_t kPanelHeader = 12;
constexpr size_t kPanelLengthAt = 8;

enum PanelCommand : uint16_t {
    kPanelKey = 3,
    kPanelDial = 4,
    kPanelBall = 5,
    kPanelStatus = 10, // Frage von Resolve und unsere Antwort
    kPanelInit = 1024,
};

enum PanelControl : uint16_t {
    kNoControl = 0,
    kStatusControl = 0x3000,
    kBallControl = 0x1300, // + Einheit
    kDialControl = 0x1310, // + Einheit
};

// Taste im Bericht und Taste des Micro Color Panel, die sie auslöst.
struct RippleKey {
    uint8_t bit;
    uint16_t control;
};

constexpr RippleKey kRippleKeys[] = {
    {0x01, 0x2294},                 // A: aktuellen Node an/aus
    {0x80, 0x2240},                 // B: rückgängig
    {0x02, 0x1210}, {0x04, 0x1211}, // links: Ball, Regler zurücksetzen
    {0x08, 0x1213}, {0x10, 0x1214}, // Mitte
    {0x20, 0x1216}, {0x40, 0x1217}, // rechts
};

inline void appendPacket(std::string &out, PanelCommand command, uint16_t control, const void *data, uint32_t size)
{
    const uint16_t head[4] = {0, command, control, 0};
    out.append(reinterpret_cast<const char *>(head), sizeof head);
    out.append(reinterpret_cast<const char *>(&size), sizeof size);
    out.append(static_cast<const char *>(data), size);
}

// Anmeldung nach dem Verbinden: ein Panel.
inline std::string initPacket()
{
    const uint32_t data[2] = {0, 1};
    std::string out;
    appendPacket(out, kPanelInit, kNoControl, data, sizeof data);
    return out;
}

// Antwort auf kPanelStatus: Panel da, kein Fehler.
inline std::string statusPacket()
{
    const uint16_t data[4] = {};
    std::string out;
    appendPacket(out, kPanelStatus, kStatusControl, data, sizeof data);
    return out;
}

// Ein Bericht als Pakete, leer wenn sich nichts bewegt. held: Tasten des letzten Berichts, denn
// Resolve bekommt nur das Drücken.
// Beispiel: linker Ball 5 nach rechts, 2 nach oben → Ball 0x1300, x 5, y -2.
inline std::string rippleToPanel(const uint8_t *report, uint8_t &held)
{
    std::string out;
    const uint8_t pressed = report[0] & ~held;
    held = report[0];
    for (const RippleKey &key : kRippleKeys) {
        if (pressed & key.bit) {
            const uint16_t down = 1;
            appendPacket(out, kPanelKey, key.control, &down, sizeof down);
        }
    }

    for (size_t unit = 0; unit < kRippleUnits; unit++) {
        const uint8_t *raw = report + 1 + unit * kRippleUnitSize;
        // Resolve zählt y nach unten.
        const int16_t ball[2] = {int8_t(raw[0]), int16_t(-int8_t(raw[1]))};
        if (ball[0] || ball[1]) {
            appendPacket(out, kPanelBall, uint16_t(kBallControl + unit), ball, sizeof ball);
        }

        const int16_t dial = int8_t(raw[2]);
        if (dial) {
            appendPacket(out, kPanelDial, uint16_t(kDialControl + unit), &dial, sizeof dial);
        }
    }
    return out;
}

// Nimmt die vollständigen Pakete von Resolve aus dem Puffer und zählt die Statusfragen. Den Rest
// (Displays und Lampen, die der Ripple nicht hat) übergeht es.
inline int takeStatusRequests(std::string &buffer)
{
    int requests = 0;
    size_t at = 0;
    while (buffer.size() - at >= kPanelHeader) {
        uint16_t command;
        uint32_t size;
        memcpy(&command, buffer.data() + at + sizeof command, sizeof command);
        memcpy(&size, buffer.data() + at + kPanelLengthAt, sizeof size);
        if (buffer.size() - at - kPanelHeader < size) {
            break;
        }
        requests += command == kPanelStatus;
        at += kPanelHeader + size;
    }
    buffer.erase(0, at);
    return requests;
}

// Was Resolve dem Panel-Dienst mitgibt: "-t BMDL -s 42" (Paneltyp, offener Socket).
struct PanelArgs {
    std::string type;
    int socket = -1;
};

inline PanelArgs panelArgs(int argc, char **argv)
{
    PanelArgs args;
    for (int i = 0; i + 1 < argc && argv[i] && argv[i + 1]; i++) {
        if (strcmp(argv[i], "-t") == 0) {
            args.type = argv[++i];
        } else if (strcmp(argv[i], "-s") == 0) {
            args.socket = atoi(argv[++i]);
        }
    }
    return args;
}
