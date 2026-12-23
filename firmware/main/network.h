#pragma once

#include <stdbool.h>

#include "esp_err.h"

// Connect to the saved WiFi network, if there is one, and reconnect in the
// background whenever the connection drops
void wifi_start(void);
bool wifi_has_credentials(void);
bool wifi_is_connected(void);

// Takes effect after a restart
esp_err_t wifi_save_credentials(const char *ssid, const char *password);

// The open access point of the setup portal
void wifi_set_access_point(bool on);

// Start NTP. It retries until it succeeds, then re-syncs once a day.
void time_sync_start(void);
bool time_is_synced(void);
