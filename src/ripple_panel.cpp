#include "ripple_panel.h"

#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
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

} // namespace

void servePanel(int app, int stop, int device, OpenDevice open)
{
    std::string buffer;
    uint8_t held = 0;
    sendToApp(app, initPacket());

    while (true) {
        // poll übergeht einen negativen Deskriptor (Ripple abgezogen).
        pollfd fds[] = {{stop, POLLIN, 0}, {app, POLLIN, 0}, {device, POLLIN, 0}};
        if (poll(fds, 3, device < 0 ? kRetryMs : -1) < 0 && errno != EINTR) {
            break;
        }
        if (fds[0].revents || (fds[1].revents && !answerApp(app, buffer))) {
            break;
        }

        if (device < 0) {
            device = open();
            if (device >= 0) {
                logMessage("Ripple: wieder da");
            }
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
}
