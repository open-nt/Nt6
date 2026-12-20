// MIT License - see LICENSE
#pragma once

// The QtQml.XmlListModel module: XmlListModel, a list model whose rows are the elements of an XML document that
// a path selects, and XmlListModelRole, which names a value of each row.

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>

class QNetworkReply;

class QTimer;

// XmlListModelRole: the value of each row from an element below the row's element, or from an attribute.
class QQmlXmlListModelRole : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString elementName READ elementName WRITE setElementName NOTIFY elementNameChanged)
    Q_PROPERTY(QString attributeName READ attributeName WRITE setAttributeName NOTIFY attributeNameChanged)

public:
    explicit QQmlXmlListModelRole(QObject *parent = nullptr) : QObject(parent) {}

    QString name() const { return m_name; }
    void setName(const QString &name);
    QString elementName() const { return m_elementName; }
    void setElementName(const QString &name);
    QString attributeName() const { return m_attributeName; }
    void setAttributeName(const QString &name);

signals:
    void nameChanged() { emitSignal(&QQmlXmlListModelRole::nameChanged); }
    void elementNameChanged() { emitSignal(&QQmlXmlListModelRole::elementNameChanged); }
    void attributeNameChanged() { emitSignal(&QQmlXmlListModelRole::attributeNameChanged); }

private:
    QString m_name;
    QString m_elementName;
    QString m_attributeName;
};

// XmlListModel: the rows are the elements that `query`, a path such as "/rss/channel/item", selects in the
// document at `source` or in the text `xml`.
class QQmlXmlListModel : public QAbstractListModel, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString xml READ xml WRITE setXml NOTIFY xmlChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QQmlListProperty<QQmlXmlListModelRole> roles READ roleObjects)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_CLASSINFO("DefaultProperty", "roles")

public:
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)

    explicit QQmlXmlListModel(QObject *parent = nullptr);
    ~QQmlXmlListModel() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QString xml() const { return m_xml; }
    void setXml(const QString &xml);
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    QQmlListProperty<QQmlXmlListModelRole> roleObjects();
    int count() const { return static_cast<int>(m_rows.size()); }
    Status status() const { return m_status; }
    qreal progress() const { return m_progress; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The values of row `index` by role name; an empty map out of range.
    Q_INVOKABLE QVariantMap get(int index) const;
    // Reads the document again.
    Q_INVOKABLE void reload();
    // Why the last load failed.
    Q_INVOKABLE QString errorString() const { return m_errorString; }

    void classBegin() override {}
    void componentComplete() override;

signals:
    void sourceChanged() { emitSignal(&QQmlXmlListModel::sourceChanged); }
    void xmlChanged() { emitSignal(&QQmlXmlListModel::xmlChanged); }
    void queryChanged() { emitSignal(&QQmlXmlListModel::queryChanged); }
    void countChanged() { emitSignal(&QQmlXmlListModel::countChanged); }
    void statusChanged(QQmlXmlListModel::Status status) { emitSignal(&QQmlXmlListModel::statusChanged, status); }
    void progressChanged(qreal progress) { emitSignal(&QQmlXmlListModel::progressChanged, progress); }

private:
    static void roleAppend(QQmlListProperty<QQmlXmlListModelRole> *list, QQmlXmlListModelRole *role);
    static qsizetype roleCount(QQmlListProperty<QQmlXmlListModelRole> *list);
    static QQmlXmlListModelRole *roleAt(QQmlListProperty<QQmlXmlListModelRole> *list, qsizetype index);
    static void roleClear(QQmlListProperty<QQmlXmlListModelRole> *list);

    void scheduleLoad();
    void load();
    void fetch(const QUrl &url);
    void parseDocument(const QString &text);
    void setStatus(Status status, const QString &error = QString());

    QUrl m_source;
    QString m_xml;
    QString m_query;
    QList<QPointer<QQmlXmlListModelRole>> m_roles;
    QList<QStringList> m_rows; // the values of each row, in the order of the roles
    QStringList m_roleNames;   // the names of the roles of m_rows
    Status m_status = Null;
    qreal m_progress = 0;
    QString m_errorString;
    bool m_complete = false;
    QTimer *m_loadTimer = nullptr;
    QPointer<QNetworkReply> m_reply; // a source on the network being read
};

namespace QtQmlPrivate {
class TypeRegistry;
void registerXmlListModelModule(TypeRegistry *registry);
} // namespace QtQmlPrivate
