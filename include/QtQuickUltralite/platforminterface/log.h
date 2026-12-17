// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

#include <cstdarg>

namespace Qul {
namespace PlatformInterface {

/*!
    Writes a message, formatted from \a format and the arguments that follow as by \c printf(), one character at a
    time through Platform::PlatformContext::consoleWrite(), or to the standard error output if there is no
    platform. A message longer than 255 characters is cut.

    \sa vlog()
*/
void log(const char *format, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

/*!
    Writes a message, formatted from \a format and \a args as by \c vprintf(), as log() does.
*/
void vlog(const char *format, va_list args);

} // namespace PlatformInterface
} // namespace Qul

// The same as Qul::PlatformInterface::log().
int qul_printf(const char *format, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
