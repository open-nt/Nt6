// MIT License - see LICENSE
#pragma once

#include <QtCore/qstringlist.h>
#include <QtGui/qaccessibleobject.h>

class QWidget;

class QAccessibleWidget : public QAccessibleObject, public QAccessibleActionInterface {
public:
    explicit QAccessibleWidget(QWidget *widget, QAccessible::Role role = QAccessible::Client,
                               const QString &name = QString());

    bool isValid() const override;

    QWindow *window() const override;
    int childCount() const override;
    int indexOfChild(const QAccessibleInterface *child) const override;
    QList<std::pair<QAccessibleInterface *, QAccessible::Relation>>
    relations(QAccessible::Relation match = QAccessible::AllRelations) const override;
    QAccessibleInterface *focusChild() const override;

    QRect rect() const override;

    QAccessibleInterface *parent() const override;
    QAccessibleInterface *child(int index) const override;

    QString text(QAccessible::Text t) const override;
    QAccessible::Role role() const override;
    QAccessible::State state() const override;

    QColor foregroundColor() const override;
    QColor backgroundColor() const override;
    void *interface_cast(QAccessible::InterfaceType type) override;

    QStringList actionNames() const override;
    void doAction(const QString &actionName) override;
    QStringList keyBindingsForAction(const QString &actionName) const override;

protected:
    ~QAccessibleWidget() override;
    QWidget *widget() const;
    QObject *parentObject() const;

    void addControllingSignal(const QString &signal);
    void addControllingSignal(const char *signal);

private:
    QAccessible::Role m_role;
    QString m_name;
    QStringList m_controllingSignals;
};
