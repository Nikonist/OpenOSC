#include "local_name.hpp"
#include "esp_log.h"
#include "mdns.h"

namespace openosc::companion {
void LocalName::advertise(const char *host) {
    if (!running_) {
        const auto result = mdns_init();
        if (result != ESP_OK) {
            ESP_LOGW("local_name", "mDNS startup failed: %s", esp_err_to_name(result));
            return;
        }
        running_ = true;
    }
    const auto named = mdns_hostname_set(host);
    if (named != ESP_OK) {
        ESP_LOGW("local_name", "Cannot advertise %s.local: %s", host, esp_err_to_name(named));
        stop();
    }
}

void LocalName::stop() {
    if (!running_) return;
    mdns_free();
    running_ = false;
}
}
