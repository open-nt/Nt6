// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>

class QQuick3DObjectPrivate;

class QQuick3DObject : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QQuick3DObject *parent READ parentItem WRITE setParentItem NOTIFY parentChanged DESIGNABLE false FINAL)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data DESIGNABLE false)
    Q_PROPERTY(QQmlListProperty<QQuick3DObject> children READ children NOTIFY childrenChanged DESIGNABLE false)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    explicit QQuick3DObject(QQuick3DObject *parent = nullptr);
    ~QQuick3DObject() override;

    QQuick3DObject *parentItem() const;
    void setParentItem(QQuick3DObject *parentItem);
    QList<QQuick3DObject *> childItems() const;

    QQmlListProperty<QObject> data();
    QQmlListProperty<QQuick3DObject> children();

    bool isComponentComplete() const;

public Q_SLOTS:
    void update();

signals:
    /*!
        This signal is emitted when the parent of the object changes.
    */
    void parentChanged() { emitSignal(&QQuick3DObject::parentChanged); }
    /*!
        This signal is emitted when a child object is added or removed.
    */
    void childrenChanged() { emitSignal(&QQuick3DObject::childrenChanged); }

protected:
    void classBegin() override;
    void componentComplete() override;

private:
    QQuick3DObjectPrivate *d_ptr;
    friend class QQuick3DObjectPrivate;
};
