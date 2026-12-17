// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>

class QVirtualKeyboardAbstractInputMethod;

class QVirtualKeyboardSelectionListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum class Type { WordCandidateList = 0 };
    Q_ENUM(Type)

    enum class Role {
        Display = Qt::DisplayRole,
        WordCompletionLength = Qt::UserRole + 1,
        Dictionary,
        CanRemoveSuggestion
    };
    Q_ENUM(Role)

    enum class DictionaryType { Default, User };
    Q_ENUM(DictionaryType)

    explicit QVirtualKeyboardSelectionListModel(QObject *parent = nullptr);
    ~QVirtualKeyboardSelectionListModel() override;

    void setDataSource(QVirtualKeyboardAbstractInputMethod *dataSource, Type type);
    QVirtualKeyboardAbstractInputMethod *dataSource() const;

    int count() const;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void selectItem(int index);
    Q_INVOKABLE void removeItem(int index);
    Q_INVOKABLE QVariant dataAt(int index, QVirtualKeyboardSelectionListModel::Role role = Role::Display) const;

signals:
    /*!
        This signal is emitted when the number of items changes.
    */
    void countChanged() { emitSignal(&QVirtualKeyboardSelectionListModel::countChanged); }
    /*!
        This signal is emitted when the item at \a index becomes the active one; -1 is no item.
    */
    void activeItemChanged(int index) { emitSignal(&QVirtualKeyboardSelectionListModel::activeItemChanged, index); }
    /*!
        This signal is emitted when the item at \a index is selected.
    */
    void itemSelected(int index) { emitSignal(&QVirtualKeyboardSelectionListModel::itemSelected, index); }

private:
    void sourceChanged(Type type);
    void sourceActiveItemChanged(Type type, int index);

    QPointer<QVirtualKeyboardAbstractInputMethod> m_source;
    Type m_type = Type::WordCandidateList;
    int m_count = 0;
    QMetaObject::Connection m_changed;
    QMetaObject::Connection m_activeChanged;
};
