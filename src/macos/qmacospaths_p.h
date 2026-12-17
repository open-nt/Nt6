// MIT License - see LICENSE
#pragma once

// What Nt Core asks macOS about the running program and its bundle. Plain C++: the sources that use it stay free of
// Objective-C and of the Apple framework headers.

#include <QtCore/qstring.h>

namespace QtPrivate {

// The path of the executable of this process, with symbolic links resolved; empty if the system does not say.
QString macExecutablePath();
// The directory of the application bundle that the executable is in (the "<name>.app" directory), or an empty string
// for a program that is not in a bundle.
QString macBundlePath();

} // namespace QtPrivate
