#include "scale.h"

#include <cstdlib>
#include <cstring>

#include "log.h"
#include "process.h"
#include "qt5.h"
#include "sites.h"

namespace {

struct QtApi {
    void *(*findWidget)(unsigned long long);
    void *(*windowHandle)(const void *);
    void *(*topLevel)(const void *);
    double (*windowRatio)(const void *);
    void *(*primaryScreen)();
    double (*screenRatio)(const void *);
    bool window; // alles für den Faktor eines Fensters da
    bool screen; // alles für den des Hauptbildschirms da
};

// resolve und VstScanner linken Qt, dort ist ein Fehlen zu melden; editor-test hat nie Qt.
QtApi loadQt()
{
    QtApi qt{};
    const bool widgets = findQt(qt.findWidget, kQtFindWidget) & findQt(qt.windowHandle, kQtWidgetHandle)
                         & findQt(qt.topLevel, kQtTopLevel);
    qt.window = findQt(qt.windowRatio, kQtWindowRatio) && widgets;
    qt.screen = findQt(qt.primaryScreen, kQtPrimaryScreen) & findQt(qt.screenRatio, kQtScreenRatio);
    const bool linksQt = loadsLikeResolve() && strcmp(programName(), kProgEditorTest) != 0;
    if (linksQt && !(qt.window && qt.screen)) {
        logMessage("Skalierung: Qt-Funktionen fehlen, Editorgrößen und Wine-DPI können falsch sein (resolve-linux-vst check)");
    }
    return qt;
}

// Faktor des Fensters, in dem das Widget liegt; 0, wenn es keins gibt.
double windowScale(const QtApi &qt, unsigned long long windowId)
{
    void *widget = qt.findWidget(windowId);
    if (!widget) {
        return 0;
    }

    void *window = qt.windowHandle(widget);
    if (!window) {
        window = qt.windowHandle(qt.topLevel(widget));
    }
    return window ? qt.windowRatio(window) : 0;
}

} // namespace

// Skalierungsfaktor (devicePixelRatio) des Fensters, in das das Plugin zeichnet; ohne
// Fenster der des Hauptbildschirms. RESOLVE_LINUX_VST_EDITOR_SCALE legt ihn fest (1 = aus).
double editorScale(unsigned long long windowId)
{
    if (const char *env = getenv("RESOLVE_LINUX_VST_EDITOR_SCALE")) {
        double s = atof(env);
        if (s > 0) {
            return s;
        }
    }

    static const QtApi qt = loadQt();
    if (windowId && qt.window) {
        if (const double ratio = windowScale(qt, windowId); ratio > 0) {
            return ratio;
        }
    }
    if (qt.screen) {
        if (void *screen = qt.primaryScreen()) {
            return qt.screenRatio(screen);
        }
    }
    return 1.0;
}
