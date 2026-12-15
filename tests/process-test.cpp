// Test des Programmnamens, des eigenen Ordners und der Schalter (src/process.cpp). Gebaut mit -fno-elide-constructors: Der Name darf
// nicht auf eine Kopie zeigen, die nur durch weggelassene Kopien (NRVO) gültig bleibt.
#include "../src/process.h"

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

// Überschreibt den Stapel, auf dem das erste Lesen lief.
__attribute__((noinline)) void scribble()
{
    volatile char buf[2 * 4096 * 4];
    for (auto &c : buf) {
        c = 'X';
    }
}

constexpr const char *kOnlyDir = "--ordner";

bool report(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok   " : "FEHLER", what);
    return ok;
}

// Im Testprogramm ist der Ordner der Bibliothek der des Programms.
bool ownDir()
{
    const std::string path = exePath();
    return libraryDir() == path.substr(0, path.rfind('/'));
}

// Über eine Verknüpfung in einem anderen Ordner gestartet, zählt trotzdem der echte Ordner.
bool dirThroughLink()
{
    const std::string dir = libraryDir() + "/process-link";
    const std::string link = dir + "/link";
    const std::string command = "mkdir -p '" + dir + "' && ln -sf '" + exePath() + "' '" + link + "' && '" + link + "' " + kOnlyDir;
    const bool ok = system(command.c_str()) == 0;
    unlink(link.c_str());
    rmdir(dir.c_str());
    return ok;
}

bool switches()
{
    constexpr const char *kVariable = "PROCESS_TEST_SWITCH";
    unsetenv(kVariable);
    bool ok = !switchedOff(kVariable);
    for (const char *on : {"", "1", "00", "probe"}) {
        setenv(kVariable, on, 1);
        ok = ok && !switchedOff(kVariable);
    }
    setenv(kVariable, "0", 1);
    return ok && switchedOff(kVariable);
}

} // namespace

// Erwartete Antworten je Programmname; make test startet dieselbe Datei unter jedem Namen.
struct Expect {
    const char *name;
    bool resolveMain;
    bool likeResolve;
};
constexpr Expect kExpect[] = {
    {"process-test", false, false},
    {kProgResolve, true, true},
    {kProgScanner, false, true},
    {kProgEditorTest, false, true},
};

// Name und Antworten unter dem Namen, unter dem der Test läuft.
bool names()
{
    exePath();
    scribble();
    const char *name = programName();
    const char *slash = strrchr(exePath(), '/');
    const Expect *want = nullptr;
    for (const Expect &e : kExpect) {
        if (strcmp(name, e.name) == 0) {
            want = &e;
        }
    }
    const bool ok = want && slash && strcmp(slash + 1, name) == 0;
    printf("%s  Programmname: \"%s\"\n", ok ? "ok   " : "FEHLER", name);
    if (!ok) {
        return false;
    }

    const bool askOk = isResolveMain() == want->resolveMain && loadsLikeResolve() == want->likeResolve;
    printf("%s  %s: isResolveMain %d, loadsLikeResolve %d\n", askOk ? "ok   " : "FEHLER", name, isResolveMain(),
           loadsLikeResolve());
    return askOk;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], kOnlyDir) == 0) {
        return ownDir() ? 0 : 1;
    }

    // names zuerst: Es prüft das erste Lesen des Programmnamens.
    const bool namesOk = names();
    const bool dirOk = report(ownDir(), "eigener Ordner");
    const bool linkOk = report(dirThroughLink(), "eigener Ordner über eine Verknüpfung");
    const bool switchOk = report(switches(), "abgeschaltet nur mit 0");
    return namesOk && dirOk && linkOk && switchOk ? 0 : 1;
}
