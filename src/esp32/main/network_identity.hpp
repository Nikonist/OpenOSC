#pragma once
#include "openosc/companion/protocol.hpp"
#include "hostname.hpp"
#include "nvs.h"

namespace openosc::companion {
inline constexpr char SettingsNamespace[] = "companion";
inline constexpr char ApPasswordKey[] = "ap_password";
inline constexpr char DevelopmentKey[] = "development";
inline constexpr char HostnameKey[] = "hostname";
bool networkName(char (&name)[ApNameBytes + 1]);
bool validApPassword(const char *password);
void loadApPassword(nvs_handle_t nvs, char (&password)[PasswordBytes + 1]);
// The saved hostname. Without a valid one, or without nvs, the default.
void loadHostname(nvs_handle_t nvs, Hostname::Text &name);
bool savedStation(nvs_handle_t nvs, char (&ssid)[SsidBytes + 1], char (&password)[PasswordBytes + 1]);
bool savedDevelopment(nvs_handle_t nvs);
bool savedDevelopment();
}
