// MIT License - see LICENSE
#include "qfbtty_p.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>

#include <csignal>
#include <cstring>

#include <fcntl.h>
#include <linux/kd.h>
#include <sys/ioctl.h>
#include <unistd.h>

#ifndef KDSKBMUTE
#define KDSKBMUTE 0x4B51 // NOLINT(cppcoreguidelines-macro-usage): from <linux/kd.h> of newer kernels
#endif

namespace {

// What the console was, for the signal handlers, which can use only these plain values.
int g_ttyFd = -1;
int g_savedMode = KD_TEXT;
int g_savedKeyboard = K_UNICODE;
bool g_keyboardMuted = false;

void restore() {
    if (g_ttyFd < 0)
        return;
    if (g_keyboardMuted) {
        ioctl(g_ttyFd, KDSKBMUTE, 0);
        ioctl(g_ttyFd, KDSKBMODE, g_savedKeyboard);
    }
    ioctl(g_ttyFd, KDSETMODE, g_savedMode);
    // Shows the text cursor again.
    const char showCursor[] = "\033[?25h";
    (void)!write(g_ttyFd, showCursor, sizeof(showCursor) - 1);
}

void onSignal(int signal) {
    restore();
    // The handlers were installed to run once: the signal now does what it would have done.
    raise(signal);
}

const int handledSignals[] = {SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGABRT, SIGSEGV, SIGBUS, SIGFPE, SIGILL};

} // namespace

QFbTty::QFbTty(const QString &device) {
    QList<QByteArray> candidates;
    if (!device.isEmpty())
        candidates.append(device.toLocal8Bit());
    else
        candidates = {QByteArray("/dev/tty0"), QByteArray("/dev/tty"), QByteArray("/dev/console")};
    for (const QByteArray &path : candidates) {
        const int fd = ::open(path.constData(), O_RDWR | O_CLOEXEC | O_NOCTTY);
        if (fd < 0)
            continue;
        int mode = 0;
        if (ioctl(fd, KDGETMODE, &mode) != 0) { // not a virtual console
            ::close(fd);
            continue;
        }
        m_fd = fd;
        g_ttyFd = fd;
        g_savedMode = mode;
        break;
    }
    if (m_fd < 0)
        return;
    int keyboard = K_UNICODE;
    if (ioctl(m_fd, KDGKBMODE, &keyboard) == 0) {
        g_savedKeyboard = keyboard;
        g_keyboardMuted = ioctl(m_fd, KDSKBMUTE, 1) == 0 || ioctl(m_fd, KDSKBMODE, K_OFF) == 0;
    }
    ioctl(m_fd, KDSETMODE, KD_GRAPHICS);
    const char hideCursor[] = "\033[?25l";
    (void)!write(m_fd, hideCursor, sizeof(hideCursor) - 1);

    struct sigaction action = {};
    action.sa_handler = onSignal;
    action.sa_flags = static_cast<int>(SA_RESETHAND);
    sigemptyset(&action.sa_mask);
    for (int signal : handledSignals) {
        struct sigaction previous = {};
        // A handler that the application installed stays: it is expected to quit the application, which puts the
        // console back.
        if (sigaction(signal, nullptr, &previous) == 0 && previous.sa_handler == SIG_DFL)
            sigaction(signal, &action, nullptr);
    }
}

QFbTty::~QFbTty() {
    if (m_fd < 0)
        return;
    restore();
    struct sigaction defaults = {};
    defaults.sa_handler = SIG_DFL;
    sigemptyset(&defaults.sa_mask);
    for (int signal : handledSignals) {
        struct sigaction current = {};
        if (sigaction(signal, nullptr, &current) == 0 && current.sa_handler == onSignal)
            sigaction(signal, &defaults, nullptr);
    }
    g_ttyFd = -1;
    ::close(m_fd);
}
