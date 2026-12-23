// LTR-329ALS-01 ambient light sensor

#include "light_sensor.h"

#include <stdint.h>

#include "config.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define I2C_ADDR          0x29
#define REG_ALS_CONTR     0x80
#define REG_ALS_MEAS_RATE 0x85
#define REG_PART_ID       0x86
#define REG_DATA_CH1_LOW  0x88

#define TIMEOUT_MS 100

static const char *TAG = "light";
static i2c_master_dev_handle_t sensor;

static esp_err_t read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(sensor, &reg, 1, data, len, TIMEOUT_MS);
}

static esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = { reg, value };
    return i2c_master_transmit(sensor, data, sizeof(data), TIMEOUT_MS);
}

bool light_sensor_init(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));

    const i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = I2C_ADDR,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device_config, &sensor));

    // The sensor needs 100 ms after power-up before it can be configured
    vTaskDelay(pdMS_TO_TICKS(100));

    uint8_t part_id;
    esp_err_t err = read_regs(REG_PART_ID, &part_id, 1);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "LTR-329 not found: %s", esp_err_to_name(err));
        return false;
    }
    if ((part_id & 0xF0) != 0xA0) {
        ESP_LOGW(TAG, "unexpected part ID 0x%02X", part_id);
        return false;
    }

    // Active mode at gain 1x, then 100 ms integration every 100 ms
    err = write_reg(REG_ALS_CONTR, 0x01);
    if (err == ESP_OK) {
        err = write_reg(REG_ALS_MEAS_RATE, 0x01);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "configuration failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

bool light_sensor_read(float *lux)
{
    // The sensor locks its data registers from the read of 0x88 to the read of
    // 0x8B, so one burst gives CH0 and CH1 from the same measurement.
    uint8_t data[4];
    esp_err_t err = read_regs(REG_DATA_CH1_LOW, data, sizeof(data));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "read failed: %s", esp_err_to_name(err));
        return false;
    }

    const float ch1 = (data[1] << 8) | data[0];  // IR only
    const float ch0 = (data[3] << 8) | data[2];  // visible + IR
    const float ratio = ch0 + ch1 > 0 ? ch1 / (ch0 + ch1) : 0;

    if (ratio < 0.45f) {
        *lux = (1.7743f * ch0 + 1.1059f * ch1) / 6.0f;
    } else if (ratio < 0.64f) {
        *lux = (4.2785f * ch0 - 1.9548f * ch1) / 6.0f;
    } else if (ratio < 0.85f) {
        *lux = (0.5926f * ch0 + 0.1185f * ch1) / 6.0f;
    } else {
        *lux = 0;
    }
    return true;
}
