// Was an Resolves Qt 5 hängt: der Aufbau seiner Daten (ohne Qt-Header, weil Resolve keine
// mitliefert), seine Version und die Suche nach seinen Funktionen. Bringt Resolve ein anderes Qt,
// ist das hier nachzuziehen. Die Namen der Funktionen stehen in sites.h, resolve-check prüft sie.
#pragma once

#include <dlfcn.h>

#include <cstddef>
#include <cstdint>

#include "sites.h"

// Wie QPoint und QHighDpiScaling::ScaleAndOrigin in Qt 5.15.
struct QtPoint {
    int x, y;
};

struct QtScale {
    double factor;
    QtPoint origin;
};

// QMouseEvent (öffentlich, in Qt 5 unveränderlich) und QBasicDrag (privat, nur für kQtVersion geprüft).
constexpr uint16_t kQtMouseMove = 5; // QEvent::MouseMove
constexpr size_t kQtEventType = 16;  // QEvent::t
constexpr size_t kQtScreenPos = 64;  // QMouseEvent::s, globale Position als zwei double
constexpr size_t kQtIconWindow = 88; // QBasicDrag::m_drag_icon_window, gelesen in moveShapedPixmapWindow

// Wie QStringLiteral: fester Text, ref -1 heißt "nie freigeben". Ein QString ist ein Zeiger darauf.
struct QtString {
    int ref;
    int size;
    unsigned alloc;
    ptrdiff_t offset; // von hier bis zum Text
};

template<size_t N>
struct QtLiteral {
    QtString head;
    char16_t text[N];
};

// Wie QVariant: Wert, dann Typ. Zahlen gehören ihm nicht, er gibt nichts frei.
struct QtNumber {
    union {
        int i;
        double d;
    };
    unsigned type;
};

constexpr unsigned kQtInt = 2;    // QMetaType::Int
constexpr unsigned kQtDouble = 6; // QMetaType::Double

// Sucht eine Funktion (Name aus sites.h) im laufenden Prozess; false, wenn das Programm sie nicht
// geladen hat.
template<typename T>
bool findQt(T &f, const char *name)
{
    f = reinterpret_cast<T>(dlsym(RTLD_DEFAULT, name));
    return f != nullptr;
}

// Version des geladenen Qt, z. B. "5.15.2"; leer ohne Qt.
inline const char *qtVersion()
{
    const char *(*version)();
    return findQt(version, kQtVersionFn) ? version() : "";
}
