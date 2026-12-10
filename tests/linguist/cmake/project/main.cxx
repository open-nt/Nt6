// MIT License - see LICENSE
#include <QtCore/QCoreApplication>
#include <QtCore/QDirIterator>
#include <QtCore/QLocale>
#include <QtCore/QStringList>
#include <QtCore/QTranslator>
#include <cstdio>

QString helperText();

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList resources;
    QDirIterator it(QStringLiteral(":/i18n"), QDirIterator::Subdirectories);
    while (it.hasNext())
        resources.append(it.next());
    resources.sort();
    for (const QString &r : resources)
        std::printf("resource %s\n", qPrintable(r));
    QTranslator translator;
    const bool loaded = translator.load(QLocale(QStringLiteral("de")), QStringLiteral("i18ndemo"), QStringLiteral("_"),
                                        QStringLiteral(":/i18n"));
    std::printf("loaded %d\n", int(loaded));
    QCoreApplication::installTranslator(&translator);
    std::printf("%s\n", qPrintable(QCoreApplication::translate("Main", "Hello")));
    std::printf("%s\n", qPrintable(helperText()));
    for (int n : {1, 2})
        std::printf("%s\n", qPrintable(QCoreApplication::translate("Main", "%n file(s)", nullptr, n)));
    return 0;
}
