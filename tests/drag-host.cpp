// Testprogramm für tests/drag-screens.sh: lädt drag-app als Bibliothek mit dlopen, wie Python
// mit PyQt5. Qt ist dann nicht global sichtbar; aus Resolve gestartete Programme erben das
// Preload und müssen trotzdem ziehen können.
#include <dlfcn.h>

#include <cstdio>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s drag-app.so\n", argv[0]);
        return 2;
    }

    void *app = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    auto run = app ? reinterpret_cast<int (*)(int, char **)>(dlsym(app, "runDragApp")) : nullptr;
    if (!run) {
        fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    return run(argc, argv);
}
