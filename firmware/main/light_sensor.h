#pragma once

#include <stdbool.h>

// False if the sensor is missing or doesn't answer as expected
bool light_sensor_init(void);

// False if the read failed, in which case *lux is unchanged
bool light_sensor_read(float *lux);
