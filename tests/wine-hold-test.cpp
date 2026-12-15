// Test der Reihenfolge der Wine-Aufrufe (src/wine_dpi.cpp): Vor dem Ändern der DPI muss die
// Sitzung ihre Basis kennen. Wine ab 9.22 liest sie erst mit dem ersten Programm, das die
// Anzeige benutzt; `wine reg` tut das nicht. Läuft ohne Wine (make test), der Lader ist ein
// Skript, das seine Aufrufe mitschreibt.
#include "../src/wine_dpi.h"
#include "expect.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <sys/wait.h>

namespace {

namespace fs = std::filesystem;

constexpr const char *kFakeWine = "#!/bin/sh\n"
                                  "echo \"$*\" >> \"$CALLS\"\n"
                                  "[ \"$2\" = query ] && echo 'LogPixels REG_DWORD 0xb4'\n"
                                  "exit 0\n";

// Temporäre Dateien nach $TMPDIR, sonst ~/.cache, wie die anderen Tests (nie /tmp, das liegt im RAM).
fs::path tempBase()
{
    if (const char *tmp = getenv("TMPDIR"); tmp && *tmp) {
        return tmp;
    }
    const char *home = getenv("HOME");
    return fs::path(home ? home : ".") / ".cache";
}

std::string readFile(const fs::path &path)
{
    std::ostringstream text;
    text << std::ifstream(path).rdbuf();
    return text.str();
}

// Legt Lader und Umgebung an und startet diesen Test als "editor-test" neu: Nur als dieses
// Programm (oder Resolve) stellt die Bibliothek die DPI ein.
int restartAsEditorTest(const fs::path &work)
{
    std::ofstream(work / "wine") << kFakeWine;
    fs::permissions(work / "wine", fs::perms::owner_all);
    fs::copy_file("/proc/self/exe", work / "editor-test");
    setenv("WINELOADER", (work / "wine").c_str(), 1);
    setenv("CALLS", (work / "calls").c_str(), 1);
    setenv("RESOLVE_LINUX_VST_WINE_RESTORE", (work / "restore").c_str(), 1);
    setenv("RESOLVE_LINUX_VST_EDITOR_SCALE", "3.75", 1);
    setenv("XDG_STATE_HOME", work.c_str(), 1);
    setenv("XDG_CONFIG_HOME", work.c_str(), 1);

    const std::string command = "'" + (work / "editor-test").string() + "' '" + work.string() + "'";
    const int status = system(command.c_str());
    fs::remove_all(work);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

int checkOrder(const std::string &work)
{
    const double zoom = syncWineDpi({"Neoverb", "Neoverb", "iZotope/Neoverb"}, work);
    const std::string calls = readFile(work + "/calls");
    const size_t hold = calls.find("rundll32");
    const size_t set = calls.find("reg add");
    expect(zoom == 3.75, "iZotope: Wine vergrößert mit dem Faktor");
    expect(set != std::string::npos, "DPI wird gesetzt");
    expect(hold != std::string::npos && hold < set, "Basis festgelegt, bevor die DPI sich ändert");
    if (failures) {
        printf("Aufrufe:\n%s", calls.c_str());
    }
    return failures ? 1 : 0;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc > 1) {
        return checkOrder(argv[1]);
    }

    std::string dir = tempBase() / "wine-hold-XXXXXX";
    if (!mkdtemp(dir.data())) {
        perror("mkdtemp");
        return 1;
    }
    return restartAsEditorTest(dir);
}
