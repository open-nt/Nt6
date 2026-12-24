// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmllist.h>

// DelegateChooser and DelegateChoice (Qt.labs.models, and QtQml.Models from Qt 6.9): a delegate that picks one of
// several delegates for each entry of a model, by the value of a role or by the entry's row, column or index.

// The base of delegates that are made of other delegates. Being a QQmlComponent, it fits every "delegate" property.
class QQmlAbstractDelegateComponent : public QQmlComponent {
    Q_OBJECT

public:
    explicit QQmlAbstractDelegateComponent(QObject *parent = nullptr);
    ~QQmlAbstractDelegateComponent() override;

    // The delegate to use for an entry: `entry` is what QtQuickPrivate::ModelAdaptor::entry() gives for it.
    virtual QQmlComponent *delegate(const QVariantMap &entry, int row, int column) const = 0;

    // A chooser makes nothing by itself: a view asks it for the delegate first.
    QObject *create(QQmlContext *context = nullptr) override;
    QObject *beginCreate(QQmlContext *context) override;
    void completeCreate() override;

signals:
    // Emitted when the choice of delegates may have changed: a view makes its delegates again.
    void delegateChanged() { emitSignal(&QQmlAbstractDelegateComponent::delegateChanged); }
};

// DelegateChoice: one delegate of a DelegateChooser, and the entries it is for.
class QQmlDelegateChoice : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariant roleValue READ roleValue WRITE setRoleValue NOTIFY roleValueChanged)
    Q_PROPERTY(int row READ row WRITE setRow NOTIFY rowChanged)
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY indexChanged)
    Q_PROPERTY(int column READ column WRITE setColumn NOTIFY columnChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit QQmlDelegateChoice(QObject *parent = nullptr);
    ~QQmlDelegateChoice() override;

    QVariant roleValue() const { return m_roleValue; }
    void setRoleValue(const QVariant &value);
    int row() const { return m_row; }
    void setRow(int row);
    int index() const { return m_index; }
    void setIndex(int index);
    int column() const { return m_column; }
    void setColumn(int column);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);

    // True if this choice is for the entry `index`, in `row` and `column`, whose role value is `value`.
    bool matches(const QVariant &value, int index, int row, int column) const;

signals:
    void roleValueChanged() { emitSignal(&QQmlDelegateChoice::roleValueChanged); }
    void rowChanged() { emitSignal(&QQmlDelegateChoice::rowChanged); }
    void indexChanged() { emitSignal(&QQmlDelegateChoice::indexChanged); }
    void columnChanged() { emitSignal(&QQmlDelegateChoice::columnChanged); }
    void delegateChanged() { emitSignal(&QQmlDelegateChoice::delegateChanged); }
    // Any of the above.
    void changed() { emitSignal(&QQmlDelegateChoice::changed); }

private:
    QVariant m_roleValue;
    int m_row = -1;
    int m_index = -1;
    int m_column = -1;
    QPointer<QQmlComponent> m_delegate;
};

// DelegateChooser: the first of its choices that is for an entry makes the entry's delegate.
class QQmlDelegateChooser : public QQmlAbstractDelegateComponent {
    Q_OBJECT
    Q_PROPERTY(QString role READ role WRITE setRole NOTIFY roleChanged)
    Q_PROPERTY(QQmlListProperty<QQmlDelegateChoice> choices READ choices CONSTANT)
    Q_CLASSINFO("DefaultProperty", "choices")

public:
    explicit QQmlDelegateChooser(QObject *parent = nullptr);
    ~QQmlDelegateChooser() override;

    QString role() const { return m_role; }
    void setRole(const QString &role);
    QQmlListProperty<QQmlDelegateChoice> choices();

    QQmlComponent *delegate(const QVariantMap &entry, int row, int column) const override;

signals:
    void roleChanged() { emitSignal(&QQmlDelegateChooser::roleChanged); }

private:
    static void choiceAppend(QQmlListProperty<QQmlDelegateChoice> *prop, QQmlDelegateChoice *choice);
    static qsizetype choiceCount(QQmlListProperty<QQmlDelegateChoice> *prop);
    static QQmlDelegateChoice *choiceAt(QQmlListProperty<QQmlDelegateChoice> *prop, qsizetype index);
    static void choiceClear(QQmlListProperty<QQmlDelegateChoice> *prop);

    QString m_role;
    QList<QPointer<QQmlDelegateChoice>> m_choices;
};

namespace QtQuickPrivate {

// The component that makes the delegate of an entry of a view: `delegate` itself, or, for a DelegateChooser (or any
// QQmlAbstractDelegateComponent), the delegate it picks for the entry, following nested choosers. `entry` is what
// ModelAdaptor::entry() gives for the entry; `row` and `column` are its cell, the row being its index in a list.
// Returns nullptr if there is no delegate for the entry.
QQmlComponent *resolveDelegate(QObject *delegate, const QVariantMap &entry, int row, int column);

} // namespace QtQuickPrivate
