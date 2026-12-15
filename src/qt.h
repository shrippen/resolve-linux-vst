// Resolves Qt ohne Qt-Header: sucht eine Funktion im laufenden Prozess. Die Namen stehen in
// sites.h, resolve-check prüft dieselben.
#pragma once

#include <dlfcn.h>

// Setzt f auf die Funktion; false, wenn das Programm sie nicht geladen hat.
template<typename T>
bool findQt(T &f, const char *name)
{
    f = reinterpret_cast<T>(dlsym(RTLD_DEFAULT, name));
    return f != nullptr;
}
