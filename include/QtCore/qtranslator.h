// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

class QLocale;

/*!
    \class QTranslator
    \brief The QTranslator class provides internationalization support for text output.

    A QTranslator holds a set of translations loaded from a \c .qm file, as
    produced by Qt's \c lrelease tool. Install it on the application with
    QCoreApplication::installTranslator(); tr() and
    QCoreApplication::translate() then return its translations:

    \code
    QDir::setSearchPaths(u"i18n"_s, {QCoreApplication::applicationDirPath() + u"/translations"_s});
    QTranslator translator;
    if (translator.load(QLocale(), u"myapp"_s, u"_"_s, u"i18n:"_s))
        QCoreApplication::installTranslator(&translator);
    \endcode

    The \c .qm files can be shipped next to the program, as here, or compiled
    into it as resources; see \l{The Nt Resource System}.

    Plural forms are selected with the numerus rules stored in the file, and
    \c{%n} in the result is replaced by the count.

    A \c .qm file can list other \c .qm files as dependencies (\c lrelease
    writes them from the \c <dependencies> element of a \c .ts file). They are
    loaded with it, relative to its directory, and searched after its own
    messages, in the order listed. If one cannot be loaded, load() fails.

    Messages can also be named by an id instead of their text: \c{qtTrId(id, n = -1)} returns the
    translation of the message with the id \c id, or the id itself if there is none, with the plural
    form for \c n as translate() does. The source text is written in a \c{//%} comment and
    \c QT_TRID_NOOP() marks an id that is only named; \c lrelease stores such messages with the id as
    the source text and no context.

    \code
    //% "Hello, world"
    label->setText(qtTrId("app-hello"));
    //% "%n file(s) copied"
    status->setText(qtTrId("app-copied", count));
    \endcode

    \differences
    The obsolete message tags of very old files are not understood.
    \enddifferences

    \sa QCoreApplication::installTranslator()
*/
class QTranslator : public QObject {
    Q_OBJECT
public:
    explicit QTranslator(QObject *parent = nullptr);
    ~QTranslator() override;

    virtual QString translate(const char *context, const char *sourceText, const char *disambiguation = nullptr, int n = -1) const;
    virtual bool isEmpty() const;
    QString language() const;
    QString filePath() const;

    bool load(const QString &filename, const QString &directory = QString(), const QString &search_delimiters = QString(),
              const QString &suffix = QString());
    bool load(const QLocale &locale, const QString &filename, const QString &prefix = QString(), const QString &directory = QString(),
              const QString &suffix = QString());
    bool load(const uchar *data, int len, const QString &directory = QString());

private:
    bool loadData(QByteArray data, const QString &path, const QString &directory = QString(), int depth = 0);
    bool tryFile(const QString &path, int depth = 0);
    QString findMessage(const char *context, const char *sourceText, const char *disambiguation, int n) const;
    QByteArray m_data;
    QList<QTranslator *> m_dependencies;
    qsizetype m_hashes = -1, m_hashesSize = 0;
    qsizetype m_messages = -1, m_messagesSize = 0;
    QByteArray m_numerusRules;
    QString m_language;
    QString m_filePath;
};
