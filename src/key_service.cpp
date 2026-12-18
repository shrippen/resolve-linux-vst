// klecks-keys Ordner: $XDG_RUNTIME_DIR/klecks-key, darin die Reserve-Datei ("PID MiB Karte", gesperrt, solange es lebt)
// und key.sock. Alles, was die VRAM-Reserve von klecks-key liest oder fragt, steht hier.
//
// Eine Nachricht ist: 4 Bytes Länge des Kopfes, 8 Bytes Länge der Bildpunkte, der Kopf (JSON), die Bildpunkte.
// Der Dienst grüßt zuerst, dann antwortet er:
//
//   Dienst ──► hello     wir ──► {"ask": "park"}     Dienst ──► {"status": "done"} oder "refused"
#include "key_service.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <string>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

// Aus nvml.h.
constexpr int kNvmlSuccess = 0;
constexpr unsigned kMaxProcesses = 128;
constexpr unsigned long long kNotAvailable = ~0ull;
struct NvmlProcess {
    unsigned pid;
    unsigned long long usedGpuMemory;
    unsigned gpuInstance, computeInstance;
};

constexpr timeval kPatience{10, 0}; // je Nachricht; gemessen braucht das Modell (bis 9,8 GB) rund 3 s für den Umzug
constexpr uint32_t kHeadLimit = 1 << 16;

struct __attribute__((packed)) Sizes {
    uint32_t head;
    uint64_t pixels;
};

bool receiveAll(int sock, void *out, size_t size)
{
    return recv(sock, out, size, MSG_WAITALL) == ssize_t(size);
}

// Der Kopf der nächsten Nachricht, leer bei einem Fehler.
std::string receiveHead(int sock)
{
    Sizes sizes{};
    if (!receiveAll(sock, &sizes, sizeof sizes) || sizes.head > kHeadLimit || sizes.pixels != 0) {
        return {};
    }

    std::string head(sizes.head, '\0');
    return receiveAll(sock, &head[0], head.size()) ? head : std::string();
}

bool sendHead(int sock, const std::string &head)
{
    const Sizes sizes{uint32_t(head.size()), 0};
    const std::string message = std::string(reinterpret_cast<const char *>(&sizes), sizeof sizes) + head;
    return send(sock, message.data(), message.size(), MSG_NOSIGNAL) == ssize_t(message.size());
}

// Leer: kein Ort dafür.
const std::string &keyFolder()
{
    static const std::string path = [] {
        const char *dir = getenv("XDG_RUNTIME_DIR");
        if (!dir || !*dir) {
            return std::string();
        }
        return std::string(dir) + "/klecks-key";
    }();
    return path;
}

bool reach(int sock, const std::string &path)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof address.sun_path) {
        return false;
    }
    memcpy(address.sun_path, path.c_str(), path.size());
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &kPatience, sizeof kPatience);
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &kPatience, sizeof kPatience);
    return connect(sock, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0;
}

} // namespace

// Die Reserve, wenn ihr Programm noch lebt: Es hält die Datei gesperrt, nach seinem Ende
// (auch nach einem Absturz) gibt der Kernel die Sperre frei.
bool readReserve(Reserve *out)
{
    if (keyFolder().empty()) {
        return false;
    }

    const int file = open((keyFolder() + "/reserve").c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return false;
    }

    char text[96] = {};
    const bool alive = flock(file, LOCK_SH | LOCK_NB) != 0;
    const bool found = alive && read(file, text, sizeof text - 1) > 0 && parseReserve(text, out);
    close(file); // gibt auch eine eben bekommene Sperre frei
    return found;
}

// Was der Prozess auf der Karte belegt, 0 wenn unbekannt.
size_t usedBy(unsigned pid, const char *card)
{
    static void *const nvml = dlopen("libnvidia-ml.so.1", RTLD_LAZY);
    if (!nvml) {
        return 0;
    }

    static const auto init = reinterpret_cast<int (*)()>(dlsym(nvml, "nvmlInit_v2"));
    static const auto byBusId = reinterpret_cast<int (*)(const char *, void **)>(dlsym(nvml, "nvmlDeviceGetHandleByPciBusId_v2"));
    static const auto processes = reinterpret_cast<int (*)(void *, unsigned *, NvmlProcess *)>(dlsym(nvml, "nvmlDeviceGetComputeRunningProcesses_v3"));
    static const bool ready = init && byBusId && processes && init() == kNvmlSuccess;
    void *device = nullptr;
    if (!ready || byBusId(card, &device) != kNvmlSuccess) {
        return 0;
    }

    NvmlProcess list[kMaxProcesses];
    unsigned count = kMaxProcesses;
    if (processes(device, &count, list) != kNvmlSuccess) {
        return 0;
    }

    for (unsigned i = 0; i < count; ++i) {
        if (list[i].pid == pid && list[i].usedGpuMemory != kNotAvailable) {
            return size_t(list[i].usedGpuMemory);
        }
    }
    return 0;
}

bool askToPark()
{
    if (keyFolder().empty()) {
        return false;
    }

    const int sock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sock < 0) {
        return false;
    }

    const bool asked = reach(sock, keyFolder() + "/key.sock") && !receiveHead(sock).empty() &&
                       sendHead(sock, "{\"id\": 1, \"ask\": \"park\"}");
    const bool done = asked && receiveHead(sock).find("\"done\"") != std::string::npos;
    close(sock);
    return done;
}
