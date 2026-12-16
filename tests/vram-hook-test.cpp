// Steht für Resolve (tests/vram-hook-test.sh nennt es so): lädt die nachgebaute CUDA-Bibliothek
// erst zur Laufzeit, wie ein Plugin, holt Speicher und schreibt die Ergebnisse, 0 = bekommen, 2 = voll.
// Aufruf: resolve <Bibliothek> <Pause in ms vor jedem Versuch>…
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    void *cuda = argc > 1 ? dlopen(argv[1], RTLD_NOW | RTLD_LOCAL) : nullptr;
    const auto allocate = cuda ? reinterpret_cast<int (*)(size_t)>(dlsym(cuda, "allocate")) : nullptr;
    if (!allocate) {
        fprintf(stderr, "%s\n", dlerror());
        return 1;
    }

    for (int i = 2; i < argc; ++i) {
        usleep(useconds_t(atoi(argv[i])) * 1000);
        printf("%d", allocate(100 << 20));
    }
    printf("\n");
    return 0;
}
