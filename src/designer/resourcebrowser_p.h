// MIT License - see LICENSE
#pragma once

// The Resource Browser: the resource collections (.qrc files) of the form with their prefixes and files, buttons to add,
// create, edit and remove them, and a dialog to choose an image from them.

#include "formwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtWidgets/qwidget.h>

class QTreeWidget;
class QPushButton;

namespace QtDesignerPrivate {

class ResourceBrowser : public QWidget {
    Q_OBJECT
public:
    explicit ResourceBrowser(QWidget *parent = nullptr);
    void setFormWindow(FormWindow *form);
    // The tree, for tests: files of the collections as the top level, prefixes below, resources at the bottom (their
    // text is the resource name).
    QTreeWidget *tree() const { return m_tree; }
    // Asks for an image: a resource of the form (":/prefix/name") or, with the button, a file. Returns the choice, or
    // an empty string.
    static QString chooseImage(QWidget *parent, FormWindow *form);
    // Edits a collection in a table (prefix, file, alias); saves it if accepted. Returns whether it saved.
    static bool editCollection(QWidget *parent, const QString &path);

private:
    void rebuild();
    void addFile();
    void newFile();
    void edit();
    void remove();
    QString currentLocation() const;
    void updateButtons();
    static void fill(QTreeWidget *tree, FormWindow *form);

    QTreeWidget *m_tree;
    QPushButton *m_addButton, *m_newButton, *m_editButton, *m_removeButton;
    QPointer<FormWindow> m_form;
};

} // namespace QtDesignerPrivate
