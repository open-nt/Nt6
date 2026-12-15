// MIT License - see LICENSE
#pragma once

// The macros that give a namespace a meta-object. They are apart from qobjectdefs.h so that qnamespace.h, which
// qobjectdefs.h includes, can use them for the Qt namespace.

struct QMetaObject;

#define Q_NAMESPACE extern const QMetaObject staticMetaObject;
#define Q_NAMESPACE_EXPORT(...) Q_NAMESPACE

#define Q_ENUM_NS(ENUM)                                                                                                \
    inline constexpr const QMetaObject *qt_getEnumMetaObject(ENUM) noexcept { return &staticMetaObject; }              \
    inline constexpr const char *qt_getEnumName(ENUM) noexcept { return #ENUM; }
#define Q_FLAG_NS(ENUM) Q_ENUM_NS(ENUM)
