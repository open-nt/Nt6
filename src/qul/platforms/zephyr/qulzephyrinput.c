// MIT License - see LICENSE
//
// Hands touches to Nt Quick Ultralite: those of the input device chosen as zephyr,touch, or, when the devicetree
// chooses none, those of every input device, as Nt GUI on Zephyr takes them. It is C because the input subsystem's
// INPUT_CALLBACK_DEFINE uses designated initializers.
#include <zephyr/device.h>
#include <zephyr/input/input.h>

#include <stdbool.h>

void nt_qul_touch_event(int x, int y, bool pressed);
void nt_qul_input_init(void);

// The platform calls it, so that the linker keeps this file and its callback.
void nt_qul_input_init(void) {}

#if defined(CONFIG_INPUT)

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

#if DT_HAS_CHOSEN(zephyr_touch)
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_CHOSEN(zephyr_touch)), nt_qul_input, NULL);
#else
INPUT_CALLBACK_DEFINE(NULL, nt_qul_input, NULL);
#endif

#endif // CONFIG_INPUT
