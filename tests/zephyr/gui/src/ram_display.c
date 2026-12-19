// MIT License - see LICENSE

/* A display of RGB565 pixels held in RAM, for the test: what Nt writes can be read back with display_read() or
 * nt_ram_display_pixel(), and the writes are counted.
 */
#define DT_DRV_COMPAT nt_ram_display

#include "ram_display.h"

#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>

#define RAM_WIDTH DT_INST_PROP(0, width)
#define RAM_HEIGHT DT_INST_PROP(0, height)

static uint16_t ram_pixels[RAM_WIDTH * RAM_HEIGHT];
static struct nt_ram_display_stats ram_stats;

static int ram_write(const struct device *dev, const uint16_t x, const uint16_t y,
                     const struct display_buffer_descriptor *desc, const void *buf) {
    (void)dev;
    if (desc->width > desc->pitch || x + desc->width > RAM_WIDTH || y + desc->height > RAM_HEIGHT ||
        desc->buf_size < (uint32_t)desc->pitch * desc->height * 2U) {
        ram_stats.errors++;
        return -EINVAL;
    }
    const uint8_t *src = buf;
    for (uint16_t row = 0; row < desc->height; ++row) {
        memcpy(&ram_pixels[(y + row) * RAM_WIDTH + x], src + (size_t)row * desc->pitch * 2U, (size_t)desc->width * 2U);
    }
    ram_stats.writes++;
    if (desc->frame_incomplete) {
        ram_stats.incomplete++;
    }
    ram_stats.last_x = x;
    ram_stats.last_y = y;
    ram_stats.last_width = desc->width;
    ram_stats.last_height = desc->height;
    ram_stats.pixels += (uint32_t)desc->width * desc->height;
    return 0;
}

static int ram_read(const struct device *dev, const uint16_t x, const uint16_t y,
                    const struct display_buffer_descriptor *desc, void *buf) {
    (void)dev;
    if (x + desc->width > RAM_WIDTH || y + desc->height > RAM_HEIGHT) {
        return -EINVAL;
    }
    uint8_t *dst = buf;
    for (uint16_t row = 0; row < desc->height; ++row) {
        memcpy(dst + (size_t)row * desc->pitch * 2U, &ram_pixels[(y + row) * RAM_WIDTH + x], (size_t)desc->width * 2U);
    }
    return 0;
}

static int ram_blanking(const struct device *dev) {
    (void)dev;
    return 0;
}

static void ram_capabilities(const struct device *dev, struct display_capabilities *caps) {
    (void)dev;
    memset(caps, 0, sizeof(*caps));
    caps->x_resolution = RAM_WIDTH;
    caps->y_resolution = RAM_HEIGHT;
    caps->supported_pixel_formats = PIXEL_FORMAT_RGB_565;
    caps->current_pixel_format = PIXEL_FORMAT_RGB_565;
    caps->current_orientation = DISPLAY_ORIENTATION_NORMAL;
}

static int ram_set_pixel_format(const struct device *dev, const enum display_pixel_format format) {
    (void)dev;
    return format == PIXEL_FORMAT_RGB_565 ? 0 : -ENOTSUP;
}

static DEVICE_API(display, ram_display_api) = {
    .blanking_on = ram_blanking,
    .blanking_off = ram_blanking,
    .write = ram_write,
    .read = ram_read,
    .get_capabilities = ram_capabilities,
    .set_pixel_format = ram_set_pixel_format,
};

DEVICE_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_DISPLAY_INIT_PRIORITY, &ram_display_api);

uint16_t nt_ram_display_pixel(int x, int y) { return ram_pixels[y * RAM_WIDTH + x]; }

struct nt_ram_display_stats nt_ram_display_take_stats(void) {
    struct nt_ram_display_stats stats = ram_stats;

    memset(&ram_stats, 0, sizeof(ram_stats));
    return stats;
}
