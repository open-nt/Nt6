// MIT License - see LICENSE
#include "messageeditor.h"

#include "messagemodel.h"

#include <QtCore/qregularexpression.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qsyntaxhighlighter.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qtoolbutton.h>

#include <algorithm>

namespace NtLinguistApp {

namespace {

// Highlights a message as Qt Linguist does: the character after an accelerator '&' underlined, place markers dark
// green, tags dark magenta with their attribute names in italics and values dark green, and entities red.
class MessageHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString &text) override {
        const int size = int(text.size());
        // Accelerators: "&&" is an ampersand.
        for (int i = 0; i + 1 < size; ++i) {
            if (text.at(i) != QLatin1Char('&'))
                continue;
            if (text.at(i + 1) == QLatin1Char('&')) {
                ++i;
                continue;
            }
            if (!text.at(i + 1).isSpace()) {
                QTextCharFormat underline;
                underline.setFontUnderline(true);
                setFormat(i + 1, 1, underline);
            }
        }
        // Place markers: %1, %n; of %L1 only the '%'.
        static const QRegularExpression marker(QStringLiteral("%(?:[0-9]+|n)?"));
        for (auto it = marker.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            setFormat(int(m.capturedStart()), int(m.capturedLength()), QColor(Qt::darkGreen));
        }
        // Tags, with their attributes.
        static const QRegularExpression tag(QStringLiteral("<(/?[A-Za-z][^\\s>/]*)([^>]*?)(/?>)"));
        static const QRegularExpression attribute(
            QStringLiteral("([^\\s=\"']+)(?:\\s*=\\s*(\"[^\"]*\"|'[^']*'|[^\\s\"'>]+))?"));
        for (auto it = tag.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            setFormat(int(m.capturedStart()), int(m.capturedLength(1)) + 1, QColor(Qt::darkMagenta));
            setFormat(int(m.capturedStart(3)), int(m.capturedLength(3)), QColor(Qt::darkMagenta));
            const QString attributes = m.captured(2);
            const int offset = int(m.capturedStart(2));
            for (auto a = attribute.globalMatch(attributes); a.hasNext();) {
                const QRegularExpressionMatch am = a.next();
                QTextCharFormat italic;
                italic.setFontItalic(true);
                setFormat(offset + int(am.capturedStart(1)), int(am.capturedLength(1)), italic);
                if (am.capturedLength(2) > 0)
                    setFormat(offset + int(am.capturedStart(2)), int(am.capturedLength(2)), QColor(Qt::darkGreen));
            }
        }
        // Entities.
        static const QRegularExpression entity(QStringLiteral("&(?:#[0-9]+|#[xX][0-9A-Fa-f]+|[A-Za-z][A-Za-z0-9]*);"));
        for (auto it = entity.globalMatch(text); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            setFormat(int(m.capturedStart()), int(m.capturedLength()), QColor(Qt::red));
        }
    }
};

} // namespace

