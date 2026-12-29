#include "ripple_panel.h"

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "log.h"
#include "ripple_map.h"

namespace {

constexpr int kRetryMs = 1000; // so oft nach einem abgezogenen Ripple sehen

bool retryLater()
{
    return errno == EAGAIN || errno == EINTR;
}

// Ohne Warten: Liest Resolve nicht mehr, weil es gerade anhält, darf der Dienst nicht hängen. Ein
// verlorener Dreh ist dann egal.
void sendToApp(int app, const std::string &packets)
{
    if (!packets.empty()) {
        (void)!send(app, packets.data(), packets.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
    }
}

// Liest Resolves Pakete und beantwortet Statusfragen; false, wenn Resolve aufgelegt hat.
bool answerApp(int app, std::string &buffer)
{
    char data[4096];
    const ssize_t n = recv(app, data, sizeof data, MSG_DONTWAIT);
    if (n <= 0) {
        return n < 0 && retryLater();
    }

    buffer.append(data, size_t(n));
    for (int left = takeStatusRequests(buffer); left > 0; left--) {
        sendToApp(app, statusPacket());
    }
    return true;
}

// Liest einen Bericht und schickt ihn weiter; false, wenn der Ripple weg ist.
bool forwardReport(int device, int app, uint8_t &held)
{
    uint8_t report[64];
    const ssize_t n = read(device, report, sizeof report);
    if (n <= 0) {
        return n < 0 && retryLater();
    }
    if (size_t(n) == kRippleReport) {
        sendToApp(app, rippleToPanel(report, held));
    }
    return true;
}

enum class PanelEnd { Stopped, HungUp };

// Eine Verbindung, von der Anmeldung bis zum Auflegen.
PanelEnd serveApp(int app, int stop, OpenDevice open)
{
    std::string buffer;
    uint8_t held = 0;
    int device = open();
    PanelEnd end = PanelEnd::HungUp;
    sendToApp(app, initPacket());

    while (true) {
        // poll übergeht einen negativen Deskriptor (Ripple abgezogen).
        pollfd fds[] = {{stop, POLLIN, 0}, {app, POLLIN, 0}, {device, POLLIN, 0}};
        if (poll(fds, 3, device < 0 ? kRetryMs : -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (fds[0].revents) {
            end = PanelEnd::Stopped;
            break;
        }
        if (fds[1].revents && !answerApp(app, buffer)) {
            break;
        }

        if (device < 0) {
            device = open();
            continue;
        }
        if (fds[2].revents && !forwardReport(device, app, held)) {
            logMessage("Ripple: abgezogen, warte auf ihn");
            close(device);
            device = -1;
            held = 0;
        }
    }

    if (device >= 0) {
        close(device);
    }
    return end;
}

// Der Socket, an dem Resolve anruft; -1 bei einem Fehler.
int listenAt(const char *path)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof address.sun_path) {
        return -1;
    }
    strcpy(address.sun_path, path);

    const int server = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    unlink(path); // Rest einer früheren Sitzung
    if (server >= 0 && bind(server, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0
        && listen(server, 1) == 0) {
        return server;
    }
    logMessage("Ripple: Socket %s: %m", path);
    if (server >= 0) {
        close(server);
    }
    return -1;
}

} // namespace

bool servePanel(const char *path, int stop, OpenDevice open)
{
    const int server = listenAt(path);
    if (server < 0) {
        return false;
    }

    while (true) {
        pollfd fds[] = {{stop, POLLIN, 0}, {server, POLLIN, 0}};
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (fds[0].revents) {
            break;
        }
        const int app = accept4(server, nullptr, nullptr, SOCK_CLOEXEC);
        if (app < 0) {
            continue;
        }

        logMessage("Ripple: Resolve verbunden");
        const PanelEnd end = serveApp(app, stop, open);
        close(app);
        if (end == PanelEnd::Stopped) {
            break;
        }
    }
    close(server);
    unlink(path);
    return true;
}
