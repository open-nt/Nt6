// MIT License - see LICENSE
#include <QtWidgets/qstylefactory.h>

#include "qfusionstyle_p.h"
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
    Nt has three styles, \c Fusion, \c Material3 (QMaterialStyle) and \c NtAdwaita, the last two of which Qt Widgets
    does not have, and no style plugins, so keys() has those names. \c NtAdwaita is Nt's style for GNOME, based on
    Adwaita's design language; it is not an official Adwaita theme. It is being built: it draws buttons, check boxes,
    radio buttons, switches, text fields, combo boxes, spin boxes, sliders, progress bars, scroll bars, menus, tool
    tips, tabs, group boxes, frames, sidebars, dock titles, the status bar, headers, arrows and the selections of item
    views, and draws everything else as
    Fusion does. The names \c Windows and \c WindowsVista, which programs
    written for Qt ask for, are not known: create() returns \c nullptr for
    them, as Qt does on a platform that lacks them.
    \enddifferences

    \sa QStyle, QApplication::setStyle(), {Fusion}, {NtAdwaita}, {Material 3 Expressive}
*/

/*!
    Returns the names of the styles that create() can make.

    \sa create()
*/
QStringList QStyleFactory::keys() {
    return QStringList{QStringLiteral("Fusion"), QStringLiteral("Material3"), QStringLiteral("NtAdwaita")};
}

/*!
    Returns a new style of the kind called \a key, or \c nullptr if there
    is no such style. The case of \a key does not matter. The caller owns
    the style; QApplication::setStyle() takes it over.

    \sa keys()
*/
QStyle *QStyleFactory::create(const QString &key) {
    if (key.compare(QStringLiteral("Fusion"), Qt::CaseInsensitive) == 0) {
        auto *style = new QFusionStyle;
        style->m_name = QStringLiteral("Fusion");
        return style;
    }
    // Nt only: Material 3 Expressive.
    if (key.compare(QStringLiteral("Material3"), Qt::CaseInsensitive) == 0) {
        auto *style = new QMaterialStyle;
        style->m_name = QStringLiteral("Material3");
        return style;
    }
    // Nt only: the style for GNOME.
    if (key.compare(QStringLiteral("NtAdwaita"), Qt::CaseInsensitive) == 0) {
        auto *style = new QNtAdwaitaStyle;
        style->m_name = QStringLiteral("NtAdwaita");
        return style;
    }
    return nullptr;
}
