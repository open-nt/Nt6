// MIT License - see LICENSE

#include "formpreviewview.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qtranslator.h>
#include <QtUiTools/quiloader.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmdiarea.h>
#include <QtWidgets/qmdisubwindow.h>
#include <QtWidgets/qtabwidget.h>
#include <QtWidgets/qtoolbox.h>

#include <utility>

namespace NtLinguistApp {

namespace {

// Gives the texts of the form being loaded what they show, and remembers which text each came from.
class PreviewTranslator : public QTranslator {
public:
    PreviewTranslator(FormPreviewView::Translate translate, QHash<QString, QList<FormPreviewView::Key>> *keys)
        : m_translate(std::move(translate)), m_keys(keys) {}

    QString translate(const char *context, const char *sourceText, const char *disambiguation, int n) const override {
        Q_UNUSED(n);
        const FormPreviewView::Key key{QString::fromUtf8(context), QString::fromUtf8(sourceText),
                                       QString::fromUtf8(disambiguation)};
        const QString shown = FormPreviewView::displayText(key.source, m_translate(key));
        QList<FormPreviewView::Key> &keys = (*m_keys)[shown];
        if (!keys.contains(key))
            keys.append(key);
        return shown;
    }
    bool isEmpty() const override { return false; }

private:
    FormPreviewView::Translate m_translate;
    QHash<QString, QList<FormPreviewView::Key>> *m_keys;
};

} // namespace

FormPreviewView::FormPreviewView(QWidget *parent) : QWidget(parent), m_area(new QMdiArea(this)) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_area);
}

QString FormPreviewView::displayText(const QString &source, const QString &translation) {
    return translation.isEmpty() ? QLatin1Char('#') + source : translation;
}

bool FormPreviewView::setSourceContext(const QString &fileName, const Translate &translate, const Key &current,
                                       bool reload) {
    setToolTip(fileName);
    if (fileName != m_fileName || reload || !m_form) {
        m_highlighted.clear();
        if (m_window) {
            m_area->removeSubWindow(m_window);
            delete m_window;
        }
        m_keys.clear();
        m_fileName = fileName;
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        PreviewTranslator translator(translate, &m_keys);
        QCoreApplication::installTranslator(&translator);
        QUiLoader loader;
        QWidget *form = loader.load(&file);
        QCoreApplication::removeTranslator(&translator);
        if (!form)
            return false;
        m_form = form;
        m_window = m_area->addSubWindow(form);
        // At the form's smallest, as Qt Linguist shows it: the window's frame and title around its minimum size.
        const QSize content = form->sizeHint().expandedTo(form->minimumSizeHint());
        m_window->resize(m_window->sizeHint() - content + form->minimumSizeHint());
        m_window->move(0, 0);
        m_window->show();
    }
    highlight(current);
    return true;
}

QStringList FormPreviewView::texts(QWidget *widget) const {
    QStringList out;
    const QMetaObject *meta = widget->metaObject();
    for (int i = 0; i < meta->propertyCount(); ++i) {
        const QMetaProperty p = meta->property(i);
        if (p.typeId() == QMetaType::QString)
            out.append(p.read(widget).toString());
    }
    if (auto *combo = qobject_cast<QComboBox *>(widget))
        for (int i = 0; i < combo->count(); ++i)
            out.append(combo->itemText(i));
    if (auto *tabs = qobject_cast<QTabWidget *>(widget))
        for (int i = 0; i < tabs->count(); ++i)
            out << tabs->tabText(i) << tabs->tabToolTip(i);
    if (auto *box = qobject_cast<QToolBox *>(widget))
        for (int i = 0; i < box->count(); ++i)
            out.append(box->itemText(i));
    if (auto *list = qobject_cast<QListWidget *>(widget))
        for (int i = 0; i < list->count(); ++i)
            out.append(list->item(i)->text());
    return out;
}

void FormPreviewView::highlight(const Key &current) {
    for (auto it = m_highlighted.cbegin(); it != m_highlighted.cend(); ++it) {
        it.key()->setPalette(it.value().palette);
        it.key()->setAutoFillBackground(it.value().autoFill);
    }
    m_highlighted.clear();
    if (!m_form)
        return;
    QList<QWidget *> widgets{m_form};
    widgets += m_form->findChildren<QWidget *>();
    for (QWidget *w : std::as_const(widgets)) {
        bool hit = false;
        for (const QString &text : texts(w)) {
            const auto keys = m_keys.constFind(text);
            if (keys != m_keys.cend() && keys->contains(current)) {
                hit = true;
                break;
            }
        }
        if (!hit)
            continue;
        // The widget, and what it holds, in the dark colour of the palette, its texts in the light one.
        m_highlighted.insert(w, {w->palette(), w->autoFillBackground()});
        QPalette p = w->palette();
        const QColor dark = p.color(QPalette::Dark);
        const QColor light = p.color(QPalette::Light);
        for (QPalette::ColorRole role : {QPalette::Window, QPalette::Base, QPalette::Button})
            p.setColor(role, dark);
        for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            p.setColor(role, light);
        w->setPalette(p);
        w->setAutoFillBackground(true);
    }
}

QList<QWidget *> FormPreviewView::highlightedWidgets() const { return m_highlighted.keys(); }

} // namespace NtLinguistApp