FormatTextEdit::FormatTextEdit(QWidget *parent) : QTextEdit(parent) {
    new MessageHighlighter(document());
    setVisualizeWhitespace(true);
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

void FormatTextEdit::setVisualizeWhitespace(bool on) {
    QTextOption option = document()->defaultTextOption();
    QTextOption::Flags flags = option.flags();
    flags.setFlag(QTextOption::ShowTabsAndSpaces, on);
    flags.setFlag(QTextOption::ShowLineAndParagraphSeparators, on);
    option.setFlags(flags);
    document()->setDefaultTextOption(option);
}

void FormatTextEdit::setZoomFont(const QFont &font) {
    setFont(font);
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

namespace {

// The icon of the buttons that add and remove a length variant: a white '+' or '-' on a dark rounded square.
QIcon variantIcon(bool plus, const QPalette &palette) {
    QPixmap pixmap(13, 13);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette.color(QPalette::WindowText));
    painter.drawRoundedRect(QRectF(0.5, 0.5, 12, 12), 2, 2);
    painter.setBrush(palette.color(QPalette::Base));
    painter.drawRect(QRectF(3.5, 5.5, 6, 2));
    if (plus)
        painter.drawRect(QRectF(5.5, 3.5, 2, 6));
    painter.end();
    return QIcon(pixmap);
}

// The space between the label and the fields, and between the fields; the room the "+" buttons take above the first
// field and below the last, with Length Variants on (as Qt Linguist lays them out).
constexpr int kSpacing = 6;
constexpr int kButtonRoomAbove = 12;
constexpr int kButtonRoomBelow = 18;
constexpr int kButtonSize = 24;
constexpr int kFieldIndent = 30;

} // namespace

FormMultiWidget::FormMultiWidget(bool editable, QWidget *parent) : QWidget(parent), m_editable(editable) {
    m_label = new QLabel(this);
    QFont bold = m_label->font();
    bold.setBold(true);
    m_label->setFont(bold);
    addEditor(0);
    syncButtons();
}

FormatTextEdit *FormMultiWidget::addEditor(int index) {
    auto *e = new FormatTextEdit(this);
    e->setReadOnly(m_readOnly || !m_editable);
    e->installEventFilter(this);
    connect(e, &QTextEdit::textChanged, this, [this] {
        if (!m_setting)
            emit variantsEdited();
    });
    connect(e, &FormatTextEdit::focused, this, [this, e] { focusedEditor(e); });
    m_editors.insert(index, e);
    e->show();
    emit editorCreated(e);
    return e;
}

void FormMultiWidget::setVariants(const QStringList &texts) {
    const qsizetype count = std::max<qsizetype>(texts.size(), 1);
    m_setting = true;
    while (m_editors.size() < count)
        addEditor(int(m_editors.size()));
    while (m_editors.size() > count)
        delete m_editors.takeLast();
    for (qsizetype i = 0; i < count; ++i)
        m_editors.at(i)->setText(texts.value(i));
    m_setting = false;
    syncButtons();
}

QStringList FormMultiWidget::variants() const {
    QStringList texts;
    for (const FormatTextEdit *e : m_editors)
        texts.append(e->toPlainText());
    return texts;
}

void FormMultiWidget::setReadOnly(bool readOnly) {
    m_readOnly = readOnly;
    for (FormatTextEdit *e : std::as_const(m_editors))
        e->setReadOnly(readOnly || !m_editable);
    syncButtons();
}

void FormMultiWidget::setLengthVariants(bool on) {
    m_lengthVariants = on;
    syncButtons();
}

void FormMultiWidget::insertVariant(int index) {
    FormatTextEdit *e = addEditor(std::clamp(index, 0, int(m_editors.size())));
    syncButtons();
    e->setFocus();
    emit variantsEdited();
}

void FormMultiWidget::removeVariant(int index) {
    if (index < 0 || index >= m_editors.size())
        return;
    if (m_editors.size() == 1) {
        m_editors.first()->setPlainText(QString()); // an edit, which emits variantsEdited()
        m_editors.first()->setFocus();
        return;
    }
    delete m_editors.takeAt(index);
    syncButtons();
    m_editors.at(std::min(index, int(m_editors.size()) - 1))->setFocus();
    emit variantsEdited();
}

void FormMultiWidget::syncButtons() {
    const auto make = [this](bool plus) {
        auto *b = new QToolButton(this);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setIcon(variantIcon(plus, palette()));
        b->setIconSize(QSize(13, 13));
        b->setFixedSize(kButtonSize, kButtonSize);
        connect(b, &QToolButton::clicked, this, [this, b, plus] {
            if (plus)
                insertVariant(int(m_plus.indexOf(b)));
            else
                removeVariant(int(m_minus.indexOf(b)));
        });
        return b;
    };
    while (m_plus.size() < m_editors.size() + 1)
        m_plus.append(make(true));
    while (m_plus.size() > m_editors.size() + 1)
        delete m_plus.takeLast();
    while (m_minus.size() < m_editors.size())
        m_minus.append(make(false));
    while (m_minus.size() > m_editors.size())
        delete m_minus.takeLast();
    const bool shown = m_lengthVariants && m_editable && !m_readOnly;
    for (QToolButton *b : std::as_const(m_plus))
        b->setVisible(shown);
    for (QToolButton *b : std::as_const(m_minus))
        b->setVisible(shown);
    placeChildren();
}

int FormMultiWidget::editorsTop() const {
    return m_label->sizeHint().height() + kSpacing + (m_lengthVariants ? kButtonRoomAbove : 0);
}

void FormMultiWidget::placeChildren() {
    if (m_plus.size() != m_editors.size() + 1 || m_minus.size() != m_editors.size())
        return; // a field is being added or removed: syncButtons() places them
    const int w = width();
    m_label->setGeometry(0, 0, w, m_label->sizeHint().height());
    const bool buttons = m_lengthVariants;
    const int x = buttons ? kFieldIndent : 0;
    const int fieldWidth = std::max(40, buttons ? w - 2 * kFieldIndent : w);
    int y = editorsTop();
    for (qsizetype i = 0; i < m_editors.size(); ++i) {
        FormatTextEdit *e = m_editors.at(i);
        e->setGeometry(x, y, fieldWidth, e->height()); // the field fits its height to the width
        e->setGeometry(x, y, fieldWidth, e->height());
        // The "+" before the field sits on the gap above it; the "-" beside it, centred.
        m_plus.at(i)->move(0, y - kSpacing / 2 - kButtonSize / 2);
        m_minus.at(i)->move(w - kButtonSize, y + (e->height() - kButtonSize) / 2);
        y += e->height() + kSpacing;
    }
    m_plus.last()->move(0, y - kSpacing / 2 - kButtonSize / 2);
    // As high as the fields: the layout of the language block follows.
    const int h = sizeHint().height();
    if (minimumHeight() != h || maximumHeight() != h)
        setFixedHeight(h);
}

QSize FormMultiWidget::sizeHint() const {
    int h = editorsTop();
    for (const FormatTextEdit *e : m_editors)
        h += e->height();
    h += kSpacing * int(m_editors.size() - 1);
    if (m_lengthVariants)
        h += kButtonRoomBelow;
    return {m_label->sizeHint().width(), h};
}

QSize FormMultiWidget::minimumSizeHint() const { return {40, sizeHint().height()}; }

void FormMultiWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    placeChildren();
}

