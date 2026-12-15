// MIT License - see LICENSE
//
// The models of the Context and Strings views: a column of state icons per language, tinted by language, then the
// context's name and its count of finished messages, or the message's source text and its index.
#pragma once

#include "datamodel.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtGui/qcolor.h>
#include <QtGui/qicon.h>

namespace NtLinguistApp {

// The tint of the language column `model`: seven colours in turn.
QColor languageTint(int model);
// The icon of a state; `warning` when a validation found something wrong with the message.
QIcon stateIcon(State state, bool warning = false);

class ContextModel : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit ContextModel(MultiDataModel *data, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    // The column of the name, after the language columns.
    int nameColumn() const { return m_data->modelCount(); }

private:
    MultiDataModel *m_data;
};

class MessageModel : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit MessageModel(MultiDataModel *data, QObject *parent = nullptr);

    // Shows the messages of `context` (-1 for none).
    void setContext(int context);
    int context() const { return m_context; }

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    int textColumn() const { return m_data->modelCount(); }

private:
    MultiDataModel *m_data;
    int m_context = -1;
};

} // namespace NtLinguistApp
