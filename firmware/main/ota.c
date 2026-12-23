// Firmware updates over WiFi.
//
//   GET  /         upload page
//   GET  /version  version of the running firmware
//   POST /update   new firmware image as the body, with the password in the
//                  X-OTA-Password header
//
// The password is in a custom header, not in HTTP basic auth, so that another
// website open in the browser can't make it send an update.

#include "ota.h"

#include <stdbool.h>
#include <string.h>

#include "config.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

_Static_assert(sizeof(OTA_PASSWORD) - 1 >= 8, "set OTA_PASSWORD in secrets.h to at least 8 characters");

#define MAX_RECV_TIMEOUTS 5  // in a row, 5 s each

static const char *TAG = "ota";

static bool password_ok(httpd_req_t *req)
{
    char given[sizeof(OTA_PASSWORD)] = { 0 };
    if (httpd_req_get_hdr_value_str(req, "X-OTA-Password", given, sizeof(given)) != ESP_OK) {
        return false;  // missing or too long
    }
    // Compare every byte, so the response time says nothing about the password
    uint8_t diff = 0;
    for (size_t i = 0; i < sizeof(given); i++) {
        diff |= given[i] ^ OTA_PASSWORD[i];
    }
    return diff == 0;
}

// Write the request body to the partition. Returns NULL, or what went wrong.
static const char *receive_image(httpd_req_t *req, const esp_partition_t *partition)
{
    static char buf[4096];

    esp_ota_handle_t ota;
    esp_err_t err = esp_ota_begin(partition, OTA_WITH_SEQUENTIAL_WRITES, &ota);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin: %s", esp_err_to_name(err));
        return "Could not start the update";
    }

    int timeouts = 0;
    for (size_t remaining = req->content_len; remaining > 0;) {
        const size_t want = remaining < sizeof(buf) ? remaining : sizeof(buf);
        const int got = httpd_req_recv(req, buf, want);
        if (got == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < MAX_RECV_TIMEOUTS) {
            continue;
        }
        if (got <= 0) {
            esp_ota_abort(ota);
            return "Upload interrupted";
        }
        timeouts = 0;

        err = esp_ota_write(ota, buf, got);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_write: %s", esp_err_to_name(err));
            esp_ota_abort(ota);
            return "Not a firmware image, or the flash write failed";
        }
        remaining -= got;
    }

    err = esp_ota_end(ota);  // also checks the image's chip type and SHA-256
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end: %s", esp_err_to_name(err));
        return "The firmware image is not valid";
    }

    esp_app_desc_t desc;
    if (esp_ota_get_partition_description(partition, &desc) != ESP_OK ||
        strncmp(desc.project_name, esp_app_get_description()->project_name, sizeof(desc.project_name)) != 0) {
        return "This firmware is for another project";
    }

    err = esp_ota_set_boot_partition(partition);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition: %s", esp_err_to_name(err));
        return "Could not switch to the new firmware";
    }
    ESP_LOGI(TAG, "version %s written to %s", desc.version, partition->label);
    return NULL;
}

static esp_err_t update_handler(httpd_req_t *req)
{
    if (!password_ok(req)) {
        ESP_LOGW(TAG, "update refused: wrong password");
        vTaskDelay(pdMS_TO_TICKS(1000));  // slow down guessing
        return httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Wrong password");
    }

    const esp_partition_t *partition = esp_ota_get_next_update_partition(NULL);
    if (req->content_len == 0 || req->content_len > partition->size) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "The file is empty or too big");
    }

    ESP_LOGI(TAG, "receiving %u bytes", (unsigned)req->content_len);
    const char *error = receive_image(req, partition);
    if (error != NULL) {
        ESP_LOGE(TAG, "update failed: %s", error);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error);
    }

    httpd_resp_sendstr(req, "Update done, restarting\n");
    vTaskDelay(pdMS_TO_TICKS(1000));  // let the response out
    esp_restart();
}

static esp_err_t page_handler(httpd_req_t *req)
{
    extern const char start[] asm("_binary_ota_html_start");
    extern const char end[] asm("_binary_ota_html_end");
    return httpd_resp_send(req, start, end - start);
}

static esp_err_t version_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, esp_app_get_description()->version);
}

void ota_start(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.lru_purge_enable = true;

    httpd_handle_t server;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = page_handler },
        { .uri = "/version", .method = HTTP_GET, .handler = version_handler },
        { .uri = "/update", .method = HTTP_POST, .handler = update_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &uris[i]));
    }

    // Only an updated firmware has a state to confirm, not one flashed over USB
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
        ESP_LOGI(TAG, "new firmware confirmed");
    }
    ESP_LOGI(TAG, "update page at http://%s.local/", HOSTNAME);
}
