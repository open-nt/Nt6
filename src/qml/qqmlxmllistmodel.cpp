// MIT License - see LICENSE
#include "qqmlxmllistmodel_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qfile.h>
#include <QtCore/qtimer.h>
#include <QtCore/qxmlstream.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqml.h>

#include <memory>
#include <vector>

namespace {

// An element of a row, kept while its row is read.
struct XmlNode {
    QString name;
    QXmlStreamAttributes attributes;
    QString text;
    std::vector<std::unique_ptr<XmlNode>> children;
    XmlNode *parent = nullptr;
};

// The text of `node` and of the elements in it.
QString allText(const XmlNode *node) {
    QString text = node->text;
    for (const auto &child : node->children)
        text += allText(child.get());
    return text;
}

// The first element below `node` along `path`, element names separated by "/"; `node` for an empty path.
const XmlNode *descend(const XmlNode *node, const QString &path) {
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const XmlNode *next = nullptr;
        for (const auto &child : node->children) {
            if (child->name == part) {
                next = child.get();
                break;
            }
        }
        if (!next)
            return nullptr;
        node = next;
    }
    return node;
}

} // namespace

// QQmlXmlListModelRole

void QQmlXmlListModelRole::setName(const QString &name) {
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
}

void QQmlXmlListModelRole::setElementName(const QString &name) {
    if (m_elementName == name)
        return;
    m_elementName = name;
    emit elementNameChanged();
}

void QQmlXmlListModelRole::setAttributeName(const QString &name) {
    if (m_attributeName == name)
        return;
    m_attributeName = name;
    emit attributeNameChanged();
}

// QQmlXmlListModel

QQmlXmlListModel::QQmlXmlListModel(QObject *parent) : QAbstractListModel(parent) {}

QQmlXmlListModel::~QQmlXmlListModel() {
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

void QQmlXmlListModel::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    scheduleLoad();
}

void QQmlXmlListModel::setXml(const QString &xml) {
    if (m_xml == xml)
        return;
    m_xml = xml;
    emit xmlChanged();
    scheduleLoad();
}

void QQmlXmlListModel::setQuery(const QString &query) {
    if (m_query == query)
        return;
    m_query = query;
    emit queryChanged();
    scheduleLoad();
}

QQmlListProperty<QQmlXmlListModelRole> QQmlXmlListModel::roleObjects() {
    return QQmlListProperty<QQmlXmlListModelRole>(this, nullptr, &QQmlXmlListModel::roleAppend,
                                                  &QQmlXmlListModel::roleCount, &QQmlXmlListModel::roleAt,
                                                  &QQmlXmlListModel::roleClear);
}

void QQmlXmlListModel::roleAppend(QQmlListProperty<QQmlXmlListModelRole> *list, QQmlXmlListModelRole *role) {
    auto *model = static_cast<QQmlXmlListModel *>(list->object);
    if (!role)
        return;
    model->m_roles.append(role);
    for (auto signal : {&QQmlXmlListModelRole::nameChanged, &QQmlXmlListModelRole::elementNameChanged,
                        &QQmlXmlListModelRole::attributeNameChanged})
        connect(role, signal, model, &QQmlXmlListModel::scheduleLoad);
    model->scheduleLoad();
}

qsizetype QQmlXmlListModel::roleCount(QQmlListProperty<QQmlXmlListModelRole> *list) {
    return static_cast<QQmlXmlListModel *>(list->object)->m_roles.size();
}

QQmlXmlListModelRole *QQmlXmlListModel::roleAt(QQmlListProperty<QQmlXmlListModelRole> *list, qsizetype index) {
    return static_cast<QQmlXmlListModel *>(list->object)->m_roles.value(index).data();
}

void QQmlXmlListModel::roleClear(QQmlListProperty<QQmlXmlListModelRole> *list) {
    auto *model = static_cast<QQmlXmlListModel *>(list->object);
    for (const QPointer<QQmlXmlListModelRole> &role : std::as_const(model->m_roles)) {
        if (role)
            disconnect(role, nullptr, model, nullptr);
    }
    model->m_roles.clear();
    model->scheduleLoad();
}

int QQmlXmlListModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QVariant QQmlXmlListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= count())
        return {};
    const int column = role - Qt::UserRole;
    const QStringList &row = m_rows.at(index.row());
    if (column < 0 || column >= row.size())
        return {};
    return row.at(column);
}

QHash<int, QByteArray> QQmlXmlListModel::roleNames() const {
    QHash<int, QByteArray> names;
    for (qsizetype i = 0; i < m_roleNames.size(); ++i)
        names.insert(Qt::UserRole + static_cast<int>(i), m_roleNames.at(i).toUtf8());
    return names;
}

QVariantMap QQmlXmlListModel::get(int index) const {
    QVariantMap values;
    if (index < 0 || index >= count())
        return values;
    const QStringList &row = m_rows.at(index);
    for (qsizetype i = 0; i < m_roleNames.size() && i < row.size(); ++i)
        values.insert(m_roleNames.at(i), row.at(i));
    return values;
}

void QQmlXmlListModel::reload() { scheduleLoad(); }

void QQmlXmlListModel::componentComplete() {
    m_complete = true;
    load();
}

void QQmlXmlListModel::scheduleLoad() {
    if (!m_complete)
        return;
    if (!m_loadTimer) {
        m_loadTimer = new QTimer(this);
        m_loadTimer->setSingleShot(true);
        m_loadTimer->setInterval(0);
        connect(m_loadTimer, &QTimer::timeout, this, &QQmlXmlListModel::load);
    }
    m_loadTimer->start();
}

