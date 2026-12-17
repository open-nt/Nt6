// MIT License - see LICENSE
//
// Hands the touch controller chosen as zephyr,touch to Nt Quick Ultralite. It is C because the input subsystem's
// INPUT_CALLBACK_DEFINE uses designated initializers.
#include <zephyr/device.h>
#include <zephyr/input/input.h>

#include <stdbool.h>

void nt_qul_touch_event(int x, int y, bool pressed);
void nt_qul_input_init(void);

// The platform calls it, so that the linker keeps this file and its callback.
void nt_qul_input_init(void) {}

#if DT_HAS_CHOSEN(zephyr_touch)

static int touchX;
static int touchY;
static bool touchPressed;

static void nt_qul_input(struct input_event *evt, void *user_data) {
    (void)user_data;
    switch (evt->code) {
    case INPUT_ABS_X:
        touchX = evt->value;
        break;
    case INPUT_ABS_Y:
        touchY = evt->value;
        break;
    case INPUT_BTN_TOUCH:
        touchPressed = evt->value != 0;
        break;
    default:
        break;
    }
    if (evt->sync)
        nt_qul_touch_event(touchX, touchY, touchPressed);
}

INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_CHOSEN(zephyr_touch)), nt_qul_input, NULL);

#endif
