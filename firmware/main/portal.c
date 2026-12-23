#include "portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "network.h"
#include "portal_proto.h"

#define PORTAL_URL  "http://192.168.4.1/"  // ESP-IDF's default access point address
#define MAX_RESULTS 20
#define IN_USE_US   (5 * 60 * 1000000LL)

static const uint8_t portal_ip[4] = { 192, 168, 4, 1 };
static const char *TAG = "portal";

static httpd_handle_t server;
static volatile bool running;
static volatile int64_t last_scan_us;

static esp_err_t page_handler(httpd_req_t *req)
{
    extern const char start[] asm("_binary_setup_html_start");
    extern const char end[] asm("_binary_setup_html_end");
    return httpd_resp_send(req, start, end - start);
}

// The networks in range, as [{"ssid":"...","rssi":-50,"open":false}, ...]
static esp_err_t scan_handler(httpd_req_t *req)
{
    last_scan_us = esp_timer_get_time();

    // Takes about 2 seconds. Fails if a connection attempt is in progress.
    esp_err_t err = esp_wifi_scan_start(NULL, true);
    uint16_t count = MAX_RESULTS;
    wifi_ap_record_t *records = calloc(MAX_RESULTS, sizeof(*records));
    if (err == ESP_OK && records != NULL) {
        err = esp_wifi_scan_get_ap_records(&count, records);
    }
    if (err != ESP_OK || records == NULL) {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
        free(records);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Scan failed");
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(req, "[");
    for (int i = 0; i < count; i++) {
        char ssid[6 * 32 + 1];
        char item[sizeof(ssid) + 48];
        json_escape((const char *)records[i].ssid, ssid, sizeof(ssid));
        snprintf(item, sizeof(item), "%s{\"ssid\":\"%s\",\"rssi\":%d,\"open\":%s}", i > 0 ? "," : "",
                 ssid, records[i].rssi, records[i].authmode == WIFI_AUTH_OPEN ? "true" : "false");
        httpd_resp_sendstr_chunk(req, item);
    }
    free(records);
    httpd_resp_sendstr_chunk(req, "]");
    return httpd_resp_sendstr_chunk(req, NULL);
}

// Empty for an open network, 8-63 characters, or a 64-digit hex key
static bool password_valid(const char *password)
{
    const size_t len = strlen(password);
    if (len == 64) {
        return strspn(password, "0123456789abcdefABCDEF") == 64;
    }
    return len == 0 || (len >= 8 && len <= 63);
}

static esp_err_t save_handler(httpd_req_t *req)
{
    char body[512];  // the longest name and password, fully %-encoded, fit
    if (req->content_len >= sizeof(body)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Too much data");
    }
    size_t len = 0;
    while (len < req->content_len) {
        const int got = httpd_req_recv(req, body + len, req->content_len - len);
        if (got <= 0) {
            return ESP_FAIL;
        }
        len += got;
    }
    body[len] = '\0';

    char ssid[33], password[65];
    if (!form_field(body, "ssid", ssid, sizeof(ssid)) || ssid[0] == '\0') {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "The network name must be 1 to 32 characters");
    }
    if (!form_field(body, "password", password, sizeof(password)) || !password_valid(password)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                                   "The password must be 8 to 63 characters, or empty for an open network");
    }

    const esp_err_t err = wifi_save_credentials(ssid, password);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "saving failed: %s", esp_err_to_name(err));
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not save");
    }

    ESP_LOGI(TAG, "WiFi details saved, restarting");
    httpd_resp_sendstr(req, "Saved. The clock is restarting and will join your WiFi.");
    vTaskDelay(pdMS_TO_TICKS(1500));  // let the response out
    esp_restart();
}

// Send every other address to the setup page. Phones and computers look for
// such a redirect when they join a network, and then open the page themselves.
static esp_err_t redirect_handler(httpd_req_t *req, httpd_err_code_t error)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", PORTAL_URL);
    return httpd_resp_sendstr(req, "WiFi setup");  // iOS ignores an empty reply
}

// Answer every DNS query with the address of the clock
static void dns_task(void *arg)
{
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    const struct timeval timeout = { .tv_sec = 1 };  // to notice when to stop

    if (sock < 0 || bind(sock, (const struct sockaddr *)&address, sizeof(address)) != 0) {
        ESP_LOGE(TAG, "DNS failed to start; the page is still at " PORTAL_URL);
    } else {
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        while (running) {
            uint8_t packet[512];
            struct sockaddr_in from;
            socklen_t from_len = sizeof(from);
            const int got = recvfrom(sock, packet, sizeof(packet), 0, (struct sockaddr *)&from, &from_len);
            const size_t len = got > 0 ? dns_reply(packet, got, sizeof(packet), portal_ip) : 0;
            if (len > 0) {
                sendto(sock, packet, len, 0, (struct sockaddr *)&from, from_len);
            }
        }
    }
    if (sock >= 0) {
        close(sock);
    }
    vTaskDelete(NULL);
}

void portal_start(void)
{
    wifi_set_access_point(true);
    running = true;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 6144;
    config.max_open_sockets = 6;  // of lwIP's 10: the server needs 3 more, DNS 1
    config.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = page_handler },
        { .uri = "/scan", .method = HTTP_GET, .handler = scan_handler },
        { .uri = "/save", .method = HTTP_POST, .handler = save_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &uris[i]));
    }
    ESP_ERROR_CHECK(httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, redirect_handler));

    xTaskCreate(dns_task, "dns", 3072, NULL, 4, NULL);
    ESP_LOGI(TAG, "join the WiFi network \"%s\" to set up the clock", SETUP_SSID);
}

void portal_stop(void)
{
    if (!running) {
        return;
    }
    running = false;
    httpd_stop(server);
    wifi_set_access_point(false);
}

bool portal_in_use(void)
{
    return running && last_scan_us != 0 && esp_timer_get_time() - last_scan_us < IN_USE_US;
}
