// MIT License - see LICENSE
//
// The form preview of ntlinguist's Sources and Forms dock, as Qt Linguist's: a .ui file loaded with QUiLoader into a
// window of an MDI area, its texts translated (a text without a translation shows as "#" and its source text), and
// the widgets that show the current message's text in the palette's dark colour.
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtGui/qpalette.h>
#include <QtWidgets/qwidget.h>

#include <functional>

class QMdiArea;
class QMdiSubWindow;

namespace NtLinguistApp {

class FormPreviewView : public QWidget {
    Q_OBJECT
public:
    // A text of a form: its context (the form's class), source text and disambiguation.
    struct Key {
        QString context;
        QString source;
        QString comment;
        bool operator==(const Key &other) const {
            return context == other.context && source == other.source && comment == other.comment;
        }
    };
    // The translation of a text, empty if it has none.
    using Translate = std::function<QString(const Key &key)>;

    explicit FormPreviewView(QWidget *parent = nullptr);

    // Shows the form `fileName` with its texts translated by `translate`, the widgets with the text `current`
    // highlighted. The form is loaded again when `fileName` changes or `reload` is true. Returns false if the form
    // cannot be loaded.
    bool setSourceContext(const QString &fileName, const Translate &translate, const Key &current, bool reload);

    QString fileName() const { return m_fileName; }
    // The loaded form, or nullptr.
    QWidget *form() const { return m_form; }
    // The widgets highlighted.
    QList<QWidget *> highlightedWidgets() const;

    // What a text shows: its translation, or "#" and its source text.
    static QString displayText(const QString &source, const QString &translation);

private:
    void highlight(const Key &current);
    QStringList texts(QWidget *widget) const;

    QMdiArea *m_area;
    QPointer<QMdiSubWindow> m_window;
    QPointer<QWidget> m_form;
    QString m_fileName;
    QHash<QString, QList<Key>> m_keys; // by the text shown
    struct Saved {
        QPalette palette;
        bool autoFill = false;
    };
    QHash<QWidget *, Saved> m_highlighted;
};

} // namespace NtLinguistApp
