// Which LEDs make up each Cistercian digit

#include "cistercian.h"

#define SECONDS_PER_BLOCK 7200  // 2 hours

// Output `out` (0-15) of LED driver `chip` (1-4, as U1-U4 on the schematic)
#define LED(chip, out) (1ULL << (((chip) - 1) * 16 + (out)))

typedef struct {
    frame_t stave;          // vertical line, lit for every value
    frame_t strokes[4][10]; // [ones, tens, hundreds, thousands][0-9]
} digit_map_t;

static const digit_map_t seconds_map = {
    .stave = LED(4, 1) | LED(2, 4) | LED(4, 0) | LED(2, 8) | LED(3, 3),
    .strokes = {
        {
            [0] = 0,
            [1] = LED(2, 0),
            [2] = LED(2, 9),
            [3] = LED(2, 11) | LED(2, 5),
            [4] = LED(2, 7) | LED(2, 2),
            [5] = LED(2, 7) | LED(2, 2) | LED(2, 0),
            [6] = LED(2, 1),
            [7] = LED(2, 0) | LED(2, 1),
            [8] = LED(2, 9) | LED(2, 1),
            [9] = LED(2, 9) | LED(2, 0) | LED(2, 1),
        },
        {
            [0] = 0,
            [1] = LED(2, 15),
            [2] = LED(2, 10),
            [3] = LED(2, 3) | LED(2, 12),
            [4] = LED(2, 6) | LED(2, 14),
            [5] = LED(2, 6) | LED(2, 14) | LED(2, 15),
            [6] = LED(2, 13),
            [7] = LED(2, 15) | LED(2, 13),
            [8] = LED(2, 13) | LED(2, 10),
            [9] = LED(2, 15) | LED(2, 13) | LED(2, 10),
        },
        {
            [0] = 0,
            [1] = LED(4, 7),
            [2] = LED(4, 2),
            [3] = LED(4, 5) | LED(4, 3),
            [4] = LED(4, 6) | LED(4, 4),
            [5] = LED(4, 7) | LED(4, 6) | LED(4, 4),
            [6] = LED(4, 8),
            [7] = LED(4, 8) | LED(4, 7),
            [8] = LED(4, 8) | LED(4, 2),
            [9] = LED(4, 8) | LED(4, 7) | LED(4, 2),
        },
        {
            [0] = 0,
            [1] = LED(4, 9),
            [2] = LED(4, 15),
            [3] = LED(4, 10) | LED(4, 13),
            [4] = LED(4, 11) | LED(4, 12),
            [5] = LED(4, 9) | LED(4, 11) | LED(4, 12),
            [6] = LED(4, 14),
            [7] = LED(4, 9) | LED(4, 14),
            [8] = LED(4, 15) | LED(4, 14),
            [9] = LED(4, 9) | LED(4, 15) | LED(4, 14),
        },
    },
};

static const digit_map_t blocks_map = {
    .stave = LED(3, 8) | LED(1, 9) | LED(1, 6),
    .strokes = {
        {
            [0] = 0,
            [1] = LED(1, 15),
            [2] = LED(1, 7),
            [3] = LED(1, 1) | LED(1, 5),
            [4] = LED(1, 2) | LED(1, 4),
            [5] = LED(1, 2) | LED(1, 0) | LED(1, 4),
            [6] = LED(1, 3),
            [7] = LED(1, 3) | LED(1, 0),
            [8] = LED(1, 3) | LED(1, 7),
            [9] = LED(1, 3) | LED(1, 0) | LED(1, 7),
        },
        {
            [0] = 0,
            [1] = LED(1, 15),
            [2] = LED(1, 8),
            [3] = LED(1, 10) | LED(1, 14),
            [4] = LED(1, 13) | LED(1, 12),
            [5] = LED(1, 13) | LED(1, 15) | LED(1, 12),
            [6] = LED(1, 11),
            [7] = LED(1, 11) | LED(1, 15),
            [8] = LED(1, 11) | LED(1, 8),
            [9] = LED(1, 11) | LED(1, 15) | LED(1, 8),
        },
        {
            [0] = 0,
            [1] = LED(3, 4),
            [2] = LED(3, 0),
            [3] = LED(3, 6) | LED(3, 1),
            [4] = LED(3, 5) | LED(3, 2),
            [5] = LED(3, 4) | LED(3, 5) | LED(3, 2),
            [6] = LED(3, 7),
            [7] = LED(3, 7) | LED(3, 4),
            [8] = LED(3, 7) | LED(3, 0),
            [9] = LED(3, 7) | LED(3, 4) | LED(3, 0),
        },
        {
            [0] = 0,
            [1] = LED(3, 10),
            [2] = LED(3, 15),
            [3] = LED(3, 14) | LED(3, 12),
            [4] = LED(3, 9) | LED(3, 13),
            [5] = LED(3, 9) | LED(3, 10) | LED(3, 13),
            [6] = LED(3, 11),
            [7] = LED(3, 10) | LED(3, 11),
            [8] = LED(3, 15) | LED(3, 11),
            [9] = LED(3, 15) | LED(3, 10) | LED(3, 11),
        },
    },
};

static frame_t build(const digit_map_t *map, int value)
{
    frame_t frame = map->stave;
    for (int place = 0; place < 4; place++) {
        frame |= map->strokes[place][value % 10];
        value /= 10;
    }
    return frame;
}

frame_t cistercian_seconds(int value)
{
    return build(&seconds_map, value);
}

frame_t cistercian_blocks(int value)
{
    return build(&blocks_map, value);
}

frame_t cistercian_time(time_t local)
{
    struct tm tm;
    gmtime_r(&local, &tm);
    const int seconds = ((tm.tm_yday * 24 + tm.tm_hour) * 60 + tm.tm_min) * 60 + tm.tm_sec;

    return cistercian_seconds(seconds % SECONDS_PER_BLOCK) |
           cistercian_blocks(seconds / SECONDS_PER_BLOCK);
}