bool FormMultiWidget::eventFilter(QObject *watched, QEvent *event) {
    // A field that changed its height (its text got longer) moves the ones under it.
    if (event->type() == QEvent::Resize && m_editors.contains(static_cast<FormatTextEdit *>(watched))) {
        const auto *resize = static_cast<QResizeEvent *>(event);
        if (resize->size().height() != resize->oldSize().height())
            placeChildren();
    }
    return QWidget::eventFilter(watched, event);
}

void FormMultiWidget::focusedEditor(FormatTextEdit *editor) {
    // Alt+Delete removes the variant with the focus: the shortcut, and its tool tip, go to its "-" alone.
    for (FormMultiWidget *form : window()->findChildren<FormMultiWidget *>())
        for (QToolButton *b : std::as_const(form->m_minus)) {
            b->setShortcut(QKeySequence());
            b->setToolTip(QString());
        }
    const qsizetype i = m_editors.indexOf(editor);
    if (i >= 0 && i < m_minus.size()) {
        m_minus.at(i)->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Delete));
        m_minus.at(i)->setToolTip(QStringLiteral("Alt+Delete"));
    }
}

MessageEditor::MessageEditor(MultiDataModel *data, QWidget *parent) : QScrollArea(parent), m_data(data) {
    setObjectName(QStringLiteral("scroll area"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    m_content = new QFrame;
    m_content->setAutoFillBackground(true);
    m_content->setBackgroundRole(QPalette::Base);
    m_layout = new QVBoxLayout(m_content);
    // The language boxes reach 5 pixels further out than the source fields, so that their fields line up with
    // the source's, as in Qt Linguist.
    m_layout->setContentsMargins(2, 7, 2, 7);
    m_layout->setSpacing(4);
    auto *head = new QVBoxLayout;
    head->setContentsMargins(5, 0, 5, 0);
    head->setSpacing(4);
    m_layout->addLayout(head);

    auto *top = new QHBoxLayout;
    m_source = new FormWidget(QStringLiteral("Source text"), false);
    m_ncr = new QCheckBox(QStringLiteral("NCR mode"));
    connect(m_ncr, &QCheckBox::toggled, this, [this] { refresh(); });
    top->addWidget(m_source, 1);
    top->addWidget(m_ncr, 0, Qt::AlignTop);
    head->addLayout(top);
    if (const qreal size = m_source->editor()->font().pointSizeF(); size > 0)
        m_basePointSize = m_fontSize = size;
    m_pluralSource = new FormWidget(QStringLiteral("Source text (Plural)"), false);
    head->addWidget(m_pluralSource);
    m_comments = new FormWidget(QStringLiteral("Developer comments"), false);
    m_comments->setObjectName(QStringLiteral("comment/context view"));
    head->addWidget(m_comments);
    m_layout->addStretch(1);
    setWidget(m_content);
    setWhatsThis(QStringLiteral("This whole panel allows you to view and edit the translation of some source text."));
    m_source->setWhatsThis(QStringLiteral("This area shows the source text."));
    m_pluralSource->setWhatsThis(QStringLiteral("This area shows the plural form of the source text."));
    m_comments->setWhatsThis(
        QStringLiteral("This area shows a comment that may guide you, and the context in which the text occurs."));
    m_ncr->setWhatsThis(QStringLiteral(
        "Toggles Numeric Character Reference Mode for displaying the source text and the translations."));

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
        // Each language has a tint of its own when there are two or more, as in Qt Linguist; one is not tinted.
        l.box->setAutoFillBackground(m_data->modelCount() > 1);
        QPalette p = l.box->palette();
        p.setColor(QPalette::Window, languageTint(i));
        l.box->setPalette(p);
        l.box->setToolTip(model->englishLanguageName());
        auto *layout = new QVBoxLayout(l.box);
        layout->setContentsMargins(5, 5, 5, 5);
        layout->setSpacing(6);
        const int forms = std::max(model->formCount(), 1);
        for (int f = 0; f < forms; ++f) {
            auto *w = new FormMultiWidget(!model->isReadOnly(), l.box);
            w->setWhatsThis(
                QStringLiteral("This is where you can enter or modify the translation of the above source text."));
            const auto hook = [this, i, f](FormatTextEdit *e) {
                e->setVisualizeWhitespace(m_visualizeWhitespace);
                applyZoom(e);
                connect(e, &FormatTextEdit::focused, this, [this, i, f, e] { editorFocused(i, f, e); });
                connect(e, &QTextEdit::undoAvailable, this, &MessageEditor::editorChanged);
                connect(e, &QTextEdit::copyAvailable, this, &MessageEditor::editorChanged);
            };
            for (FormatTextEdit *e : w->editors())
                hook(e);
            connect(w, &FormMultiWidget::editorCreated, this, hook);
            connect(w, &FormMultiWidget::variantsEdited, this, [this, i, f, w] {
                if (m_updating || m_context < 0)
                    return;
                m_updating = true;
                // What is typed is kept with its character references decoded, in NCR mode or not.
                QStringList variants = w->variants();
                for (QString &v : variants)
                    v = fromNcr(v);
                m_data->setTranslation(m_context, m_message, i, f, variants.join(QChar(NtLinguist::kVariantSeparator)));
                m_updating = false;
            });
            w->setLengthVariants(m_lengthVariants);
            layout->addWidget(w);
            l.forms.append(w);
        }
        l.comment = new FormWidget(QStringLiteral("Translator comments for %1").arg(model->languageName()),
                                   !model->isReadOnly(), l.box);
        l.comment->setWhatsThis(QStringLiteral(
            "Here you can enter comments for your own use. They have no effect on the translated applications."));
        layout->addWidget(l.comment);
        FormatTextEdit *c = l.comment->editor();
        c->setVisualizeWhitespace(m_visualizeWhitespace);
        applyZoom(c);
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
    // Another message is shown out of NCR mode, as in Qt Linguist.
    {
        const QSignalBlocker blocker(m_ncr);
        m_ncr->setChecked(false);
    }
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
            FormMultiWidget *w = l.forms.at(f);
            w->setVisible(f < shown);
            if (f >= shown)
                continue;
            QString label = QStringLiteral("Translation to %1").arg(model->languageName());
            // The first form is named only once the message has stored forms of its own, as in Qt Linguist.
            if (m->plural && f < names.size() && (f > 0 || m->translations.size() > 1))
                label += QStringLiteral(" (%1)").arg(names.at(f));
            w->label()->setText(label);
            // In NCR mode the characters that are not printable show as references; out of it, the references in
            // the translation show as their characters.
            QStringList variants = m->translations.value(f).split(QChar(NtLinguist::kVariantSeparator));
            for (QString &v : variants)
                v = m_ncr->isChecked() ? toNcr(v) : fromNcr(v);
            w->setVariants(variants);
            w->setReadOnly(readOnly);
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
            FormatTextEdit *e = l.forms.first()->editors().first();
            e->setFocus();
            editorFocused(at, 0, e);
            ensureWidgetVisible(e);
            return;
        }
    }
}