void QQmlXmlListModel::setStatus(Status status, const QString &error) {
    m_errorString = error;
    if (status == Error && !error.isEmpty())
        qWarning().noquote() << QStringLiteral("XmlListModel:") << error;
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged(status);
}

void QQmlXmlListModel::load() {
    if (m_loadTimer)
        m_loadTimer->stop();
    // The text of the document: `xml`, or the file at `source`.
    QString text = m_xml;
    if (text.isEmpty() && !m_source.isEmpty()) {
        QUrl url = m_source;
        if (url.isRelative()) {
            if (QQmlContext *context = qmlContext(this))
                url = context->resolvedUrl(url);
        }
        QString path;
        if (url.isLocalFile())
            path = url.toLocalFile();
        else if (url.scheme() == QLatin1String("qrc"))
            path = QLatin1Char(':') + url.path();
        if (path.isEmpty() && (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))) {
            fetch(url);
            return;
        }
        if (path.isEmpty()) {
            setStatus(Error, QStringLiteral("cannot read %1: only local files, resources and http(s) URLs are read")
                                 .arg(url.toString()));
            return;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            setStatus(Error, QStringLiteral("cannot read %1: %2").arg(url.toString(), file.errorString()));
            return;
        }
        setStatus(Loading);
        text = QString::fromUtf8(file.readAll());
    }
    parseDocument(text);
}

void QQmlXmlListModel::fetch(const QUrl &url) {
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
    }
    QQmlEngine *engine = qmlEngine(this);
    if (!engine) {
        setStatus(Error, QStringLiteral("cannot read %1: the model has no engine").arg(url.toString()));
        return;
    }
    m_progress = 0;
    emit progressChanged(m_progress);
    setStatus(Loading);
    QNetworkReply *reply = engine->networkAccessManager()->get(QNetworkRequest(url));
    m_reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total > 0) {
            m_progress = static_cast<qreal>(received) / static_cast<qreal>(total);
            emit progressChanged(m_progress);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        m_reply = nullptr;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 0 || status >= 400) {
            setStatus(Error, QStringLiteral("cannot read %1: %2").arg(url.toString(), reply->errorString()));
            return;
        }
        parseDocument(QString::fromUtf8(reply->readAll()));
    });
}

void QQmlXmlListModel::parseDocument(const QString &text) {
    QStringList names;
    for (const QPointer<QQmlXmlListModelRole> &role : std::as_const(m_roles)) {
        if (role)
            names.append(role->name());
    }
    QList<QStringList> rows;
    QString error;
    if (!text.isEmpty() && !m_query.isEmpty()) {
        if (!m_query.startsWith(QLatin1Char('/'))) {
            error = QStringLiteral("the query \"%1\" is not an absolute path").arg(m_query);
        } else {
            const QStringList queryPath = m_query.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            QStringList path;
            std::unique_ptr<XmlNode> row;
            XmlNode *current = nullptr;
            QXmlStreamReader reader(text);
            while (!reader.atEnd()) {
                reader.readNext();
                if (reader.isStartElement()) {
                    path.append(reader.qualifiedName().toString());
                    if (current) {
                        auto child = std::make_unique<XmlNode>();
                        child->name = path.constLast();
                        child->attributes = reader.attributes();
                        child->parent = current;
                        XmlNode *raw = child.get();
                        current->children.push_back(std::move(child));
                        current = raw;
                    } else if (path == queryPath) {
                        row = std::make_unique<XmlNode>();
                        row->name = path.constLast();
                        row->attributes = reader.attributes();
                        current = row.get();
                    }
                } else if (reader.isCharacters() && current) {
                    current->text += reader.text().toString();
                } else if (reader.isEndElement()) {
                    if (current) {
                        current = current->parent;
                        if (!current && row) {
                            QStringList values;
                            for (const QPointer<QQmlXmlListModelRole> &role : std::as_const(m_roles)) {
                                if (!role)
                                    continue;
                                const XmlNode *node = descend(row.get(), role->elementName());
                                QString value;
                                if (node)
                                    value = role->attributeName().isEmpty()
                                                ? allText(node)
                                                : node->attributes.value(role->attributeName()).toString();
                                values.append(value);
                            }
                            rows.append(values);
                            row.reset();
                        }
                    }
                    if (!path.isEmpty())
                        path.removeLast();
                }
            }
            if (reader.hasError())
                error = QStringLiteral("line %1: %2").arg(reader.lineNumber()).arg(reader.errorString());
        }
    }

    const int oldCount = count();
    beginResetModel();
    m_roleNames = names;
    m_rows = error.isEmpty() ? rows : QList<QStringList>();
    endResetModel();
    if (count() != oldCount)
        emit countChanged();
    if (!error.isEmpty()) {
        setStatus(Error, error);
        return;
    }
    if (!qFuzzyCompare(m_progress, 1.0)) {
        m_progress = 1.0;
        emit progressChanged(m_progress);
    }
    setStatus(text.isEmpty() ? Null : Ready);
}

namespace QtQmlPrivate {

void registerXmlListModelModule(TypeRegistry *registry) {
    TypeInfo model;
    model.module = QStringLiteral("QtQml.XmlListModel");
    model.major = 6;
    model.minor = 0;
    model.name = QStringLiteral("XmlListModel");
    model.metaObject = &QQmlXmlListModel::staticMetaObject;
    model.create = [] { return static_cast<QObject *>(new QQmlXmlListModel); };
    registry->add(model);
    TypeInfo role = model;
    role.name = QStringLiteral("XmlListModelRole");
    role.metaObject = &QQmlXmlListModelRole::staticMetaObject;
    role.create = [] { return static_cast<QObject *>(new QQmlXmlListModelRole); };
    registry->add(role);
}

} // namespace QtQmlPrivate

#include "moc_qqmlxmllistmodel_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
