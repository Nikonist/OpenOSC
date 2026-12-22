#pragma once
#include "network.hpp"
#include "file_mailbox.hpp"
#include "remote_scpi.hpp"
#include "signal_snapshot.hpp"
#include "swd/swd_check.hpp"
#include "esp_http_server.h"

namespace openosc::companion {
class Portal {
public:
    Portal(Network &network, FileMailbox &files, RemoteScpi &remote, const SignalSnapshot &signal,
           ScpiTrustedHosts &trustedScpiHosts, ModuleHostname &hostname)
        : network_(network), files_(files), remote_(remote), signal_(signal), trustedScpiHosts_(trustedScpiHosts),
          hostname_(hostname) {}
    void poll(bool up, bool swdReady);
    void stop();
    bool updating() const { return updating_.load(); }
    bool hasClients() const { return clients_.load() != 0; }
    void swdResult(SwdCheck check) { swdCheck_.store(check); }
private:
    static esp_err_t connect(httpd_handle_t server, int);
    static void disconnect(httpd_handle_t server, int socket);
    static esp_err_t request(httpd_req_t *request);
    static esp_err_t redirect(httpd_req_t *request, httpd_err_code_t);
    esp_err_t serve(httpd_req_t *request);
    esp_err_t settingsPage(httpd_req_t *request);
    esp_err_t remoteSettings(httpd_req_t *request);
    esp_err_t scpiHostSettings(httpd_req_t *request);
    esp_err_t hostnameSettings(httpd_req_t *request);
    // A request sent from the admin page at the module's own .local name or IPv4 address.
    bool localAdmin(httpd_req_t *request) const;
    // 403 for any other page: where to open the admin page to `task` ("edit trusted hostnames").
    esp_err_t localAdminOnly(httpd_req_t *request, const char *task) const;
    esp_err_t update(httpd_req_t *request, bool recovery);
    Network &network_;
    FileMailbox &files_;
    RemoteScpi &remote_;
    const SignalSnapshot &signal_;
    ScpiTrustedHosts &trustedScpiHosts_;
    ModuleHostname &hostname_;
    httpd_handle_t server_ = nullptr;
    std::atomic<bool> updating_{false};
    std::atomic<bool> swdReady_{false};
    std::atomic<SwdCheck> swdCheck_{SwdCheck{}};
    std::atomic<unsigned> clients_{0};
};
}
