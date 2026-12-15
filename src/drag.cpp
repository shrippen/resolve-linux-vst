// Ziehen zwischen Resolves Fenstern auf zwei skalierten Bildschirmen (Dual Screen).
//
// Beim Ziehen rechnet Qt 5.15 die Mausposition mit dem Bildschirm des Drag-Symbols in Pixel um
// (QBasicDrag::eventFilter), nicht mit dem, auf dem die Maus steht. Das Symbol bleibt aber auf
// dem Hauptbildschirm angemeldet, und jeder Bildschirm skaliert um seine eigene Ecke. Auf dem
// anderen Bildschirm liegt das Ergebnis weit neben der Maus: kein Fenster, Verbotszeichen. Ohne
// Skalierung stimmt die Rechnung zufällig.
//
// Das xcb-Plugin ruft eventFilter über die PLT, das Symbol hier gewinnt. Es verschiebt die
// Position so, dass Qts Rechnung das Pixel unter der Maus trifft, und ruft dann Qt.
//
// Ohne Qt-Header: feste Stellen in QMouseEvent (öffentlich, in Qt 5 unveränderlich) und in
// QBasicDrag (privat, darum nur mit genau der geprüften Qt-Version).

#include <dlfcn.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "drag_pos.h"
#include "log.h"
#include "process.h"
#include "sites.h"

#define EXPORT __attribute__((visibility("default"), used))

namespace {

constexpr uint16_t kMouseMove = 5; // QEvent::MouseMove
constexpr size_t kEventType = 16;  // QEvent::t
constexpr size_t kScreenPos = 64;  // QMouseEvent::s, globale Position als zwei double
constexpr size_t kIconWindow = 88; // QBasicDrag::m_drag_icon_window, gelesen in moveShapedPixmapWindow

struct QtApi {
    const char *(*version)();
    void *(*screenAt)(const QtPoint &);
    QtScale (*screenScale)(const void *screen, QtPoint *);
    QtScale (*windowScale)(const void *window, QtPoint *);
};

template<typename T>
void find(T &f, const char *name)
{
    f = reinterpret_cast<T>(dlsym(RTLD_DEFAULT, name));
}

// Qts Funktionen, nullptr wenn abgeschaltet oder nicht die geprüfte Version.
const QtApi *loadQt()
{
    static QtApi qt;
    if (const char *env = getenv("RESOLVE_LINUX_VST_DRAG"); env && strcmp(env, "0") == 0) {
        logMessage("Ziehen: Korrektur abgeschaltet (RESOLVE_LINUX_VST_DRAG=0)");
        return nullptr;
    }

    find(qt.version, "qVersion");
    find(qt.screenAt, "_ZN15QGuiApplication8screenAtERK6QPoint");
    find(qt.screenScale, "_ZN15QHighDpiScaling14scaleAndOriginEPK7QScreenP6QPoint");
    find(qt.windowScale, "_ZN15QHighDpiScaling14scaleAndOriginEPK7QWindowP6QPoint");
    if (!qt.version || !qt.screenAt || !qt.screenScale || !qt.windowScale) {
        logMessage("Ziehen: Qt-Funktionen fehlen, keine Korrektur");
        return nullptr;
    }

    if (strcmp(qt.version(), kQtVersion) != 0) {
        logMessage("Ziehen: Qt %s statt %s, keine Korrektur", qt.version(), kQtVersion);
        return nullptr;
    }
    logMessage("Ziehen: Position zwischen Bildschirmen wird korrigiert");
    return &qt;
}

// Schreibt die verschobene Position in das Ereignis. Qt verbraucht es danach, niemand sonst
// liest sie.
void fixPosition(const QtApi &qt, const void *drag, void *event)
{
    const void *icon;
    memcpy(&icon, static_cast<const char *>(drag) + kIconWindow, sizeof icon);
    if (!icon) {
        return;
    }

    char *field = static_cast<char *>(event) + kScreenPos;
    double pos[2];
    memcpy(pos, field, sizeof pos);
    const QtPoint mouse{int(lround(pos[0])), int(lround(pos[1]))};
    const void *screen = qt.screenAt(mouse);
    if (!screen) {
        return;
    }

    const QtPoint fixed = shiftToIcon(mouse, qt.screenScale(screen, nullptr), qt.windowScale(icon, nullptr));
    pos[0] = fixed.x;
    pos[1] = fixed.y;
    memcpy(field, pos, sizeof pos);
}

// Qts eigene Funktion. Resolve lädt Qt global, dort findet RTLD_NEXT sie. Programme, die das
// Preload erben und Qt erst mit dlopen laden (Python mit PyQt5), haben es nicht global: dann die
// schon geladene Bibliothek.
void *original()
{
    if (void *f = dlsym(RTLD_NEXT, kSymDragFilter)) {
        return f;
    }

    void *gui = dlopen("libQt5Gui.so.5", RTLD_LAZY | RTLD_NOLOAD);
    void *f = gui ? dlsym(gui, kSymDragFilter) : nullptr;
    if (!f) {
        logMessage("Ziehen: Qts eigene Funktion fehlt, Ziehen geht hier nicht");
    }
    return f;
}

bool isMouseMove(const void *event)
{
    uint16_t type;
    memcpy(&type, static_cast<const char *>(event) + kEventType, sizeof type);
    return type == kMouseMove;
}

} // namespace

class QObject;
class QEvent;

// Nur der Name zählt (Itanium-Mangling), er ergibt kSymDragFilter.
class QBasicDrag {
public:
    EXPORT bool eventFilter(QObject *object, QEvent *event);
};

bool QBasicDrag::eventFilter(QObject *object, QEvent *event)
{
    using Filter = bool (*)(QBasicDrag *, QObject *, QEvent *);
    static const auto next = reinterpret_cast<Filter>(original());
    if (!next) {
        return false;
    }

    static const QtApi *qt = isResolveMain() ? loadQt() : nullptr;
    // Nur die Bewegung: Beim Loslassen rechnet Qt zwar genauso falsch, das xcb-Plugin lässt aber an
    // der Stelle der letzten Bewegung fallen und nutzt die Position nicht.
    if (qt && isMouseMove(event)) {
        fixPosition(*qt, this, event);
    }
    return next(this, object, event);
}