void MessageEditor::setVisualizeWhitespace(bool on) {
    m_visualizeWhitespace = on;
    for (FormWidget *w : {m_source, m_pluralSource, m_comments})
        w->editor()->setVisualizeWhitespace(on);
    for (const Language &l : m_languages) {
        for (FormMultiWidget *w : l.forms)
            for (FormatTextEdit *e : w->editors())
                e->setVisualizeWhitespace(on);
        if (l.comment)
            l.comment->editor()->setVisualizeWhitespace(on);
    }
}

void MessageEditor::setCurrentTranslation(const QString &text) {
    if (m_currentModel < 0 || m_currentForm < 0 || m_currentModel >= m_languages.size())
        return;
    const Language &l = m_languages.at(m_currentModel);
    if (m_currentForm >= l.forms.size())
        return;
    // The variant with the focus, or the first.
    const QList<FormatTextEdit *> &editors = l.forms.at(m_currentForm)->editors();
    FormatTextEdit *e = editors.contains(m_currentEditor.data()) ? m_currentEditor.data() : editors.first();
    e->setPlainText(text); // counts as an edit, and can be undone
}

void MessageEditor::setLengthVariants(bool on) {
    m_lengthVariants = on;
    for (const Language &l : std::as_const(m_languages))
        for (FormMultiWidget *w : l.forms)
            w->setLengthVariants(on);
}

