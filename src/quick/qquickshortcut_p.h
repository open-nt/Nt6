// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtGui/qkeysequence.h>
#include <QtQml/qqmlparserstatus.h>

class QShortcut;
class QQuickItem;
class QWindow;

// StandardKey: the standard key sequences of QKeySequence, by name, for Shortcut.sequence.
class QQuickStandardKey : public QObject {
    Q_OBJECT

public:
    enum StandardKey {
        UnknownKey = QKeySequence::UnknownKey,
        HelpContents = QKeySequence::HelpContents,
        Open = QKeySequence::Open,
        Close = QKeySequence::Close,
        Save = QKeySequence::Save,
        New = QKeySequence::New,
        Delete = QKeySequence::Delete,
        Cut = QKeySequence::Cut,
        Copy = QKeySequence::Copy,
        Paste = QKeySequence::Paste,
        Undo = QKeySequence::Undo,
        Redo = QKeySequence::Redo,
        Back = QKeySequence::Back,
        Forward = QKeySequence::Forward,
        Refresh = QKeySequence::Refresh,
        ZoomIn = QKeySequence::ZoomIn,
        ZoomOut = QKeySequence::ZoomOut,
        Print = QKeySequence::Print,
        Find = QKeySequence::Find,
        FindNext = QKeySequence::FindNext,
        FindPrevious = QKeySequence::FindPrevious,
        Replace = QKeySequence::Replace,
        SelectAll = QKeySequence::SelectAll,
        Quit = QKeySequence::Quit,
        SaveAs = QKeySequence::SaveAs,
        Cancel = QKeySequence::Cancel,
        FullScreen = QKeySequence::FullScreen,
        NextChild = QKeySequence::NextChild,
        PreviousChild = QKeySequence::PreviousChild,
        Preferences = QKeySequence::Preferences,
        Bold = QKeySequence::Bold,
        Italic = QKeySequence::Italic,
        Underline = QKeySequence::Underline,
        MoveToNextWord = QKeySequence::MoveToNextWord,
        MoveToPreviousWord = QKeySequence::MoveToPreviousWord,
        MoveToStartOfLine = QKeySequence::MoveToStartOfLine,
        MoveToEndOfLine = QKeySequence::MoveToEndOfLine,
        MoveToStartOfDocument = QKeySequence::MoveToStartOfDocument,
        MoveToEndOfDocument = QKeySequence::MoveToEndOfDocument,
        SelectNextWord = QKeySequence::SelectNextWord,
        SelectPreviousWord = QKeySequence::SelectPreviousWord,
        DeleteStartOfWord = QKeySequence::DeleteStartOfWord,
        DeleteEndOfWord = QKeySequence::DeleteEndOfWord,
        InsertParagraphSeparator = QKeySequence::InsertParagraphSeparator,
        InsertLineSeparator = QKeySequence::InsertLineSeparator,
        AddTab = QKeySequence::AddTab,
        Deselect = QKeySequence::Deselect,
        DeleteCompleteLine = QKeySequence::DeleteCompleteLine,
        Backspace = QKeySequence::Backspace
    };
    Q_ENUM(StandardKey)

    explicit QQuickStandardKey(QObject *parent = nullptr) : QObject(parent) {}
};

// Shortcut: emits activated when its key sequence is pressed in its window, or anywhere in the application.
class QQuickShortcut : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QVariant sequence READ sequence WRITE setSequence NOTIFY sequenceChanged)
    Q_PROPERTY(QVariantList sequences READ sequences WRITE setSequences NOTIFY sequencesChanged)
    Q_PROPERTY(QString nativeText READ nativeText NOTIFY sequenceChanged)
    Q_PROPERTY(QString portableText READ portableText NOTIFY sequenceChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool autoRepeat READ autoRepeat WRITE setAutoRepeat NOTIFY autoRepeatChanged)
    Q_PROPERTY(Qt::ShortcutContext context READ context WRITE setContext NOTIFY contextChanged)

public:
    explicit QQuickShortcut(QObject *parent = nullptr);
    ~QQuickShortcut() override;

    QVariant sequence() const { return m_sequence; }
    void setSequence(const QVariant &sequence);
    QVariantList sequences() const { return m_sequences; }
    void setSequences(const QVariantList &sequences);
    QString nativeText() const;
    QString portableText() const;
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool autoRepeat() const { return m_autoRepeat; }
    void setAutoRepeat(bool autoRepeat);
    Qt::ShortcutContext context() const { return m_context; }
    void setContext(Qt::ShortcutContext context);

    void classBegin() override {}
    void componentComplete() override;

    // The key sequences that a value of sequence or sequences stands for: a string such as "Ctrl+S", a StandardKey
    // or a QKeySequence.
    static QList<QKeySequence> keySequences(const QVariant &value);

signals:
    void sequenceChanged() { emitSignal(&QQuickShortcut::sequenceChanged); }
    void sequencesChanged() { emitSignal(&QQuickShortcut::sequencesChanged); }
    void enabledChanged() { emitSignal(&QQuickShortcut::enabledChanged); }
    void autoRepeatChanged() { emitSignal(&QQuickShortcut::autoRepeatChanged); }
    void contextChanged() { emitSignal(&QQuickShortcut::contextChanged); }
    void activated() { emitSignal(&QQuickShortcut::activated); }
    void activatedAmbiguously() { emitSignal(&QQuickShortcut::activatedAmbiguously); }

private:
    // Finds the window of the item the shortcut is in, and puts the shortcut there.
    void updateWindow();
    // Gives the shortcut its keys, its state and its context.
    void updateShortcut();

    QVariant m_sequence;
    QVariantList m_sequences;
    QPointer<QShortcut> m_shortcut;
    QPointer<QQuickItem> m_item;
    QPointer<QWindow> m_window;
    QMetaObject::Connection m_windowConnection;
    Qt::ShortcutContext m_context = Qt::WindowShortcut;
    bool m_enabled = true;
    bool m_autoRepeat = true;
    bool m_complete = false;
};
