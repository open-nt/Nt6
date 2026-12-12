// MIT License - see LICENSE
#pragma once

// The widget box: the classes that can be dragged onto a form, in categories.

#include <QtGui/qicon.h>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qwidget.h>

class QLineEdit;

namespace QtDesignerPrivate {

struct WidgetBoxEntry {
    QString className;
    QString title;
    QIcon icon;      // optional
    QString toolTip; // optional
};

struct WidgetBoxCategory {
    QString name;
    QList<WidgetBoxEntry> entries;
};

// The icon of a class of the widget box (a placeholder cube for a class that has none).
// The icon drawn for the name in assets/designer-icons (a class, or Action_<Name>), with its disabled look; null for none.
QIcon drawnDesignerIcon(const QString &name);
QIcon widgetBoxIcon(const QString &className);

// The categories of Designer's widget box, with the classes that the form builder can make.
QList<WidgetBoxCategory> defaultWidgetBox();

class WidgetBoxTree : public QTreeWidget {
    Q_OBJECT
public:
    explicit WidgetBoxTree(QWidget *parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QPoint m_press;
    QString m_pressed;
};

class WidgetBox : public QWidget {
    Q_OBJECT
public:
    explicit WidgetBox(QWidget *parent = nullptr);
    void setCategories(const QList<WidgetBoxCategory> &categories);
    // The class of an entry, by its title or class name.
    QStringList classNames() const;

signals:
    // An entry was double clicked: add a widget of the class to the form.
    void widgetActivated(const QString &className);

private:
    void filter(const QString &text);
    QLineEdit *m_filter;
    WidgetBoxTree *m_tree;
};

} // namespace QtDesignerPrivate
