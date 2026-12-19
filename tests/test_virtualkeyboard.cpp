// MIT License - see LICENSE
//
// Tests for Nt Virtual Keyboard on the offscreen platform: the Hangul composer, the input context and engine, and the
// keys of the panel, pressed by touch, typing into Nt Widgets.
#include <QtCore>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qinputmethod.h>
#include <QtGui/qscreen.h>
#include <QtGui/qwindow.h>
#include <QtVirtualKeyboard/QVirtualKeyboardAbstractInputMethod>
#include <QtVirtualKeyboard/QVirtualKeyboardInputContext>
#include <QtVirtualKeyboard/QVirtualKeyboardInputEngine>
#include <QtVirtualKeyboard/QVirtualKeyboardSelectionListModel>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qwidget.h>

#include "qpa/qwindowsysteminterface_p.h"
#include "qvirtualkeyboardinputmethods_p.h"
#include "qvirtualkeyboardlayouts_p.h"
#include "qvirtualkeyboardpanel_p.h"
#include "qvirtualkeyboardplatforminputcontext_p.h"
#include "qwindow_p.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using QtVirtualKeyboardPrivate::HangulComposer;
using QtVirtualKeyboardPrivate::KeyKind;
using QtVirtualKeyboardPrivate::Panel;
using QtVirtualKeyboardPrivate::PlatformInputContext;
using Mode = QVirtualKeyboardInputEngine::InputMode;

