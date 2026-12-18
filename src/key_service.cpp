// Eine Nachricht ist: 4 Bytes Länge des Kopfes, 8 Bytes Länge der Bildpunkte, der Kopf (JSON), die Bildpunkte.
// Der Dienst grüßt zuerst, dann antwortet er:
//
//   Dienst ──► hello     wir ──► {"ask": "park"}     Dienst ──► {"status": "done"} oder "refused"
#include "key_service.h"

#include <cstdint>
#include <cstring>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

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

bool askToPark(const std::string &folder)
{
    const int sock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sock < 0) {
        return false;
    }

    const bool asked = reach(sock, folder + "/key.sock") && !receiveHead(sock).empty() &&
                       sendHead(sock, "{\"id\": 1, \"ask\": \"park\"}");
    const bool done = asked && receiveHead(sock).find("\"done\"") != std::string::npos;
    close(sock);
    return done;
}
