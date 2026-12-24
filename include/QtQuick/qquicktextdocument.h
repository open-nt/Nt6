// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>

class QQuickItem;
class QTextDocument;

class QQuickTextDocument : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool modified READ isModified WRITE setModified NOTIFY modifiedChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum class Status { Null, Loading, Loaded, Saving, Saved, ReadError, WriteError, NonLocalFileError };
    Q_ENUM(Status)

    explicit QQuickTextDocument(QQuickItem *parent);
    ~QQuickTextDocument() override;

    QTextDocument *textDocument() const;
    void setTextDocument(QTextDocument *document);

    QUrl source() const { return m_source; }
    void setSource(const QUrl &url);
    bool isModified() const;
    void setModified(bool modified);
    Status status() const { return m_status; }
    QString errorString() const { return m_errorString; }

    Q_INVOKABLE void save();
    Q_INVOKABLE void saveAs(const QUrl &url);

signals:
    void textDocumentChanged() { emitSignal(&QQuickTextDocument::textDocumentChanged); }
    void sourceChanged() { emitSignal(&QQuickTextDocument::sourceChanged); }
    void modifiedChanged() { emitSignal(&QQuickTextDocument::modifiedChanged); }
    void statusChanged() { emitSignal(&QQuickTextDocument::statusChanged); }
    void errorStringChanged() { emitSignal(&QQuickTextDocument::errorStringChanged); }

private:
    void setStatus(Status status, const QString &error = QString());
    void watch(QTextDocument *document);

    QPointer<QQuickItem> m_item;
    QPointer<QTextDocument> m_document;
    QMetaObject::Connection m_modifiedConnection;
    QUrl m_source;
    Status m_status = Status::Null;
    QString m_errorString;
};
