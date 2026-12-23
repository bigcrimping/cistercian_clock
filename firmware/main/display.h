#pragma once

#include "cistercian.h"

#define FRAME_ALL_ON UINT64_MAX

void display_init(void);
void display_show(frame_t frame);

// OE duty, 0-1023. Lower is brighter.
void display_set_duty(int duty);
