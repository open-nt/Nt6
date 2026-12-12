// MIT License - see LICENSE
#include "messagemodel.h"

#include <QtGui/qfont.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpixmap.h>

#include <array>

namespace NtLinguistApp {

namespace {

constexpr std::array<QRgb, 7> kTints = {qRgb(210, 235, 250), qRgb(210, 250, 220), qRgb(250, 240, 210),
                                        qRgb(210, 250, 250), qRgb(250, 230, 200), qRgb(250, 210, 210),
                                        qRgb(235, 210, 250)};

const QColor kGreen(7, 130, 25);
const QColor kOrange(255, 165, 0);
const QColor kGrey(126, 126, 126);
const QColor kRed(255, 0, 0);

QPixmap canvas() {
    QPixmap p(16, 16);
    p.fill(Qt::transparent);
    return p;
}

QIcon check(const QColor &colour) {
    QPixmap p = canvas();
    QPainter painter(&p);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(colour, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath path;
    path.moveTo(2.5, 8.5);
    path.lineTo(6.0, 12.0);
    path.lineTo(14.0, 4.0);
    painter.drawPath(path);
    return QIcon(p);
}

QIcon dots(const QColor &colour) {
    QPixmap p = canvas();
    QPainter painter(&p);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    for (int i = 0; i < 3; ++i)
        painter.drawEllipse(QPointF(3.5 + 4.5 * i, 8.5), 1.6, 1.6);
    return QIcon(p);
}

QIcon exclamation(const QColor &colour) {
    QPixmap p = canvas();
    QPainter painter(&p);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    painter.drawRect(QRectF(7, 3, 2, 7));
    painter.drawRect(QRectF(7, 11.5, 2, 2));
    return QIcon(p);
}

} // namespace

QColor languageTint(int model) { return QColor(kTints.at(static_cast<std::size_t>(model) % kTints.size())); }

QIcon stateIcon(State state, bool warning) {
    switch (state) {
    case State::Absent:
        return {};
    case State::Untranslated:
        return warning ? exclamation(kRed) : dots(kGrey);
    case State::Unfinished:
        return warning ? exclamation(kRed) : dots(kOrange);
    case State::Finished:
        return check(warning ? kOrange : kGreen);
    case State::Obsolete:
        return check(kGrey);
    }
    return {};
}

ContextModel::ContextModel(MultiDataModel *data, QObject *parent) : QAbstractTableModel(parent), m_data(data) {
    connect(data, &MultiDataModel::modelsChanged, this, [this] {
        beginResetModel();
        endResetModel();
    });
    connect(data, &MultiDataModel::messageChanged, this,
            [this](int context, int) { emit dataChanged(index(context, 0), index(context, columnCount() - 1)); });
    connect(data, &MultiDataModel::checksChanged, this, [this] {
        if (rowCount())
            emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
    });
}

int ContextModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : int(m_data->contexts().size());
}

int ContextModel::columnCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_data->modelCount() + 2;
}

QVariant ContextModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid())
        return {};
    const int c = index.row();
    const int column = index.column();
    const int n = m_data->modelCount();
    if (column < n) {
        if (role == Qt::DecorationRole) {
            const State s = m_data->contextState(c, column);
            return stateIcon(s, s != State::Obsolete && m_data->contextHasWarnings(c, column));
        }
        if (role == Qt::ToolTipRole)
            return QStringLiteral("Completion status for %1").arg(m_data->model(column)->languageName());
        if (role == Qt::UserRole) // for sorting: the state
            return int(m_data->contextState(c, column));
        return {};
    }
    const bool obsolete = m_data->messageCount(c) == 0;
    if (column == n) {
        const QString &name = m_data->contexts().at(c).name;
        if (role == Qt::DisplayRole || role == Qt::ToolTipRole)
            return name.isEmpty() ? QStringLiteral("<unnamed context>") : name;
        if (role == Qt::FontRole) {
            QFont f;
            f.setBold(true);
            return f;
        }
    } else if (role == Qt::DisplayRole) {
        return QStringLiteral("%1/%2").arg(m_data->finishedCount(c)).arg(m_data->messageCount(c));
    } else if (role == Qt::UserRole) {
        return m_data->finishedCount(c);
    } else if (role == Qt::ToolTipRole) {
        return QStringLiteral("%1 unfinished message(s) left.").arg(m_data->messageCount(c) - m_data->finishedCount(c));
    }
    if (role == Qt::ForegroundRole && obsolete)
        return QColor(Qt::gray);
    return {};
}

QVariant ContextModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal)
        return {};
    const int n = m_data->modelCount();
    if (section < n) {
        if (role == Qt::DecorationRole)
            return stateIcon(State::Obsolete);
        if (role == Qt::ToolTipRole)
            return m_data->model(section)->englishLanguageName();
        return {};
    }
    if (role == Qt::DisplayRole)
        return section == n ? QStringLiteral("Context") : QStringLiteral("Items");
    return {};
}

MessageModel::MessageModel(MultiDataModel *data, QObject *parent) : QAbstractTableModel(parent), m_data(data) {
    connect(data, &MultiDataModel::modelsChanged, this, [this] {
        beginResetModel();
        if (m_context >= m_data->contexts().size())
            m_context = -1;
        endResetModel();
    });
    connect(data, &MultiDataModel::messageChanged, this, [this](int context, int message) {
        if (context == m_context)
            emit dataChanged(index(message, 0), index(message, columnCount() - 1));
    });
    connect(data, &MultiDataModel::checksChanged, this, [this] {
        if (rowCount())
            emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
    });
}

void MessageModel::setContext(int context) {
    if (context == m_context)
        return;
    beginResetModel();
    m_context = context;
    endResetModel();
}

int MessageModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid() || m_context < 0)
        return 0;
    return int(m_data->contexts().at(m_context).messages.size());
}

int MessageModel::columnCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_data->modelCount() + 2;
}

QVariant MessageModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || m_context < 0)
        return {};
    const int m = index.row();
    const int column = index.column();
    const int n = m_data->modelCount();
    if (column < n) {
        if (role == Qt::DecorationRole)
            return stateIcon(m_data->state(m_context, m, column), m_data->hasWarnings(m_context, m, column));
        if (role == Qt::UserRole)
            return int(m_data->state(m_context, m, column));
        return {};
    }
    if (column == n) {
        const auto &message = m_data->contexts().at(m_context).messages.at(m);
        if (role == Qt::DisplayRole) {
            QString text = message.sourceText;
            if (text.isEmpty())
                if (const Message *any = m_data->anyMessage(m_context, m))
                    text = any->id;
            return text.simplified();
        }
        if (role == Qt::ToolTipRole)
            return message.sourceText;
    } else if (role == Qt::DisplayRole || role == Qt::UserRole) {
        return m + 1;
    }
    if (role == Qt::ForegroundRole && m_data->isObsolete(m_context, m))
        return QColor(Qt::gray);
    return {};
}

QVariant MessageModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal)
        return {};
    const int n = m_data->modelCount();
    if (section < n) {
        if (role == Qt::DecorationRole)
            return stateIcon(State::Obsolete);
        if (role == Qt::ToolTipRole)
            return m_data->model(section)->englishLanguageName();
        return {};
    }
    if (role == Qt::DisplayRole)
        return section == n ? QStringLiteral("Source text") : QStringLiteral("Index");
    return {};
}

} // namespace NtLinguistApp
