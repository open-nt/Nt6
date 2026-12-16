// MIT License - see LICENSE
#include "macos/qmacospaths_p.h"

#include <mach-o/dyld.h>

#include <climits>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace QtPrivate {

QString macExecutablePath() {
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size); // tells the size that the path needs
    std::vector<char> raw(size + 1);
    if (_NSGetExecutablePath(raw.data(), &size) != 0)
        return QString();
    char resolved[PATH_MAX];
    if (!::realpath(raw.data(), resolved))
        return QString::fromUtf8(raw.data());
    return QString::fromUtf8(resolved);
}

QString macBundlePath() {
    // An executable of a bundle is <name>.app/Contents/MacOS/<executable>.
    const QString exe = macExecutablePath();
    const QString marker = QStringLiteral("/Contents/MacOS/");
    const qsizetype at = exe.lastIndexOf(marker);
    if (at <= 0 || exe.indexOf(QLatin1Char('/'), at + marker.size()) >= 0)
        return QString();
    const QString bundle = exe.left(at);
    return bundle.endsWith(QStringLiteral(".app")) ? bundle : QString();
}

} // namespace QtPrivate
