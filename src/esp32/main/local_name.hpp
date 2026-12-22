#pragma once

namespace openosc::companion {
// The module's <host>.local address in multicast DNS.
class LocalName {
public:
    // Starts the responder when it is stopped. A running one moves to the name and announces it. The
    // earlier name stays in a client's cache until its record expires (two minutes at most).
    void advertise(const char *host);
    void stop();

private:
    bool running_ = false;
};
}
