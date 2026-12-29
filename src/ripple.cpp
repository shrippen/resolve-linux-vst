// Tangent Ripple (drei Bälle, drei Regler) als Bedienpult in Resolve.
//
// Resolve kennt unter Linux Tangents Element und Wave, aber keinen Ripple. Blackmagics Micro Color
// Panel hat dieselben drei Bälle und Drehwerte; seinen Dienst (libDaVinciPanels.so) startet Resolve
// in einem eigenen Thread. Der Dienst lauscht an einem festen Socket, Resolve ruft dort an:
//
//   Ripple ──hidraw──► dieser Dienst ◄──Socket── Resolve ("Micro Color Panel", Typ BMDL)
//
// Ersetzt werden drei Funktionen:
//   BMD_DVP_RunPanelDaemon   der Dienst. Ohne Ripple läuft Blackmagics eigener.
//   BMD_DVP_StopPanelDaemon  hält ihn an.
//   QComboBox::insertItem    füllt die Auswahl der Bedienpulte. Mit Ripple kommt hinter Tangents
//                            anderen ein eigener Eintrag dazu, mit der Nummer des Micro Color
//                            Panel, denn mehr als die Nummer speichert Resolve nicht.
//                            Nur in Resolves Importtabelle: Andere Programme, die das Preload
//                            erben, haben vielleicht Qt 6 mit anderem Aufbau.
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
#include "patch.h"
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
// Hier ruft Resolve an (fest in libDaVinciPanels.so).
constexpr const char *kPanelSocket = "/var/tmp/davinci_socket";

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
constexpr char16_t kLastTangentName[] = u"Tangent Devices Element"; // dahinter kommt der Ripple
const QtLiteral<23> kRippleName = {{-1, 22, 0, sizeof(QtString)}, u"Tangent Devices Ripple"};

// Wie QVariant in Qt 5: Wert, dann Typ. Zahlen gehören ihm nicht, er gibt nichts frei.
struct QtNumber {
    union {
        int i;
        double d;
    };
    unsigned type;
};

constexpr unsigned kQtInt = 2;    // QMetaType::Int
constexpr unsigned kQtDouble = 6; // QMetaType::Double

// Nummer des Micro Color Panel, solange die Liste gefüllt wird und der Ripple dazukommt.
int microNumber = -1;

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

template<size_t N>
bool isText(const QtString *text, const char16_t (&want)[N])
{
    return text->size == int(N - 1)
        && memcmp(reinterpret_cast<const char *>(text) + text->offset, want, (N - 1) * sizeof *want) == 0;
}

// QComboBox::insertItem: this, Stelle, QIcon, QString, QVariant (die drei als Zeiger).
using InsertItem = void (*)(void *box, int index, const void *icon, const QtString *const *text, const void *data);
InsertItem insertOriginal = nullptr;

void insertItem(void *box, int index, const void *icon, const QtString *const *text, const void *data)
{
    const QtString *name = *text;
    const auto *number = static_cast<const QtNumber *>(data);
    if (isText(name, kMicroPanelName) && number->type == kQtInt && rippleTakesOver()) {
        // Beide Einträge haben dieselbe Nummer, und Resolve zeigt den ersten, der ihr gleicht. Mit
        // einem Viertel mehr gleicht dieser ihr nicht, wird beim Auswählen aber wieder zu ihr
        // gerundet: Gezeigt wird der Ripple.
        microNumber = number->i;
        QtNumber hidden{};
        hidden.d = microNumber + 0.25;
        hidden.type = kQtDouble;
        insertOriginal(box, index, icon, text, &hidden);
        return;
    }
    insertOriginal(box, index, icon, text, data);

    if (microNumber >= 0 && isText(name, kLastTangentName)) {
        const QtString *ripple = &kRippleName.head;
        QtNumber same{};
        same.i = microNumber;
        same.type = kQtInt;
        microNumber = -1;
        insertOriginal(box, index + 1, icon, &ripple, &same);
    }
}

// Der Aufbau von QString und QVariant oben gilt für Qt 5.
bool isQt5()
{
    const char *(*version)();
    return findQt(version, kQtVersionFn) && strncmp(version(), "5.", 2) == 0;
}

__attribute__((constructor)) void offerRipple()
{
    if (!isResolveMain() || switchedOff("RESOLVE_LINUX_VST_RIPPLE")) {
        return;
    }
    if (!isQt5() || !findQt(insertOriginal, kSymInsertItem)
        || !replaceImport(kSymInsertItem, reinterpret_cast<void *>(&insertItem))) {
        logMessage("Ripple: Resolve füllt seine Listen anders, kein eigener Eintrag");
    }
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
    const std::string type = panelType(argc, argv);
    logMessage("Ripple: Resolve startet den Panel-Dienst (%s)", type.c_str());
    if (type != kMicroPanelType || !rippleTakesOver()) {
        return false;
    }

    const int device = openRipple();
    if (device < 0) {
        logMessage("Ripple: gefunden, aber nicht lesbar (%m); udev-Regel fehlt, siehe README");
        return false;
    }
    close(device);

    // Ein Halt von vorher gilt nicht mehr: Resolve hält auch an, wenn nichts läuft.
    eventfd_t old;
    eventfd_read(stopEvent(), &old);
    logMessage("Ripple: läuft als Micro Color Panel");
    const bool served = servePanel(kPanelSocket, stopEvent(), openRipple);
    logMessage("Ripple: beendet");
    return served;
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
