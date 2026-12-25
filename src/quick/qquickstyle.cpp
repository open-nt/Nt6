// MIT License - see LICENSE
#include <QtCore/qcoreapplication.h>
#include <QtCore/qmutex.h>
#include <QtCore/qstringlist.h>
#include <QtQuickControls2/qquickstyle.h>

namespace {

struct StyleSettings {
    bool resolved = false; // the command line and the environment have been read
    QString style;
    QString fallbackStyle;
};

QMutex g_styleMutex;

StyleSettings &styleSettings() {
    static StyleSettings settings;
    return settings;
}

// The style that "-style <name>" or "-style=<name>" on the command line names, or an empty string.
QString styleArgument() {
    if (!QCoreApplication::instance())
        return QString();
    const QStringList arguments = QCoreApplication::arguments();
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString &argument = arguments.at(i);
        if ((argument == QLatin1String("-style") || argument == QLatin1String("--style")) && i + 1 < arguments.size())
            return arguments.at(i + 1);
        if (argument.startsWith(QLatin1String("-style=")))
            return argument.mid(7);
        if (argument.startsWith(QLatin1String("--style=")))
            return argument.mid(8);
    }
    return QString();
}

// The settings, with the command line and the environment read the first time.
StyleSettings &resolvedSettings() {
    StyleSettings &settings = styleSettings();
    if (settings.resolved)
        return settings;
    settings.resolved = true;
    settings.style = styleArgument();
    if (settings.style.isEmpty())
        settings.style = qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE");
    settings.fallbackStyle = qEnvironmentVariable("QT_QUICK_CONTROLS_FALLBACK_STYLE");
    return settings;
}

} // namespace

/*!
    \class QQuickStyle
    \inmodule NtQuick
    \since 5.7
    \brief The QQuickStyle class selects the style of Qt Quick Controls.

    Set the style before the first document that uses the controls is loaded:

    \code
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Material"));
    QQmlApplicationEngine engine(QUrl(QStringLiteral("qrc:/main.qml")));
    \endcode

    Without setStyle(), the style comes from the \c{-style} argument of the command line, then from the environment
    variable \c QT_QUICK_CONTROLS_STYLE, and is \c Basic otherwise. The fallback style comes from
    \c QT_QUICK_CONTROLS_FALLBACK_STYLE unless setFallbackStyle() sets it. The command line and the environment are
    read the first time a function of this class is called.

    The class is part of Nt Quick; projects written for Qt link with \c Qt6::QuickControls2 and include
    \c{<QtQuickControls2/QQuickStyle>} as with Qt.

    \differences
    Nt draws the controls only in their built-in Basic look: every style, the Material, Universal, Fusion, Imagine
    and custom styles included, draws as Basic, and name() only reports the name that was chosen. The file
    \c qtquickcontrols2.conf is not read.
    \enddifferences
*/

/*!
    Returns the name of the style of the controls: the one set with setStyle(), on the command line or in
    \c QT_QUICK_CONTROLS_STYLE, or \c Basic.
*/
QString QQuickStyle::name() {
    QMutexLocker lock(&g_styleMutex);
    const QString style = resolvedSettings().style;
    return style.isEmpty() ? QStringLiteral("Basic") : style;
}

/*!
    Sets the style of the controls to \a style, a name such as \c Material or the path of a custom style. Call it
    before the first document that uses the controls is loaded.
*/
void QQuickStyle::setStyle(const QString &style) {
    QMutexLocker lock(&g_styleMutex);
    resolvedSettings().style = style;
}

/*!
    Sets the style that the controls a custom style does not provide come from to \a style.
*/
void QQuickStyle::setFallbackStyle(const QString &style) {
    QMutexLocker lock(&g_styleMutex);
    resolvedSettings().fallbackStyle = style;
}
