#include "module_hostname.hpp"
#include "network_identity.hpp"
#include "lwip/sockets.h"
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace openosc::companion {
ModuleHostname::ModuleHostname() { std::strcpy(name_, Hostname::Default); }

void ModuleHostname::load() {
    Hostname::Text name;
    nvs_handle_t nvs = 0;
    const bool open = nvs_open(SettingsNamespace, NVS_READONLY, &nvs) == ESP_OK;
    loadHostname(open ? nvs : 0, name);
    if (open) nvs_close(nvs);
    const std::lock_guard lock(mutex_);
    std::strcpy(name_, name);
}

ModuleHostname::SaveResult ModuleHostname::save(const char *input) {
    Hostname::Text name{};
    if (!Hostname::normalize(input, name)) return SaveResult::Invalid;
    {
        const std::lock_guard lock(mutex_);
        if (!std::strcmp(name, name_)) return SaveResult::Saved;
    }
    nvs_handle_t nvs;
    if (nvs_open(SettingsNamespace, NVS_READWRITE, &nvs) != ESP_OK) return SaveResult::StorageFailure;
    const bool stored = nvs_set_str(nvs, HostnameKey, name) == ESP_OK && nvs_commit(nvs) == ESP_OK;
    nvs_close(nvs);
    if (!stored) return SaveResult::StorageFailure;
    const std::lock_guard lock(mutex_);
    std::strcpy(name_, name);
    return SaveResult::Saved;
}

void ModuleHostname::text(Hostname::Text &out) const {
    const std::lock_guard lock(mutex_);
    std::strcpy(out, name_);
}

bool ModuleHostname::matchesHttpOrigin(const char *origin, uint32_t ipv4) const {
    Hostname::Text name;
    text(name);
    char expected[sizeof "http://.local" + Hostname::Bytes];
    std::snprintf(expected, sizeof expected, "http://%s.local", name);
    if (!strcasecmp(origin, expected)) return true;
    if (!ipv4) return false;
    const in_addr ip{htonl(ipv4)};
    char address[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &ip, address, sizeof address)) return false;
    std::snprintf(expected, sizeof expected, "http://%s", address);
    return !strcasecmp(origin, expected);
}
}
