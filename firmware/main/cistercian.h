#pragma once

#include <stdint.h>
#include <time.h>

// One bit per LED, in shift order: bits 0-15 are U1 OUT0-15, 16-31 are U2, ...
typedef uint64_t frame_t;

#define CISTERCIAN_MAX 9999

// LEDs for a value (0..CISTERCIAN_MAX) on the right (seconds) digit
frame_t cistercian_seconds(int value);

// LEDs for a value (0..CISTERCIAN_MAX) on the left (2-hour block) digit
frame_t cistercian_blocks(int value);

// Both digits for a Unix time that already includes the timezone offset
frame_t cistercian_time(time_t local);
