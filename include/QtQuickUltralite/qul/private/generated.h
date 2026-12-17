// MIT License - see LICENSE
#pragma once

// What the code that ntqmltocpp writes includes: the item types, and the small helpers that give its expressions the
// meaning they have in QML, such as how a number reads as a string. This header is internal: applications include the
// headers that ntqmltocpp writes, not this one.

#include <qul/application.h>
#include <qul/eventqueue.h>
#include <qul/model.h>
#include <qul/private/animation.h>
#include <qul/private/items.h>
#include <qul/private/states.h>
#include <qul/property.h>
#include <qul/rootitem.h>
#include <qul/signal.h>
#include <qul/singleton.h>

#include <cmath>
#include <functional>
#include <initializer_list>
#include <string>

namespace Qul {
namespace Private {

// A number as QML writes it: integers without a decimal point, other numbers with up to 15 significant digits.
std::string toString(double value);
std::string toString(int value);
std::string toString(bool value);
inline std::string toString(const std::string &value) { return value; }
inline std::string toString(const char *value) { return std::string(value); }
// A color as QML writes it: "#rrggbb", or "#aarrggbb" when it is not opaque.
std::string toString(PlatformInterface::Rgba32 value);

// Number.prototype.toFixed.
std::string toFixed(double value, int digits);

// A string as a number, the way Number() reads it; NaN when it is not one.
double toNumber(const std::string &value);
// parseInt and parseFloat.
double parseInt(const std::string &value, int radix = 10);
double parseFloat(const std::string &value);

// A number as an int property takes it: truncated, and 0 for NaN and infinities.
int toInt(double value);

// JavaScript truthiness.
inline bool truthy(bool value) { return value; }
inline bool truthy(int value) { return value != 0; }
inline bool truthy(double value) { return value != 0 && !std::isnan(value); }
inline bool truthy(const std::string &value) { return !value.empty(); }
inline bool truthy(const void *value) { return value != nullptr; }

// The remainder of JavaScript's %, which has the sign of the dividend.
inline int jsMod(int a, int b) { return b == 0 ? 0 : a % b; }
inline double jsMod(double a, double b) { return std::fmod(a, b); }

// A color from its name or "#rgb", "#rrggbb" or "#aarrggbb"; transparent black when the string is not a color.
PlatformInterface::Rgba32 colorFromString(const std::string &name);
// Qt.rgba() and Qt.hsla(), with components from 0 to 1.
PlatformInterface::Rgba32 rgba(double r, double g, double b, double a = 1.0);
PlatformInterface::Rgba32 hsla(double h, double s, double l, double a = 1.0);
// Qt.lighter() and Qt.darker().
PlatformInterface::Rgba32 lighter(PlatformInterface::Rgba32 color, double factor = 1.5);
PlatformInterface::Rgba32 darker(PlatformInterface::Rgba32 color, double factor = 2.0);

// Math.random().
double random();
// Math.round(), which rounds halves up.
inline double jsRound(double value) { return std::floor(value + 0.5); }
// Math.sign().
inline double jsSign(double value) { return value > 0 ? 1.0 : (value < 0 ? -1.0 : value); }

// String methods.
std::string toUpperCase(const std::string &value);
std::string toLowerCase(const std::string &value);
std::string trim(const std::string &value);
std::string substring(const std::string &value, int start, int end);
std::string charAt(const std::string &value, int index);
int indexOf(const std::string &value, const std::string &search);
// The number of UTF-16 code units, which is what String.length counts.
int length(const std::string &value);

// console.log() and its relatives: the arguments, separated by spaces, on one line.
void consoleLog(std::initializer_list<std::string> parts);

} // namespace Private
} // namespace Qul