bool MessageEditor::ncrMode() const { return m_ncr->isChecked(); }

void MessageEditor::setNcrMode(bool on) { m_ncr->setChecked(on); }

QString MessageEditor::toNcr(const QString &text) {
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        if (c.isPrint() || c == QLatin1Char('\t') || c == QLatin1Char('\n'))
            out.append(c);
        else
            out += QStringLiteral("&#x%1;").arg(c.unicode(), 0, 16);
    }
    return out;
}

QString MessageEditor::fromNcr(const QString &text) {
    if (!text.contains(QLatin1String("&#")))
        return text;
    static const QRegularExpression reference(QStringLiteral("&#(?:[xX]([0-9A-Fa-f]{1,6})|([0-9]{1,7}));"));
    QString out;
    qsizetype done = 0;
    for (auto it = reference.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        bool ok = false;
        const uint code = m.capturedLength(1) > 0 ? m.captured(1).toUInt(&ok, 16) : m.captured(2).toUInt(&ok, 10);
        if (!ok || code == 0 || code > 0x10ffff)
            continue; // left as it is
        out += text.mid(done, m.capturedStart() - done);
        if (code <= 0xffff) {
            out += QChar(char16_t(code)); // also half of a surrogate pair, as NCR mode writes one
        } else {
            const char32_t c = code;
            out += QString::fromUcs4(&c, 1);
        }
        done = m.capturedEnd();
    }
    out += text.mid(done);
    return out;
}

void MessageEditor::applyZoom(FormatTextEdit *editor) const {
    QFont font = editor->font();
    font.setPointSize(zoomedPointSize());
    editor->setZoomFont(font);
}

void MessageEditor::applyZoomToAll() {
    for (FormWidget *w : {m_source, m_pluralSource, m_comments})
        applyZoom(w->editor());
    for (const Language &l : std::as_const(m_languages)) {
        for (FormMultiWidget *w : l.forms)
            for (FormatTextEdit *e : w->editors())
                applyZoom(e);
        applyZoom(l.comment->editor());
    }
}

void MessageEditor::zoomIn() {
    if (static_cast<int>(m_fontSize * 1.2) <= 32)
        setFontSize(m_fontSize * 1.2);
}

void MessageEditor::zoomOut() {
    if (static_cast<int>(m_fontSize / 1.2) >= 7)
        setFontSize(m_fontSize / 1.2);
}

void MessageEditor::resetZoom() { setFontSize(m_basePointSize); }

void MessageEditor::setFontSize(qreal size) {
    // Stored as a float, like Linguist's setting.
    m_fontSize = static_cast<qreal>(static_cast<float>(std::clamp(size, 7.0, 32.999)));
    applyZoomToAll();
}

FormMultiWidget *MessageEditor::translationForm(int model, int form) const {
    if (model < 0 || model >= m_languages.size() || form < 0 || form >= m_languages.at(model).forms.size())
        return nullptr;
    return m_languages.at(model).forms.at(form);
}

} // namespace NtLinguistApp
