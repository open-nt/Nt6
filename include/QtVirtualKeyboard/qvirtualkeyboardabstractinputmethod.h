// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>
#include <QtVirtualKeyboard/qvirtualkeyboardselectionlistmodel.h>

class QVirtualKeyboardInputContext;

class QVirtualKeyboardAbstractInputMethod : public QObject {
    Q_OBJECT
public:
    explicit QVirtualKeyboardAbstractInputMethod(QObject *parent = nullptr);
    ~QVirtualKeyboardAbstractInputMethod() override;

    QVirtualKeyboardInputContext *inputContext() const;
    QVirtualKeyboardInputEngine *inputEngine() const;

    virtual QList<QVirtualKeyboardInputEngine::InputMode> inputModes(const QString &locale) = 0;
    virtual bool setInputMode(const QString &locale, QVirtualKeyboardInputEngine::InputMode inputMode) = 0;
    virtual bool setTextCase(QVirtualKeyboardInputEngine::TextCase textCase) = 0;

    virtual bool keyEvent(Qt::Key key, const QString &text, Qt::KeyboardModifiers modifiers) = 0;

    virtual QList<QVirtualKeyboardSelectionListModel::Type> selectionLists();
    virtual int selectionListItemCount(QVirtualKeyboardSelectionListModel::Type type);
    virtual QVariant selectionListData(QVirtualKeyboardSelectionListModel::Type type,
                                       QVirtualKeyboardSelectionListModel::Role role, int index);
    virtual void selectionListItemSelected(QVirtualKeyboardSelectionListModel::Type type, int index);
    virtual bool selectionListRemoveItem(QVirtualKeyboardSelectionListModel::Type type, int index);

    virtual QList<QVirtualKeyboardInputEngine::PatternRecognitionMode> patternRecognitionModes() const;
    virtual bool reselect(int cursorPosition, const QVirtualKeyboardInputEngine::ReselectFlags &reselectFlags);
    virtual bool clickPreeditText(int cursorPosition);

    virtual void reset() = 0;
    virtual void update() = 0;

signals:
    /*!
        This signal is emitted when the items of the selection list \a type change.
    */
    void selectionListChanged(QVirtualKeyboardSelectionListModel::Type type) {
        emitSignal(&QVirtualKeyboardAbstractInputMethod::selectionListChanged, type);
    }
    /*!
        This signal is emitted when the item at \a index of the selection list \a type becomes the active one; -1
        is no item.
    */
    void selectionListActiveItemChanged(QVirtualKeyboardSelectionListModel::Type type, int index) {
        emitSignal(&QVirtualKeyboardAbstractInputMethod::selectionListActiveItemChanged, type, index);
    }
    /*!
        This signal is emitted when the selection lists that the input method has change.
    */
    void selectionListsChanged() { emitSignal(&QVirtualKeyboardAbstractInputMethod::selectionListsChanged); }

private:
    friend class QVirtualKeyboardInputEngine;
    QVirtualKeyboardInputEngine *m_engine = nullptr;
};
