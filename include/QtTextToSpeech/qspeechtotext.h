// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qlocale.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

#include <memory>

class QSpeechToTextPrivate;

class QSpeechToText : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString engine READ engine WRITE setEngine NOTIFY engineChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QLocale locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)

public:
    enum State { Ready, Listening, Processing, Error };
    Q_ENUM(State)

    enum class ErrorReason { NoError, Initialization, Configuration, Permission, Audio, Recognition };
    Q_ENUM(ErrorReason)

    explicit QSpeechToText(QObject *parent = nullptr);
    explicit QSpeechToText(const QString &engine, QObject *parent = nullptr);
    QSpeechToText(const QString &engine, const QVariantMap &params, QObject *parent = nullptr);
    ~QSpeechToText() override;

    Q_INVOKABLE bool setEngine(const QString &engine, const QVariantMap &params = QVariantMap());
    QString engine() const;
    Q_INVOKABLE static QStringList availableEngines();

    QSpeechToText::State state() const;
    Q_INVOKABLE QSpeechToText::ErrorReason errorReason() const;
    Q_INVOKABLE QString errorString() const;

    Q_INVOKABLE QList<QLocale> availableLocales() const;
    QLocale locale() const;

    QString text() const;

public slots:
    void start();
    void stop();
    void cancel();
    void setLocale(const QLocale &locale);

signals:
    void engineChanged(const QString &engine);
    void stateChanged(QSpeechToText::State state);
    void errorOccurred(QSpeechToText::ErrorReason reason, const QString &errorString);
    void localeChanged(const QLocale &locale);
    void textChanged(const QString &text);
    void partialResult(const QString &text);
    void result(const QString &text);

private:
    friend class QSpeechToTextPrivate;
    std::unique_ptr<QSpeechToTextPrivate> d;
};
