// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtNetconf/qnetconfnamespace.h>

class QNetconfClient;
class QTimer;
namespace QtNetconfPrivate {
struct Message;
}

class QNetconfError {
public:
    QNetconfError() = default;

    QString type() const { return m_type; }
    QString tag() const { return m_tag; }
    QString severity() const { return m_severity; }
    QString appTag() const { return m_appTag; }
    QString path() const { return m_path; }
    QString message() const { return m_message; }
    QByteArray info() const { return m_info; }
    bool isWarning() const;

private:
    friend struct QtNetconfPrivate::Message;
    QString m_type;
    QString m_tag;
    QString m_severity;
    QString m_appTag;
    QString m_path;
    QString m_message;
    QByteArray m_info;
};

class QNetconfReply : public QObject {
    Q_OBJECT
public:
    ~QNetconfReply() override;

    bool isFinished() const { return m_finished; }
    bool isSuccessful() const { return m_finished && m_error == QtNetconf::Error::NoError; }
    QtNetconf::Error error() const { return m_error; }
    QString errorString() const { return m_errorString; }
    QList<QNetconfError> errors() const { return m_errors; }

    QByteArray data() const { return m_data; }
    QString text() const { return m_text; }

public Q_SLOTS:
    void abort();

Q_SIGNALS:
    /*!
        This signal is emitted once, when the server has answered or the request has failed. The reply stays valid
        until you delete it; use deleteLater() from a slot.
    */
    void finished() { emitSignal(&QNetconfReply::finished); }

private:
    friend class QNetconfClient;
    explicit QNetconfReply(QObject *parent);
    void finish(QtNetconf::Error error, const QString &text);

    QNetconfClient *m_client = nullptr; // while the reply is in its list
    QString m_id;
    QTimer *m_timer = nullptr;
    QList<QNetconfError> m_errors;
    QByteArray m_data;
    QString m_text;
    QString m_errorString;
    QtNetconf::Error m_error = QtNetconf::Error::NoError;
    bool m_finished = false;
};
