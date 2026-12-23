// Four daisy-chained MAX6969 LED drivers

#include "display.h"

#include "config.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_rom_sys.h"

static const int le_pins[] = PINS_LE;
#define NUM_CHIPS (sizeof(le_pins) / sizeof(le_pins[0]))

static void init_output(int pin)
{
    gpio_reset_pin(pin);
    gpio_set_level(pin, 0);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
}

void display_init(void)
{
    init_output(PIN_CLK);
    init_output(PIN_MOSI);
    for (int i = 0; i < NUM_CHIPS; i++) {
        init_output(le_pins[i]);
    }

    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 1000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    const ledc_channel_config_t channel = {
        .gpio_num = PIN_OE,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = DUTY_BRIGHTEST,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void display_show(frame_t frame)
{
    // MSB first, clocked in on the rising edge
    for (int bit = 63; bit >= 0; bit--) {
        gpio_set_level(PIN_MOSI, (frame >> bit) & 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_CLK, 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_CLK, 0);
        esp_rom_delay_us(1);
    }

    // Each chip latches on the falling edge of its LE
    for (int i = 0; i < NUM_CHIPS; i++) {
        gpio_set_level(le_pins[i], 1);
        esp_rom_delay_us(1);
        gpio_set_level(le_pins[i], 0);
        esp_rom_delay_us(1);
    }
}

void display_set_duty(int duty)
{
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}
