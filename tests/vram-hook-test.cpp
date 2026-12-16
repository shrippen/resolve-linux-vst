// Steht für Resolve (tests/vram-hook-test.sh nennt es so): holt Speicher aus der nachgebauten
// CUDA-Bibliothek und schreibt die Ergebnisse, 0 = bekommen, 2 = voll.
// Aufruf: resolve <Stelle> <Pause in ms vor jedem Versuch>…
//   again   ruft so wie die Stelle in Resolve, die erneut fragt (findVramSites, src/sites.h)
//   once    ruft wie Resolves Speicher für den RED-Decoder: Der Fehler geht gleich weiter
//   <Datei> lädt diese Bibliothek erst zur Laufzeit und lässt sie holen, wie ein Plugin
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <unistd.h>

extern "C" int cudaMalloc(void **out, size_t size) __attribute__((weak));
extern "C" int askAgain(void **out, size_t size);

// Dieselben Befehle nach dem Aufruf wie in Resolve 21.2.2; was danach kommt, ist hier egal.
// Mit -DCHANGED sieht einer der drei anders aus, wie nach einem Update von Resolve.
#ifdef CHANGED
#define CHECK_ARRAY "or %eax, %eax"
#else
#define CHECK_ARRAY "test %eax, %eax"
#endif
#define CALL(name, function, check)                                                                          \
    asm(".text\n.globl " name "\n" name ":\n push %rbp\n call " function "@PLT\n " check "\n je 1f\n"      \
        " mov %eax, %ebp\n call quiet\n test %al, %al\n mov %ebp, %eax\n1: pop %rbp\n ret\n")
CALL("askAgain", "cudaMalloc", "test %eax, %eax");
CALL("askArray", "cudaMallocArray", CHECK_ARRAY);
CALL("ask3DArray", "cudaMalloc3DArray", "test %eax, %eax");
asm(".text\nquiet:\n xor %eax, %eax\n ret\n");

namespace {

int again(size_t size)
{
    void *out = nullptr;
    return askAgain(&out, size);
}

int once(size_t size)
{
    void *out = nullptr;
    const int error = cudaMalloc(&out, size);
    usleep(0); // damit hier ein Aufruf steht und kein Sprung
    return error;
}

using Allocate = int (*)(size_t);

Allocate allocator(const char *where)
{
    if (strcmp(where, "again") == 0) {
        return again;
    }
    if (strcmp(where, "once") == 0) {
        return once;
    }
    void *const cuda = dlopen(where, RTLD_NOW | RTLD_LOCAL);
    return cuda ? reinterpret_cast<Allocate>(dlsym(cuda, "allocate")) : nullptr;
}

} // namespace

int main(int argc, char **argv)
{
    const Allocate allocate = argc > 1 ? allocator(argv[1]) : nullptr;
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
