// MIT License - see LICENSE
#include "widgetbox_p.h"
#include "resourcebrowser_p.h"

#include "qrcfile_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtreewidget.h>

namespace QtDesignerPrivate {

namespace {
constexpr int ResourceRole = Qt::UserRole + 1;
}

ResourceBrowser::ResourceBrowser(QWidget *parent) : QWidget(parent), m_tree(new QTreeWidget(this)) {
    m_tree->setHeaderHidden(true);
    m_addButton = new QPushButton(tr("Add..."), this);
    m_newButton = new QPushButton(tr("New..."), this);
    m_editButton = new QPushButton(tr("Edit..."), this);
    m_removeButton = new QPushButton(tr("Remove"), this);
    m_addButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_Open")));
    m_addButton->setIconSize(QSize(20, 20));
    m_newButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_New")));
    m_newButton->setIconSize(QSize(20, 20));
    m_editButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_Edit")));
    m_editButton->setIconSize(QSize(20, 20));
    m_removeButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_Delete")));
    m_removeButton->setIconSize(QSize(20, 20));
    auto *buttons = new QHBoxLayout;
    for (QPushButton *b : {m_addButton, m_newButton, m_editButton, m_removeButton})
        buttons->addWidget(b);
    buttons->addStretch();
    auto *layout = new QVBoxLayout(this);
    // The buttons get room around and between them.
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);
    buttons->setSpacing(8);
    layout->addLayout(buttons);
    layout->addWidget(m_tree);
    connect(m_addButton, &QPushButton::clicked, this, &ResourceBrowser::addFile);
    connect(m_newButton, &QPushButton::clicked, this, &ResourceBrowser::newFile);
    connect(m_editButton, &QPushButton::clicked, this, &ResourceBrowser::edit);
    connect(m_removeButton, &QPushButton::clicked, this, &ResourceBrowser::remove);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ResourceBrowser::updateButtons);
    updateButtons();
}

void ResourceBrowser::setFormWindow(FormWindow *form) {
    if (m_form)
        disconnect(m_form, nullptr, this, nullptr);
    m_form = form;
    if (form) {
        connect(form, &FormWindow::structureChanged, this, &ResourceBrowser::rebuild);
        connect(form, &QObject::destroyed, this, [this] { m_tree->clear(); });
    }
    rebuild();
}

void ResourceBrowser::fill(QTreeWidget *tree, FormWindow *form) {
    tree->clear();
    if (!form)
        return;
    for (const QString &location : form->resourceFiles()) {
        auto *top = new QTreeWidgetItem(tree, {location});
        top->setData(0, Qt::UserRole, location);
        QrcFile qrc;
        const QString path = form->resourceFilePath(location);
        QString error;
        if (!QrcFile::load(path, &qrc, &error)) {
            top->setText(0, tr("%1 (%2)").arg(location, error));
            continue;
        }
        QHash<QString, QTreeWidgetItem *> prefixes;
        for (const QrcEntry &e : std::as_const(qrc.entries)) {
            QTreeWidgetItem *&p = prefixes[e.prefix];
            if (!p) {
                p = new QTreeWidgetItem(top, {e.prefix});
                p->setData(0, Qt::UserRole, location);
            }
            auto *leaf = new QTreeWidgetItem(p, {e.resourcePath()});
            leaf->setData(0, Qt::UserRole, location);
            leaf->setData(0, ResourceRole, e.resourcePath());
            const QPixmap pix(QFileInfo(path).absoluteDir().filePath(e.file));
            if (!pix.isNull())
                leaf->setIcon(0, QIcon(pix.scaled(16, 16, Qt::KeepAspectRatio)));
        }
        top->setExpanded(true);
        for (int i = 0; i < top->childCount(); ++i)
            top->child(i)->setExpanded(true);
    }
}

void ResourceBrowser::rebuild() {
    fill(m_tree, m_form);
    updateButtons();
}

QString ResourceBrowser::currentLocation() const {
    const QTreeWidgetItem *item = m_tree->currentItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

void ResourceBrowser::updateButtons() {
    const bool any = m_form && !currentLocation().isEmpty();
    m_addButton->setEnabled(m_form != nullptr);
    m_newButton->setEnabled(m_form != nullptr);
    m_editButton->setEnabled(any);
    m_removeButton->setEnabled(any);
}

void ResourceBrowser::addFile() {
    if (!m_form)
        return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Add Resource File"), QString(),
                                                      tr("Resource files (*.qrc);;All files (*)"));
    if (path.isEmpty())
        return;
    QrcFile check;
    QString error;
    if (!QrcFile::load(path, &check, &error)) {
        QMessageBox::warning(this, tr("Resources"), tr("%1: %2").arg(path, error));
        return;
    }
    // A file next to the form is written relative to it.
    QString location = path;
    if (!m_form->fileName().isEmpty())
        location = QFileInfo(m_form->fileName()).absoluteDir().relativeFilePath(path);
    m_form->addResourceFile(location);
}

