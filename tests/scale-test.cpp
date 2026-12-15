// Test der Meldung, wenn Resolves Qt-Funktionen für die Skalierung fehlen (src/scale.cpp). Das
// Testprogramm hat kein Qt; make test startet es auch unter den Namen, unter denen die
// Bibliothek läuft. Nur resolve und VstScanner haben Qt immer, dort ist das Fehlen eine Meldung.
#include "../src/log.h"
#include "../src/process.h"
#include "../src/scale.h"
#include "expect.h"

#include <cstdlib>
#include <cstring>

namespace {

int lines(FILE *file)
{
    rewind(file);
    int n = 0;
    for (int c; (c = fgetc(file)) != EOF;) {
        n += c == '\n';
    }
    return n;
}

} // namespace

int main()
{
    unsetenv("RESOLVE_LINUX_VST_EDITOR_SCALE");
    FILE *log = tmpfile();
    if (!log) {
        perror("tmpfile");
        return 1;
    }
    setLogFile(log);

    expect(editorScale(0) == 1.0 && editorScale(1) == 1.0, "ohne Qt Faktor 1");

    const bool hasQt = strcmp(programName(), kProgResolve) == 0 || strcmp(programName(), kProgScanner) == 0;
    printf("%s: ", programName());
    expect(lines(log) == (hasQt ? 1 : 0), hasQt ? "genau eine Meldung" : "keine Meldung");
    return failures ? 1 : 0;
}
