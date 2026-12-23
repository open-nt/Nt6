// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtGui/qaccessible.h>

class QAccessibleObject : public QAccessibleInterface {
public:
    explicit QAccessibleObject(QObject *object);

    bool isValid() const override;
    QObject *object() const override;

    QRect rect() const override;
    void setText(QAccessible::Text t, const QString &text) override;

    QAccessibleInterface *childAt(int x, int y) const override;

protected:
    ~QAccessibleObject() override;

private:
    QPointer<QObject> m_object;
};

class QAccessibleApplication : public QAccessibleObject {
public:
    QAccessibleApplication();

    QWindow *window() const override;
    int childCount() const override;
    int indexOfChild(const QAccessibleInterface *child) const override;
    QAccessibleInterface *focusChild() const override;

    QAccessibleInterface *parent() const override;
    QAccessibleInterface *child(int index) const override;

    QString text(QAccessible::Text t) const override;
    QAccessible::Role role() const override;
    QAccessible::State state() const override;
};
