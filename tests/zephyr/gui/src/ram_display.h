// MIT License - see LICENSE
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What reached the display since the stats were last taken. */
struct nt_ram_display_stats {
    uint32_t writes;     /* calls of display_write() */
    uint32_t incomplete; /* of them, those that said that more of the frame follows */
    uint32_t errors;     /* writes that were refused */
    uint32_t pixels;     /* pixels written */
    uint16_t last_x, last_y, last_width, last_height;
};

/* The RGB565 pixel at x, y. */
uint16_t nt_ram_display_pixel(int x, int y);
/* The stats, which start again from zero. */
struct nt_ram_display_stats nt_ram_display_take_stats(void);

#ifdef __cplusplus
}
#endif
