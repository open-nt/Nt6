// MIT License - see LICENSE
#include "messageeditor.h"

#include "messagemodel.h"

#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlabel.h>

namespace NtLinguistApp {

FormatTextEdit::FormatTextEdit(QWidget *parent) : QTextEdit(parent) {
    setAcceptRichText(false);
    setTabChangesFocus(true);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(this, &QTextEdit::textChanged, this, [this] { fit(); });
    connect(this, &QTextEdit::undoAvailable, this, [this](bool available) { m_canUndo = available; });
    connect(this, &QTextEdit::redoAvailable, this, [this](bool available) { m_canRedo = available; });
}

void FormatTextEdit::setText(const QString &text) {
    const QSignalBlocker blocker(this);
    setPlainText(text);
    fit();
}

QSize FormatTextEdit::sizeHint() const {
    const QFontMetrics fm(font());
    const int frame = frameWidth() * 2 + 4;
    const int width = std::max(viewport()->width(), 40) - 4;
    QString text = toPlainText();
    if (text.isEmpty())
        text = QStringLiteral(" ");
    const QRect r = fm.boundingRect(QRect(0, 0, width, 1 << 20), Qt::TextWordWrap, text);
    return {QTextEdit::sizeHint().width(), std::max(r.height(), fm.lineSpacing()) + frame};
}

QSize FormatTextEdit::minimumSizeHint() const { return {40, sizeHint().height()}; }

void FormatTextEdit::fit() {
    const int h = sizeHint().height();
    if (height() != h)
        setFixedHeight(h);
}

void FormatTextEdit::resizeEvent(QResizeEvent *event) {
    QTextEdit::resizeEvent(event);
    fit();
}

void FormatTextEdit::focusInEvent(QFocusEvent *event) {
    QTextEdit::focusInEvent(event);
    emit focused();
}

FormWidget::FormWidget(const QString &label, bool editable, QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    m_label = new QLabel(label, this);
    QFont bold = m_label->font();
    bold.setBold(true);
    m_label->setFont(bold);
    m_editor = new FormatTextEdit(this);
    m_editor->setReadOnly(!editable);
    if (!editable) {
        m_editor->setFrameShape(QFrame::NoFrame);
        m_editor->setFocusPolicy(Qt::ClickFocus);
    }
    layout->addWidget(m_label);
    layout->addWidget(m_editor);
}

MessageEditor::MessageEditor(MultiDataModel *data, QWidget *parent) : QScrollArea(parent), m_data(data) {
    setObjectName(QStringLiteral("scroll area"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    m_content = new QFrame;
    m_content->setAutoFillBackground(true);
    m_content->setBackgroundRole(QPalette::Base);
    m_layout = new QVBoxLayout(m_content);
    m_layout->setContentsMargins(7, 7, 7, 7);
    m_layout->setSpacing(4);

    auto *top = new QHBoxLayout;
    m_source = new FormWidget(QStringLiteral("Source text"), false);
    m_ncr = new QCheckBox(QStringLiteral("NCR mode"));
    m_ncr->setEnabled(false); // numeric character references come with the editors' highlighting (step 7c)
    top->addWidget(m_source, 1);
    top->addWidget(m_ncr, 0, Qt::AlignTop);
    m_layout->addLayout(top);
    m_pluralSource = new FormWidget(QStringLiteral("Source text (Plural)"), false);
    m_layout->addWidget(m_pluralSource);
    m_comments = new FormWidget(QStringLiteral("Developer comments"), false);
    m_comments->setObjectName(QStringLiteral("comment/context view"));
    m_layout->addWidget(m_comments);
    m_layout->addStretch(1);
    setWidget(m_content);

    connect(data, &MultiDataModel::modelsChanged, this, [this] {
        m_currentModel = -1;
        m_currentForm = -1;
        m_currentEditor = nullptr;
        rebuild();
    });
    connect(data, &MultiDataModel::messageChanged, this, [this](int context, int message) {
        if (context == m_context && message == m_message && !m_updating)
            refresh();
    });
    rebuild();
}

void MessageEditor::rebuild() {
    for (const Language &l : std::as_const(m_languages))
        delete l.box;
    m_languages.clear();
    for (int i = 0; i < m_data->modelCount(); ++i) {
        const DataModel *model = m_data->model(i);
        Language l;
        l.box = new QWidget(m_content);
        l.box->setAutoFillBackground(true);
        QPalette p = l.box->palette();
        p.setColor(QPalette::Window, languageTint(i));
        l.box->setPalette(p);
        l.box->setToolTip(model->englishLanguageName());
        auto *layout = new QVBoxLayout(l.box);
        layout->setContentsMargins(5, 5, 5, 5);
        layout->setSpacing(6);
        const int forms = std::max(model->formCount(), 1);
        for (int f = 0; f < forms; ++f) {
            auto *w = new FormWidget(QString(), !model->isReadOnly(), l.box);
            layout->addWidget(w);
            l.forms.append(w);
            FormatTextEdit *e = w->editor();
            connect(e, &QTextEdit::textChanged, this, [this, i, f, e] {
                if (m_updating || m_context < 0)
                    return;
                m_updating = true;
                m_data->setTranslation(m_context, m_message, i, f, e->toPlainText());
                m_updating = false;
            });
            connect(e, &FormatTextEdit::focused, this, [this, i, f, e] { editorFocused(i, f, e); });
            connect(e, &QTextEdit::undoAvailable, this, &MessageEditor::editorChanged);
            connect(e, &QTextEdit::copyAvailable, this, &MessageEditor::editorChanged);
        }
        l.comment = new FormWidget(QStringLiteral("Translator comments for %1").arg(model->languageName()),
                                   !model->isReadOnly(), l.box);
        layout->addWidget(l.comment);
        FormatTextEdit *c = l.comment->editor();
        connect(c, &QTextEdit::textChanged, this, [this, i, c] {
            if (m_updating || m_context < 0)
                return;
            m_updating = true;
            m_data->setTranslatorComment(m_context, m_message, i, c->toPlainText());
            m_updating = false;
        });
        connect(c, &FormatTextEdit::focused, this, [this, i, c] { editorFocused(i, -1, c); });
        m_layout->insertWidget(m_layout->count() - 1, l.box);
        m_languages.append(l);
    }
    if (m_context >= m_data->contexts().size() ||
        (m_context >= 0 && m_message >= m_data->contexts().at(m_context).messages.size()))
        m_context = m_message = -1;
    refresh();
}

void MessageEditor::showMessage(int context, int message) {
    if (context == m_context && message == m_message)
        return;
    m_context = context;
    m_message = message;
    refresh();
}

void MessageEditor::refresh() {
    const bool none = m_context < 0 || m_message < 0;
    const Message *any = none ? nullptr : m_data->anyMessage(m_context, m_message);
    m_updating = true;
    m_source->setVisible(any);
    m_ncr->setVisible(any);
    if (any) {
        m_source->editor()->setText(any->sourceText);
        // A TS file keeps one source text, also for a plural message: the plural one is never shown.
        m_pluralSource->setVisible(false);
        QStringList comments;
        if (!any->comment.isEmpty())
            comments.append(any->comment);
        if (!any->extraComment.isEmpty())
            comments.append(any->extraComment);
        m_comments->setVisible(!comments.isEmpty());
        m_comments->editor()->setText(comments.join(QLatin1Char('\n')));
    } else {
        m_pluralSource->setVisible(false);
        m_comments->setVisible(false);
    }
    for (int i = 0; i < m_languages.size(); ++i) {
        const Language &l = m_languages.at(i);
        const Message *m = none ? nullptr : m_data->message(m_context, m_message, i);
        l.box->setVisible(m);
        if (!m)
            continue;
        const DataModel *model = m_data->model(i);
        const QStringList names = model->formNames();
        const bool readOnly =
            model->isReadOnly() || m->type == Message::Type::Obsolete || m->type == Message::Type::Vanished;
        const int shown = m->plural ? int(l.forms.size()) : 1;
        for (int f = 0; f < l.forms.size(); ++f) {
            FormWidget *w = l.forms.at(f);
            w->setVisible(f < shown);
            if (f >= shown)
                continue;
            QString label = QStringLiteral("Translation to %1").arg(model->languageName());
            // The first form is named only once the message has stored forms of its own, as in Qt Linguist.
            if (m->plural && f < names.size() && (f > 0 || m->translations.size() > 1))
                label += QStringLiteral(" (%1)").arg(names.at(f));
            w->label()->setText(label);
            w->editor()->setText(m->translations.value(f));
            w->editor()->setReadOnly(readOnly);
        }
        l.comment->editor()->setText(m->translatorComment);
        l.comment->editor()->setReadOnly(readOnly);
    }
    m_updating = false;
}

void MessageEditor::editorFocused(int model, int form, FormatTextEdit *editor) {
    m_currentEditor = editor;
    m_currentForm = form;
    if (model != m_currentModel) {
        m_currentModel = model;
        emit currentModelChanged(model);
    }
    emit editorChanged();
}

FormatTextEdit *MessageEditor::currentEditor() const { return m_currentEditor; }

void MessageEditor::focusTranslation(int model) {
    if (model < 0 || model >= m_languages.size())
        model = 0;
    for (int i = 0; i < m_languages.size(); ++i) {
        const int at = (model + i) % int(m_languages.size());
        const Language &l = m_languages.at(at);
        if (l.box->isVisible() && !l.forms.isEmpty()) {
            FormatTextEdit *e = l.forms.first()->editor();
            e->setFocus();
            editorFocused(at, 0, e);
            ensureWidgetVisible(e);
            return;
        }
    }
}

void MessageEditor::setCurrentTranslation(const QString &text) {
    if (m_currentModel < 0 || m_currentForm < 0 || m_currentModel >= m_languages.size())
        return;
    const Language &l = m_languages.at(m_currentModel);
    if (m_currentForm < l.forms.size())
        l.forms.at(m_currentForm)->editor()->setPlainText(text); // counts as an edit, and can be undone
}

} // namespace NtLinguistApp