void ResourceBrowser::newFile() {
    if (!m_form)
        return;
    const QString path =
        QFileDialog::getSaveFileName(this, tr("New Resource File"), QString(), tr("Resource files (*.qrc)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!QrcFile().save(path, &error)) {
        QMessageBox::warning(this, tr("Resources"), tr("%1: %2").arg(path, error));
        return;
    }
    QString location = path;
    if (!m_form->fileName().isEmpty())
        location = QFileInfo(m_form->fileName()).absoluteDir().relativeFilePath(path);
    m_form->addResourceFile(location);
    editCollection(this, path);
    rebuild();
}

void ResourceBrowser::edit() {
    const QString location = currentLocation();
    if (m_form && !location.isEmpty() && editCollection(this, m_form->resourceFilePath(location)))
        rebuild();
}

void ResourceBrowser::remove() {
    const QString location = currentLocation();
    if (m_form && !location.isEmpty())
        m_form->removeResourceFile(location);
}

bool ResourceBrowser::editCollection(QWidget *parent, const QString &path) {
    QrcFile qrc;
    QString error;
    if (!QrcFile::load(path, &qrc, &error)) {
        QMessageBox::warning(parent, tr("Resources"), tr("%1: %2").arg(path, error));
        return false;
    }
    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Edit Resources - %1").arg(QFileInfo(path).fileName()));
    auto *table = new QTableWidget(int(qrc.entries.size()), 3, &dialog);
    table->setHorizontalHeaderLabels({tr("Prefix"), tr("File"), tr("Alias")});
    table->horizontalHeader()->setStretchLastSection(true);
    auto setRow = [table](int row, const QrcEntry &e) {
        table->setItem(row, 0, new QTableWidgetItem(e.prefix));
        table->setItem(row, 1, new QTableWidgetItem(e.file));
        table->setItem(row, 2, new QTableWidgetItem(e.alias));
    };
    for (int i = 0; i < qrc.entries.size(); ++i)
        setRow(i, qrc.entries.at(i));
    auto *add = new QPushButton(tr("Add Files..."), &dialog);
    auto *del = new QPushButton(tr("Remove"), &dialog);
    const QDir dir = QFileInfo(path).absoluteDir();
    QDialog *dlg = &dialog;
    connect(add, &QPushButton::clicked, dlg, [=] {
        const QStringList files = QFileDialog::getOpenFileNames(dlg, tr("Add Files"), dir.path());
        for (const QString &f : files) {
            const int row = table->rowCount();
            table->insertRow(row);
            const QString prefix = row > 0 ? table->item(row - 1, 0)->text() : QStringLiteral("/");
            setRow(row, {prefix, dir.relativeFilePath(f), QString()});
        }
    });
    connect(del, &QPushButton::clicked, dlg, [=] {
        if (table->currentRow() >= 0)
            table->removeRow(table->currentRow());
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *row = new QHBoxLayout;
    row->addWidget(add);
    row->addWidget(del);
    row->addStretch();
    auto *box = new QVBoxLayout(&dialog);
    box->addLayout(row);
    box->addWidget(table);
    box->addWidget(buttons);
    dialog.resize(560, 360);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    QrcFile out;
    for (int i = 0; i < table->rowCount(); ++i) {
        QrcEntry e{table->item(i, 0)->text().trimmed(), table->item(i, 1)->text().trimmed(),
                   table->item(i, 2)->text().trimmed()};
        if (e.prefix.isEmpty())
            e.prefix = QStringLiteral("/");
        if (!e.file.isEmpty())
            out.entries.append(e);
    }
    if (!out.save(path, &error)) {
        QMessageBox::warning(parent, tr("Resources"), tr("%1: %2").arg(path, error));
        return false;
    }
    return true;
}

QString ResourceBrowser::chooseImage(QWidget *parent, FormWindow *form) {
    const QString filter = tr("Images (*.png *.jpg *.jpeg *.bmp *.svg *.xpm);;All Files (*)");
    if (!form || form->resourceFiles().isEmpty())
        return QFileDialog::getOpenFileName(parent, tr("Choose an Image"), QString(), filter);
    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Choose an Image"));
    auto *tree = new QTreeWidget(&dialog);
    tree->setHeaderHidden(true);
    fill(tree, form);
    QString result;
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *file = buttons->addButton(tr("Choose File..."), QDialogButtonBox::ActionRole);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QDialog *dlg = &dialog;
    connect(file, &QPushButton::clicked, dlg, [=, &result] {
        result = QFileDialog::getOpenFileName(dlg, tr("Choose an Image"), QString(), filter);
        if (!result.isEmpty())
            dlg->done(QDialog::Accepted + 2);
    });
    connect(tree, &QTreeWidget::itemDoubleClicked, dlg, [dlg](QTreeWidgetItem *item) {
        if (!item->data(0, ResourceRole).toString().isEmpty())
            dlg->accept();
    });
    auto *box = new QVBoxLayout(&dialog);
    box->addWidget(tree);
    box->addWidget(buttons);
    const int code = dialog.exec();
    if (code == QDialog::Accepted + 2)
        return result;
    if (code == QDialog::Accepted && tree->currentItem())
        return tree->currentItem()->data(0, ResourceRole).toString();
    return {};
}

} // namespace QtDesignerPrivate

#include "moc_resourcebrowser_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
