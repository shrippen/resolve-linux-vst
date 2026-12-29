// Tangent Ripple (drei Bälle, drei Regler) als Bedienpult in Resolve.
//
// Resolve kennt unter Linux Tangents Element und Wave, aber keinen Ripple. Blackmagics Micro Color
// Panel hat dieselben drei Bälle und Drehwerte; seinen Dienst (libDaVinciPanels.so) startet Resolve
// in einem eigenen Thread und spricht mit ihm über einen Socket:
//
//   Ripple ──hidraw──► dieser Dienst ──Socket──► Resolve ("Micro Color Panel", Typ BMDL)
//
// Ersetzt werden zwei Funktionen:
//   BMD_DVP_RunPanelDaemon   der Dienst. Ohne Ripple läuft Blackmagics eigener.
//   QComboBox::insertItem    füllt die Auswahl der Bedienpulte. Mit Ripple kommt ein eigener
//                            Eintrag dazu, mit der Nummer des Micro Color Panel. Er steht davor,
//                            denn Resolve zeigt den ersten Eintrag mit der gespeicherten Nummer.
//
// Ist ein echtes Micro Color Panel am USB, bleibt alles, wie es war.

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cstdio>
#include <string>

#include "log.h"
#include "process.h"
#include "ripple_map.h"
#include "ripple_panel.h"
#include "sites.h"

#define EXPORT __attribute__((visibility("default"), used))

namespace {

constexpr const char *kHidrawDir = "/sys/class/hidraw";
// Hersteller und Gerät, wie der Kernel sie in uevent schreibt (HID_ID=0003:…).
constexpr const char *kRippleId = ":000004D8:0000FA0F";
constexpr const char *kMicroPanelId = ":00001EDB:0000DA0F";

constexpr const char *kMicroPanelType = "BMDL";

// Wie QStringLiteral: fester Text im Aufbau von Qt 5, ref -1 heißt "nie freigeben". Ein QString ist
// ein Zeiger darauf.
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

constexpr char16_t kMicroPanelName[] = u"DaVinci Resolve Micro Color Panel";
const QtLiteral<15> kRippleName = {{-1, 14, 0, sizeof(QtString)}, u"Tangent Ripple"};

// Gerätedatei des ersten HID-Geräts mit dieser Kennung, leer wenn keines da ist.
std::string findHidraw(const char *id)
{
    std::string found;
    DIR *dir = opendir(kHidrawDir);
    if (!dir) {
        return found;
    }

    while (const dirent *entry = readdir(dir)) {
        FILE *uevent = fopen((std::string(kHidrawDir) + "/" + entry->d_name + "/device/uevent").c_str(), "re");
        if (!uevent) {
            continue;
        }
        char line[256];
        while (found.empty() && fgets(line, sizeof line, uevent)) {
            if (strncmp(line, "HID_ID=", 7) == 0 && strstr(line, id)) {
                found = std::string("/dev/") + entry->d_name;
            }
        }
        fclose(uevent);
        if (!found.empty()) {
            break;
        }
    }
    closedir(dir);
    return found;
}

int openRipple()
{
    const std::string path = findHidraw(kRippleId);
    return path.empty() ? -1 : open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
}

// Übernimmt die Bibliothek das Micro Color Panel?
bool rippleTakesOver()
{
    if (!isResolveMain() || switchedOff("RESOLVE_LINUX_VST_RIPPLE")) {
        return false;
    }
    return !findHidraw(kRippleId).empty() && findHidraw(kMicroPanelId).empty();
}

bool isMicroPanelName(const QtString *text)
{
    constexpr int length = sizeof kMicroPanelName / sizeof *kMicroPanelName - 1;
    return text->size == length
        && memcmp(reinterpret_cast<const char *>(text) + text->offset, kMicroPanelName, length * sizeof *kMicroPanelName) == 0;
}

// Weckt den laufenden Dienst (BMD_DVP_StopPanelDaemon).
int stopEvent()
{
    static const int event = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    return event;
}

// Startet Resolves Panel-Dienst mit dem Ripple; false, wenn Blackmagics eigener laufen soll.
bool runRipple(int argc, char **argv)
{
    const PanelArgs args = panelArgs(argc, argv);
    if (args.type != kMicroPanelType || args.socket < 0 || !rippleTakesOver()) {
        return false;
    }

    const int device = openRipple();
    if (device < 0) {
        logMessage("Ripple: gefunden, aber nicht lesbar (%m); udev-Regel fehlt, siehe README");
        return false;
    }

    // Ein Halt von vorher gilt nicht mehr: Resolve hält auch an, wenn nichts läuft.
    eventfd_t old;
    eventfd_read(stopEvent(), &old);
    logMessage("Ripple: läuft als Micro Color Panel");
    servePanel(args.socket, stopEvent(), device, openRipple);
    logMessage("Ripple: beendet");
    return true;
}

} // namespace

// Die Namen ergeben kSymRunPanel und kSymStopPanel (Itanium-Mangling).
EXPORT int BMD_DVP_RunPanelDaemon(int argc, char **argv)
{
    if (runRipple(argc, argv)) {
        return 0;
    }
    static const auto next = reinterpret_cast<int (*)(int, char **)>(dlsym(RTLD_NEXT, kSymRunPanel));
    return next ? next(argc, argv) : 1;
}

EXPORT int BMD_DVP_StopPanelDaemon()
{
    eventfd_write(stopEvent(), 1);
    static const auto next = reinterpret_cast<int (*)()>(dlsym(RTLD_NEXT, kSymStopPanel));
    return next ? next() : 0;
}

class QIcon;
class QString;
class QVariant;

// Nur der Name zählt, er ergibt kSymInsertItem.
class QComboBox {
public:
    EXPORT void insertItem(int index, const QIcon &icon, const QString &text, const QVariant &data);
};

void QComboBox::insertItem(int index, const QIcon &icon, const QString &text, const QVariant &data)
{
    using Insert = void (*)(QComboBox *, int, const QIcon &, const QString &, const QVariant &);
    static const auto next = reinterpret_cast<Insert>(nextQt(kSymInsertItem, "libQt5Widgets.so.5"));
    if (!next) {
        return;
    }

    if (isMicroPanelName(*reinterpret_cast<const QtString *const *>(&text)) && rippleTakesOver()) {
        const QtString *name = &kRippleName.head;
        next(this, index++, icon, reinterpret_cast<const QString &>(name), data);
    }
    next(this, index, icon, text, data);
}
