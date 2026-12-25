// MIT License - see LICENSE
#include <QtWidgets/qstylefactory.h>

#include "qfusionstyle_p.h"
#include "qfluentstyle_p.h"
#include "qglassstyle_p.h"
#include "qntadwaitastyle_p.h"

#include <QtWidgets/qmaterialstyle.h>

/*!
    \class QStyleFactory
    \brief The QStyleFactory class creates QStyle objects.

    A style draws the widgets of an application. The factory makes a style
    from its name, which is how a program lets its user or a setting choose
    one:

    \code
    if (QStyle *style = QStyleFactory::create(settings.value("style").toString()))
        QApplication::setStyle(style);
    \endcode

    keys() lists the names that create() knows.

    \differences
    Nt has six styles, \c Fusion, \c iOS, \c macOS, \c Material3 (QMaterialStyle), \c NtAdwaita and \c windows11, and
    no style plugins, so keys() has those names. \c iOS and \c macOS are Nt's \l{Liquid Glass styles}, drawn by Nt on
    every platform in the manner of Apple's design of iOS 26 and macOS 26; Qt's \c macOS style draws with AppKit and
    is only on macOS, and Qt Widgets has no style for iOS (\c iOS is the name of Qt Quick Controls' style there).
    \c Glass is a second name for \c iOS. \c Material3 and \c NtAdwaita are not in Qt Widgets; \c windows11 is, with Qt's key,
    and Nt's \l{Fluent (windows11)}{Fluent style} is a different implementation of the look of Windows 11, and the
    default on Windows (\c Fluent is a second name for it). \c NtAdwaita is Nt's style for GNOME, based on
    Adwaita's design language; it is not an official Adwaita theme. It is being built: it draws buttons, check boxes,
    radio buttons, switches, text fields, combo boxes, spin boxes, sliders, progress bars, scroll bars, menus, tool
    tips, tabs, group boxes, frames, sidebars, dock titles, the status bar, headers, arrows and the selections of item
    views, and draws everything else as
    Fusion does. The names \c Windows and \c WindowsVista, which programs
    written for Qt ask for, are not known: create() returns \c nullptr for
    them, as Qt does on a platform that lacks them.
    \enddifferences

    \sa QStyle, QApplication::setStyle(), {Fusion}, {NtAdwaita}, {Fluent (windows11)}, {Liquid Glass styles}, {Material 3 Expressive}
*/

/*!
    Returns the names of the styles that create() can make.

    \sa create()
*/
QStringList QStyleFactory::keys() {
    return QStringList{QStringLiteral("Fusion"),    QStringLiteral("iOS"),       QStringLiteral("macOS"),
                       QStringLiteral("Material3"), QStringLiteral("NtAdwaita"), QStringLiteral("windows11")};
}

/*!
    Returns a new style of the kind called \a key, or \c nullptr if there
    is no such style. The case of \a key does not matter. The object name of the
    style is the key in lower case, as in Qt. The caller owns
    the style; QApplication::setStyle() takes it over.

    \sa keys()
*/
QStyle *QStyleFactory::create(const QString &key) {
    if (key.compare(QStringLiteral("Fusion"), Qt::CaseInsensitive) == 0) {
        auto *style = new QFusionStyle;
        style->m_name = QStringLiteral("Fusion");
        style->setObjectName(QStringLiteral("fusion"));
        return style;
    }
    // Nt only: Material 3 Expressive.
    if (key.compare(QStringLiteral("Material3"), Qt::CaseInsensitive) == 0) {
        auto *style = new QMaterialStyle;
        style->m_name = QStringLiteral("Material3");
        style->setObjectName(QStringLiteral("material3"));
        return style;
    }
    // Nt only: the style for GNOME.
    if (key.compare(QStringLiteral("NtAdwaita"), Qt::CaseInsensitive) == 0) {
        auto *style = new QNtAdwaitaStyle;
        style->m_name = QStringLiteral("NtAdwaita");
        style->setObjectName(QStringLiteral("ntadwaita"));
        return style;
    }
    // The style for Windows 11, under the key that Qt has for it; "Fluent" is the same.
    if (key.compare(QStringLiteral("windows11"), Qt::CaseInsensitive) == 0 ||
        key.compare(QStringLiteral("Fluent"), Qt::CaseInsensitive) == 0) {
        auto *style = new QFluentStyle;
        style->m_name = QStringLiteral("windows11");
        style->setObjectName(QStringLiteral("windows11"));
        return style;
    }
    // The Liquid Glass styles, under the keys that Qt has for macOS and (in Qt Quick Controls) for iOS; "Glass" is
    // the iOS one.
    if (key.compare(QStringLiteral("iOS"), Qt::CaseInsensitive) == 0 ||
        key.compare(QStringLiteral("Glass"), Qt::CaseInsensitive) == 0) {
        auto *style = new QGlassStyle(QtPrivate::GlassPlatform::IOS);
        style->m_name = QStringLiteral("iOS");
        return style;
    }
    if (key.compare(QStringLiteral("macOS"), Qt::CaseInsensitive) == 0) {
        auto *style = new QGlassStyle(QtPrivate::GlassPlatform::MacOS);
        style->m_name = QStringLiteral("macOS");
        return style;
    }
    return nullptr;
}
