#include "network.h"

#include <string.h>
#include <sys/time.h>

#include "config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "portal.h"

#define RECONNECT_DELAY_US        (5 * 1000 * 1000)
#define RECONNECT_DELAY_PORTAL_US (30 * 1000 * 1000)  // attempts disturb the access point

#define NVS_NAMESPACE "wifi"

static const char *TAG = "network";

static esp_timer_handle_t reconnect_timer;
static bool has_credentials;
static volatile bool access_point_on;
static volatile bool connected;
static volatile bool synced;

static void schedule_reconnect(void)
{
    esp_timer_start_once(reconnect_timer, access_point_on ? RECONNECT_DELAY_PORTAL_US : RECONNECT_DELAY_US);
}

static void reconnect(void *arg)
{
    if (portal_in_use()) {
        schedule_reconnect();
    } else {
        esp_wifi_connect();
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (has_credentials) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        connected = false;
        ESP_LOGW(TAG, "WiFi disconnected (reason %d), retrying", event->reason);
        schedule_reconnect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        connected = true;
        ESP_LOGI(TAG, "WiFi connected, IP address " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

// Fills in the station config. False if no network has been saved.
static bool load_credentials(wifi_config_t *config)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return false;
    }
    char ssid[33], password[65];
    size_t ssid_size = sizeof(ssid), password_size = sizeof(password);
    const bool found = nvs_get_str(nvs, "ssid", ssid, &ssid_size) == ESP_OK &&
                       nvs_get_str(nvs, "password", password, &password_size) == ESP_OK;
    nvs_close(nvs);
    if (found) {
        // At full length the fields have no terminator, and the sizes include it
        memcpy(config->sta.ssid, ssid, ssid_size - 1);
        memcpy(config->sta.password, password, password_size - 1);
    }
    return found;
}

esp_err_t wifi_save_credentials(const char *ssid, const char *password)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(nvs, "ssid", ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, "password", password);
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

void wifi_start(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_netif_set_hostname(netif, HOSTNAME));
    esp_netif_create_default_wifi_ap();

    // Answer to HOSTNAME.local, which needs no support from the router
    ESP_ERROR_CHECK(mdns_init());
    ESP_ERROR_CHECK(mdns_hostname_set(HOSTNAME));
    ESP_ERROR_CHECK(mdns_service_add("Cistercian Clock", "_http", "_tcp", 80, NULL, 0));

    const esp_timer_create_args_t timer_args = { .callback = reconnect, .name = "reconnect" };
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &reconnect_timer));

    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    wifi_config_t config = { 0 };
    has_credentials = load_credentials(&config);

    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    if (has_credentials) {
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    }
    ESP_ERROR_CHECK(esp_wifi_start());
}

bool wifi_has_credentials(void)
{
    return has_credentials;
}

void wifi_set_access_point(bool on)
{
    access_point_on = on;
    ESP_ERROR_CHECK(esp_wifi_set_mode(on ? WIFI_MODE_APSTA : WIFI_MODE_STA));
    if (on) {
        wifi_config_t config = {
            .ap = {
                .ssid = SETUP_SSID,
                .ssid_len = sizeof(SETUP_SSID) - 1,
                .channel = 1,
                .authmode = WIFI_AUTH_OPEN,
                .max_connection = 4,
            },
        };
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &config));
    }
}

bool wifi_is_connected(void)
{
    return connected;
}

static void on_time_sync(struct timeval *tv)
{
    ESP_LOGI(TAG, "time synced, Unix time %lld", (long long)tv->tv_sec);
    synced = true;
}

void time_sync_start(void)
{
    static const char *const servers[] = { NTP_SERVERS };
    const size_t count = sizeof(servers) / sizeof(servers[0]);
    _Static_assert(sizeof(servers) / sizeof(servers[0]) <= CONFIG_LWIP_SNTP_MAX_SERVERS,
                   "raise CONFIG_LWIP_SNTP_MAX_SERVERS to use more NTP servers");

    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(servers[0]);
    config.num_of_servers = count;
    for (size_t i = 0; i < count; i++) {
        config.servers[i] = servers[i];
    }
    config.sync_cb = on_time_sync;
    ESP_ERROR_CHECK(esp_netif_sntp_init(&config));
}

bool time_is_synced(void)
{
    return synced;
}
