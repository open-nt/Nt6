// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>

// The virtual console that a platform which owns the screen draws over (linuxfb and eglfs), as Qt's linuxfb handles
// it: the console goes into graphics mode so that its text and cursor stop drawing over the application, and its
// keyboard is muted so that the keys the application reads do not also reach the shell behind it. Both are put back
// when the platform goes away, and also if the process is stopped by a signal.
class QFbTty {
public:
    // `device` is the console to use; empty for the active one (/dev/tty0, then /dev/tty, then /dev/console).
    explicit QFbTty(const QString &device);
    ~QFbTty();
    QFbTty(const QFbTty &) = delete;
    QFbTty &operator=(const QFbTty &) = delete;

    bool isOpen() const { return m_fd >= 0; }

private:
    int m_fd = -1;
};
