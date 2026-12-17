// MIT License - see LICENSE
//
// Runs the compiled main.qml on native_sim for a second of the kernel's time and checks that the timer, the
// binding and the animation ran on the Zephyr platform.
#include "main.h"

#include <qul/application.h>
#include <qul/qul.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

extern "C" void nsi_exit(int exit_code);

int main() {
    Qul::initHardware();
    Qul::initPlatform();
    static Qul::Application app;
    static struct ::main item;
    app.setRootItem(&item);
    const int64_t end = k_uptime_get() + 1000;
    while (k_uptime_get() < end) {
        app.update();
        k_msleep(5);
    }
    const int ticks = item.ticks.value();
    const bool ok = ticks >= 5 && ticks <= 11;
    printk("ticks %d\n", ticks);
    printk("Nt Quick Ultralite on Zephyr: %s\n", ok ? "PASS" : "FAIL");
    nsi_exit(ok ? 0 : 1);
    return 0;
}
