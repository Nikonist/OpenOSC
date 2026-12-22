#pragma once
#include "hostname.hpp"
#include <cstdint>
#include <mutex>

namespace openosc::companion {
// The module's own hostname (Hostname), kept in NVS beside the other network settings (loadHostname,
// which Recovery reads it with). The web administration task saves it; the main loop and the httpd
// tasks read it.
class ModuleHostname {
public:
    enum class SaveResult { Saved, Invalid, StorageFailure };

    ModuleHostname();
    // Reads the saved name. A missing, unreadable or invalid one gives the default.
    void load();
    // Normalizes the name, stores it in NVS and only then makes it current.
    SaveResult save(const char *name);
    void text(Hostname::Text &out) const;
    // True when origin is http://<name>.local, or http://<ipv4> for the address the request arrived at.
    bool matchesHttpOrigin(const char *origin, uint32_t ipv4) const;

private:
    mutable std::mutex mutex_; // Guards name_ for readers on other tasks.
    Hostname::Text name_{};
};
}
