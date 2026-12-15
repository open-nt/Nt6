// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtWidgets/qwidget.h>

class QIODevice;
class QUndoStack;

class QDesignerFormWindowInterface : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QString fileName READ fileName WRITE setFileName NOTIFY fileNameChanged)
    Q_PROPERTY(bool dirty READ isDirty WRITE setDirty NOTIFY changed)
public:
    explicit QDesignerFormWindowInterface(QWidget *parent = nullptr);
    ~QDesignerFormWindowInterface() override;

    virtual QString fileName() const = 0;
    virtual QString contents() const = 0;
    virtual bool setContents(QIODevice *device, QString *errorMessage = nullptr) = 0;
    virtual bool setContents(const QString &contents) = 0;
    virtual bool isDirty() const = 0;
    virtual QWidget *mainContainer() const = 0;
    virtual QUndoStack *commandHistory() const = 0;
    virtual QList<QWidget *> selectedWidgets() const = 0;

    QString author() const;
    QString comment() const;

public slots:
    virtual void setFileName(const QString &fileName) = 0;
    virtual void setDirty(bool dirty) = 0;
    virtual void selectWidget(QWidget *widget, bool select = true) = 0;
    virtual void clearSelection(bool update = true) = 0;

signals:
    void mainContainerChanged(QWidget *mainContainer);
    void fileNameChanged(const QString &fileName);
    void changed();
    void selectionChanged();
    void geometryChanged();
    void objectRemoved(QObject *object);
};