namespace {

void settle() {
    for (int i = 0; i < 4; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents();
    }
}

void wait(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    settle();
}

// Types the jamo of `jamo` into a new composer, and returns what it committed and what it composes.
QString compose(const QString &jamo) {
    HangulComposer composer;
    QString text;
    for (QChar c : jamo) {
        const HangulComposer::Result result = composer.input(c);
        text += result.commit;
    }
    return text + QLatin1Char('[') + composer.preedit() + QLatin1Char(']');
}

void testComposer() {
    CHECK(compose(QStringLiteral("ㅎㅏㄴㄱㅡㄹ")) == QStringLiteral("한[글]"));
    CHECK(compose(QStringLiteral("ㄱㅗㅏ")) == QStringLiteral("[과]"));
    CHECK(compose(QStringLiteral("ㄷㅏㄹㄱ")) == QStringLiteral("[닭]"));
    CHECK(compose(QStringLiteral("ㄷㅏㄹㄱㅣ")) == QStringLiteral("달[기]"));
    CHECK(compose(QStringLiteral("ㅇㅏㄴㅈㅏ")) == QStringLiteral("안[자]"));
    CHECK(compose(QStringLiteral("ㅂㅏㅂㅇㅡㄹ")) == QStringLiteral("밥[을]"));
    CHECK(compose(QStringLiteral("ㅏㅏ")) == QStringLiteral("ㅏ[ㅏ]"));
    CHECK(compose(QStringLiteral("ㄱㄴ")) == QStringLiteral("ㄱ[ㄴ]"));
    CHECK(compose(QStringLiteral("ㅇㅡㅣ")) == QStringLiteral("[의]"));
    CHECK(compose(QStringLiteral("ㄲㅏㄸ")) == QStringLiteral("까[ㄸ]")); // ㄸ is never a final

    HangulComposer composer;
    for (QChar c : QStringLiteral("ㄱㅗㅏㄴ"))
        composer.input(c);
    CHECK(composer.preedit() == QStringLiteral("관"));
    CHECK(composer.backspace() && composer.preedit() == QStringLiteral("과"));
    CHECK(composer.backspace() && composer.preedit() == QStringLiteral("고"));
    CHECK(composer.backspace() && composer.preedit() == QStringLiteral("ㄱ"));
    CHECK(composer.backspace() && composer.preedit().isEmpty());
    CHECK(!composer.backspace());
}

void testLayouts() {
    using namespace QtVirtualKeyboardPrivate;
    CHECK(language(QStringLiteral("ko")).name == QStringLiteral("ko_KR"));
    CHECK(language(QStringLiteral("ar_EG")).name == QStringLiteral("ar_AR"));
    CHECK(language(QStringLiteral("xx")).name == QStringLiteral("en_US"));
    CHECK(pageForHints(Qt::ImhDigitsOnly) == Page::Digits);
    CHECK(pageForHints(Qt::ImhDialableCharactersOnly) == Page::Dial);
    const Layout korean = layout(Page::Letters, Mode::Hangul, QStringLiteral("ko_KR"), {}, true);
    CHECK(korean.cased && korean.rows.size() == 4);
    bool hasLanguageKey = false;
    for (const QList<Key> &row : korean.rows) {
        for (const Key &key : row)
            hasLanguageKey = hasLanguageKey || key.kind == KeyKind::Language;
    }
    CHECK(hasLanguageKey);
    const Layout arabic = layout(Page::Letters, Mode::Arabic, QStringLiteral("ar_AR"), {}, false);
    CHECK(!arabic.cased && arabic.units() > 9);
}

// A touch of the panel at `at` (in its coordinates), as a finger that goes down and, unless `hold`, up again.
void touch(Panel *panel, QPointF at, QEventPoint::State state, int id = 1) {
    const QPointF global = at + panel->geometry().topLeft();
    QWindowSystemInterface::handleTouchEvent(panel, {QEventPoint(id, state, at, global)});
    settle();
}

void tap(Panel *panel, const QRectF &key) {
    CHECK(key.isValid());
    touch(panel, key.center(), QEventPoint::Pressed);
    touch(panel, key.center(), QEventPoint::Released);
}

void testKeyboard() {
    auto *platform = static_cast<PlatformInputContext *>(QtPrivate::GuiAccess::inputContext());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    QVirtualKeyboardInputContext *context = QVirtualKeyboardInputContext::instance();
    CHECK(context == platform->context());
    QVirtualKeyboardInputEngine *engine = context->inputEngine();
    CHECK(engine->inputMode() == Mode::Latin);
    CHECK(QGuiApplication::inputMethod()->locale().name() == QStringLiteral("en_US"));

    const QRect screen = QGuiApplication::primaryScreen()->geometry();
    QWidget window;
    auto *layout = new QVBoxLayout(&window);
    auto *spacer = new QWidget;
    spacer->setMinimumHeight(40);
    auto *name = new QLineEdit;
    auto *digits = new QLineEdit;
    digits->setInputMethodHints(Qt::ImhDigitsOnly);
    auto *notes = new QPlainTextEdit;
    layout->addWidget(spacer, 1);
    layout->addWidget(notes);
    layout->addWidget(digits);
    layout->addWidget(name);
    window.setGeometry(screen);
    window.show();
    settle();
    // As on main: the first field of the window takes the focus, and with it the keys show.
    CHECK(QGuiApplication::inputMethod()->isVisible());

    // The panel shows for a field that takes text, at the bottom of the screen, without taking the focus.
    name->setFocus();
    settle();
    Panel *panel = platform->panel();
    CHECK(panel && panel->isVisible());
    if (!panel)
        return;
    CHECK(QGuiApplication::inputMethod()->isVisible());
    const QRectF keys = QGuiApplication::inputMethod()->keyboardRectangle();
    CHECK(keys.isValid() && qRound(keys.bottom()) == screen.y() + screen.height() && keys.width() == screen.width());
    CHECK(QGuiApplication::focusWindow() == window.windowHandle());
    CHECK(context->inputItem() == name);

    // The window is shorter, with the field above the keys.
    const QRect fitted = window.windowHandle()->geometry();
    CHECK(fitted.bottom() < panel->geometry().top());
    CHECK(name->mapTo(&window, QPoint(0, name->height())).y() + fitted.top() <= panel->geometry().top());

    // A sentence starts with a capital; shift goes after a letter.
    CHECK(context->isShiftActive() && context->isUppercase());
    tap(panel, panel->keyRect(QStringLiteral("h")));
    CHECK(name->text() == QStringLiteral("H"));
    CHECK(!context->isShiftActive());
    tap(panel, panel->keyRect(QStringLiteral("i")));
    tap(panel, panel->keyRect(KeyKind::Space));
    CHECK(name->text() == QStringLiteral("Hi "));
    tap(panel, panel->keyRect(KeyKind::Backspace));
    CHECK(name->text() == QStringLiteral("Hi"));

    // Shift twice is caps lock, until shift again.
    tap(panel, panel->keyRect(KeyKind::Shift));
    CHECK(context->isShiftActive() && !context->isCapsLockActive());
    tap(panel, panel->keyRect(KeyKind::Shift));
    CHECK(context->isCapsLockActive());
    tap(panel, panel->keyRect(QStringLiteral("a")));
    tap(panel, panel->keyRect(QStringLiteral("b")));
    CHECK(name->text() == QStringLiteral("HiAB"));
    CHECK(context->isCapsLockActive());
    tap(panel, panel->keyRect(KeyKind::Shift));
    CHECK(!context->isCapsLockActive() && !context->isShiftActive());

    // Holding a key down offers its alternatives; the finger picks one.
    const QRectF e = panel->keyRect(QStringLiteral("e"));
    touch(panel, e.center(), QEventPoint::Pressed);
    wait(650);
    touch(panel, e.center() + QPointF(e.width() + 4, 0), QEventPoint::Updated);
    touch(panel, e.center() + QPointF(e.width() + 4, 0), QEventPoint::Released);
    CHECK(name->text().size() == 5 && name->text().back() != QLatin1Char('e') &&
          name->text().back().toLower().decompositionTag() != QChar::NoDecomposition);

    // Backspace held down repeats.
    const QRectF back = panel->keyRect(KeyKind::Backspace);
    touch(panel, back.center(), QEventPoint::Pressed);
    wait(800);
    touch(panel, back.center(), QEventPoint::Released);
    CHECK(name->text().size() < 4);
    name->clear();
    settle();

    // A field of digits gets the digits, and nothing else to type.
    digits->setFocus();
    settle();
    CHECK(engine->inputMode() == Mode::Numeric);
    CHECK(panel->keyRect(QStringLiteral("5")).isValid() && !panel->keyRect(QStringLiteral("q")).isValid());
    tap(panel, panel->keyRect(QStringLiteral("4")));
    tap(panel, panel->keyRect(QStringLiteral("2")));
    CHECK(digits->text() == QStringLiteral("42"));

    // Korean: the jamo compose syllables in the field until a key that is not a jamo.
    name->setFocus();
    settle();
    context->setActiveLocales({QStringLiteral("en_US"), QStringLiteral("ko_KR"), QStringLiteral("ar")});
    CHECK(context->activeLocales().size() == 3);
    tap(panel, panel->keyRect(KeyKind::Language));
    CHECK(context->locale() == QStringLiteral("ko_KR") && engine->inputMode() == Mode::Hangul);
    CHECK(QGuiApplication::inputMethod()->locale().language() == QLocale::Korean);
    for (const QString &jamo : {QStringLiteral("ㅎ"), QStringLiteral("ㅏ"), QStringLiteral("ㄴ"), QStringLiteral("ㄱ"),
                                QStringLiteral("ㅡ"), QStringLiteral("ㄹ")})
        tap(panel, panel->keyRect(jamo));
    CHECK(context->preeditText() == QStringLiteral("글"));
    CHECK(name->text() == QStringLiteral("한"));
    tap(panel, panel->keyRect(KeyKind::Backspace));
    CHECK(context->preeditText() == QStringLiteral("그"));
    tap(panel, panel->keyRect(QStringLiteral("ㄹ")));
    tap(panel, panel->keyRect(KeyKind::Space));
    CHECK(context->preeditText().isEmpty());
    CHECK(name->text() == QStringLiteral("한글 "));
    // Shift gives the double consonants, once.
    tap(panel, panel->keyRect(KeyKind::Shift));
    tap(panel, panel->keyRect(QStringLiteral("ㅃ")));
    tap(panel, panel->keyRect(QStringLiteral("ㅏ")));
    CHECK(context->preeditText() == QStringLiteral("빠"));
    // The focus moving away commits what is composed.
    digits->setFocus();
    settle();
    CHECK(name->text() == QStringLiteral("한글 빠"));
    CHECK(context->preeditText().isEmpty());

    // Arabic is typed from right to left; the mode key gives Latin letters and back.
    name->setFocus();
    settle();
    tap(panel, panel->keyRect(KeyKind::Language));
    CHECK(context->locale() == QStringLiteral("ar_AR") && engine->inputMode() == Mode::Arabic);
    CHECK(QGuiApplication::inputMethod()->inputDirection() == Qt::RightToLeft);
    name->clear();
    tap(panel, panel->keyRect(QStringLiteral("ب")));
    tap(panel, panel->keyRect(QStringLiteral("ي")));
    tap(panel, panel->keyRect(QStringLiteral("ت")));
    CHECK(name->text() == QStringLiteral("بيت"));
    tap(panel, panel->keyRect(KeyKind::Mode));
    CHECK(engine->inputMode() == Mode::Latin && QGuiApplication::inputMethod()->inputDirection() == Qt::LeftToRight);
    tap(panel, panel->keyRect(KeyKind::Mode));
    CHECK(engine->inputMode() == Mode::Arabic);
    tap(panel, panel->keyRect(KeyKind::Language));
    CHECK(context->locale() == QStringLiteral("en_US"));

    // A text editor takes the enter key as a new line, and the keys stay.
    notes->setFocus();
    settle();
    CHECK(panel->isVisible());
    tap(panel, panel->keyRect(QStringLiteral("o")));
    tap(panel, panel->keyRect(KeyKind::Enter));
    tap(panel, panel->keyRect(QStringLiteral("k")));
    CHECK(notes->toPlainText() == QStringLiteral("O\nK"));
    CHECK(panel->isVisible());

    // Enter in a line edit is done with the keys; the window gets its height back.
    name->setFocus();
    settle();
    int returns = 0;
    QObject::connect(name, &QLineEdit::returnPressed, name, [&returns] { ++returns; });
    tap(panel, panel->keyRect(KeyKind::Enter));
    CHECK(returns == 1);
    CHECK(!panel->isVisible() && !QGuiApplication::inputMethod()->isVisible());
    CHECK(window.windowHandle()->geometry() == screen);

    // The hide key hides them too.
    digits->setFocus();
    settle();
    name->setFocus();
    settle();
    CHECK(panel->isVisible());
    tap(panel, panel->keyRect(KeyKind::Hide));
    CHECK(!panel->isVisible());
    CHECK(window.windowHandle()->geometry() == screen);
}

// An input method of the application's own takes the keys instead.
class ShoutingInputMethod : public QVirtualKeyboardAbstractInputMethod {
public:
    QList<QVirtualKeyboardInputEngine::InputMode> inputModes(const QString &) override { return {Mode::Latin}; }
    bool setInputMode(const QString &, QVirtualKeyboardInputEngine::InputMode) override { return true; }
    bool setTextCase(QVirtualKeyboardInputEngine::TextCase) override { return true; }
    bool keyEvent(Qt::Key, const QString &text, Qt::KeyboardModifiers) override {
        if (text.isEmpty() || !text.front().isPrint())
            return false;
        inputContext()->setPreeditText(inputContext()->preeditText() + text.toUpper());
        return true;
    }
    QList<QVirtualKeyboardSelectionListModel::Type> selectionLists() override {
        return {QVirtualKeyboardSelectionListModel::Type::WordCandidateList};
    }
    int selectionListItemCount(QVirtualKeyboardSelectionListModel::Type) override {
        return static_cast<int>(words.size());
    }
    QVariant selectionListData(QVirtualKeyboardSelectionListModel::Type, QVirtualKeyboardSelectionListModel::Role role,
                               int index) override {
        return role == QVirtualKeyboardSelectionListModel::Role::Display ? QVariant(words.value(index)) : QVariant();
    }
    void selectionListItemSelected(QVirtualKeyboardSelectionListModel::Type, int index) override {
        inputContext()->commit(words.value(index));
    }
    void reset() override {}
    void update() override {}
    void offer(const QStringList &list) {
        words = list;
        emit selectionListChanged(QVirtualKeyboardSelectionListModel::Type::WordCandidateList);
    }
    QStringList words;
};

void testCustomInputMethod() {
    QVirtualKeyboardInputContext *context = QVirtualKeyboardInputContext::instance();
    if (!context)
        return;
    QVirtualKeyboardInputEngine *engine = context->inputEngine();
    QLineEdit edit;
    edit.show();
    edit.setFocus();
    settle();
    ShoutingInputMethod method;
    engine->setInputMethod(&method);
    CHECK(engine->inputMethod() == &method && method.inputEngine() == engine);
    CHECK(engine->virtualKeyClick(Qt::Key_A, QStringLiteral("a"), Qt::NoModifier));
    CHECK(context->preeditText() == QStringLiteral("A"));
    // A key that the input method leaves alone goes to the field as a key.
    context->commit();
    engine->virtualKeyClick(Qt::Key_Backspace, QString(), Qt::NoModifier);
    CHECK(edit.text().isEmpty());
    QVirtualKeyboardSelectionListModel *model = engine->wordCandidateListModel();
    method.offer({QStringLiteral("one"), QStringLiteral("two")});
    CHECK(model->count() == 2 && engine->wordCandidateListVisibleHint());
    CHECK(model->dataAt(1).toString() == QStringLiteral("two"));
    model->selectItem(1);
    CHECK(edit.text() == QStringLiteral("two"));
    engine->setInputMethod(nullptr);
    CHECK(model->count() == 0 && !engine->wordCandidateListVisibleHint());
    CHECK(engine->inputMethod() != &method);
}

// As on a touch screen: a button has the focus, a tap on a field gives it the focus and shows the keys, and taps on
// the keys type into it.
void testTapToFocus() {
    auto *platform = static_cast<PlatformInputContext *>(QtPrivate::GuiAccess::inputContext());
    QWidget window;
    auto *layout = new QVBoxLayout(&window);
    auto *button = new QPushButton(QStringLiteral("Press"));
    auto *field = new QLineEdit;
    layout->addWidget(button);
    layout->addStretch();
    layout->addWidget(field);
    window.setGeometry(QGuiApplication::primaryScreen()->geometry());
    window.show();
    settle();
    button->setFocus();
    settle();
    QWindow *handle = window.windowHandle();
    const QPointF at = QPointF(field->mapTo(&window, field->rect().center()));
    const QPointF global = at + QPointF(handle->geometry().topLeft());
    QWindowSystemInterface::handleTouchEvent(handle, {QEventPoint(7, QEventPoint::Pressed, at, global)});
    settle();
    QWindowSystemInterface::handleTouchEvent(handle, {QEventPoint(7, QEventPoint::Released, at, global)});
    settle();
    CHECK(field->hasFocus());
    Panel *panel = platform->panel();
    CHECK(panel && panel->isVisible());
    if (!panel)
        return;
    tap(panel, panel->keyRect(QStringLiteral("h")));
    tap(panel, panel->keyRect(QStringLiteral("i")));
    tap(panel, panel->keyRect(KeyKind::Space));
    tap(panel, panel->keyRect(KeyKind::Backspace));
    CHECK(field->text() == QStringLiteral("Hi"));
}

} // namespace

int main(int argc, char **argv) {
    qputenv("QT_IM_MODULE", "qtvirtualkeyboard");
    qputenv("NT_VIRTUALKEYBOARD_LOCALES", "en_US");
    QApplication app(argc, argv);
    testComposer();
    testLayouts();
    testKeyboard();
    testTapToFocus();
    testCustomInputMethod();
    if (g_failures == 0)
        std::printf("All Nt Virtual Keyboard tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
