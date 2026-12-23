// Cistercian clock: shows the position in the year on two Cistercian digits.
// Right digit: seconds in the current 2-hour block (0-7199).
// Left digit: number of 2-hour blocks since the start of the year.

#include <math.h>
#include <stdlib.h>
#include <time.h>

#include "cistercian.h"
#include "config.h"
#include "display.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "light_sensor.h"
#include "network.h"
#include "ota.h"
#include "portal.h"

#define BREATHE_STEP_MS    20
#define BREATHE_STEPS      150  // 3 s per cycle
#define DISPLAY_POLL_MS    100
#define LIGHT_UPDATE_POLLS 10   // read the light sensor once a second

static const char *TAG = "clock";

static float log_curve(float t)
{
    t = fminf(fmaxf(t, 0.0f), 1.0f);
    return logf(1.0f + BRIGHTNESS_LOG_K * t) / logf(1.0f + BRIGHTNESS_LOG_K);
}

#if DEBUG_MAPPING_MODE
static void step_through_mappings(void)
{
    for (int place = 1; place <= 1000; place *= 10) {
        for (int digit = 0; digit <= 9; digit++) {
            const int value = digit * place;
            ESP_LOGI(TAG, "mapping %d", value);
            display_show(cistercian_seconds(value) | cistercian_blocks(value));
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
}
#endif

static bool setup_needed(void)
{
    return !wifi_has_credentials() || esp_timer_get_time() > SETUP_DELAY_S * 1000000LL;
}

// The LEDs fade in and out until NTP has set the time: all of them normally,
// only the two vertical lines while the WiFi setup portal is up
static void wait_for_time(void)
{
    bool services_started = false;
    bool portal_started = false;

    display_show(FRAME_ALL_ON);
    for (int step = 0; !time_is_synced(); step = (step + 1) % BREATHE_STEPS) {
        const float wave = (sinf(2.0f * (float)M_PI * step / BREATHE_STEPS) + 1.0f) / 2.0f;
        display_set_duty(DUTY_BRIGHTEST + (DUTY_DIMMEST - DUTY_BRIGHTEST) * log_curve(wave));

        if (!services_started && wifi_is_connected()) {
            services_started = true;
            portal_stop();  // frees port 80 for the update page
            display_show(FRAME_ALL_ON);
            ota_start();
            time_sync_start();
        } else if (!services_started && !portal_started && setup_needed()) {
            portal_started = true;
            portal_start();
            display_show(cistercian_seconds(0) | cistercian_blocks(0));
        }
        vTaskDelay(pdMS_TO_TICKS(BREATHE_STEP_MS));
    }
    display_set_duty(DUTY_BRIGHTEST);
}

static void update_brightness(void)
{
    static int current_duty = DUTY_BRIGHTEST;

    float lux;
    if (!light_sensor_read(&lux)) {
        return;
    }
    const float light = fmaxf(0.0f, (lux + LIGHT_OFFSET) * LIGHT_GAIN);
    const float level = log_curve(powf(fminf(1.0f, light / 1000.0f), LIGHT_GAMMA));
    const int duty = DUTY_DIMMEST - (DUTY_DIMMEST - DUTY_BRIGHTEST) * level;

    if (abs(duty - current_duty) > 5) {  // ignore flicker
        current_duty = duty;
        display_set_duty(duty);
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "firmware %s", esp_app_get_description()->version);

    display_init();
#if DEBUG_MAPPING_MODE
    step_through_mappings();
#endif
    display_show(FRAME_ALL_ON);

    const bool has_light_sensor = light_sensor_init();
    if (!has_light_sensor) {
        ESP_LOGW(TAG, "no light sensor, using full brightness");
    }

    wifi_start();
    wait_for_time();

    time_t shown = 0;
    for (int poll = 0;; poll = (poll + 1) % LIGHT_UPDATE_POLLS) {
        const time_t now = time(NULL);
        if (now != shown) {
            shown = now;
            display_show(cistercian_time(now + (time_t)(TIMEZONE_OFFSET * 3600)));
        }
        if (has_light_sensor && poll == 0) {
            update_brightness();
        }
        vTaskDelay(pdMS_TO_TICKS(DISPLAY_POLL_MS));
    }
}
