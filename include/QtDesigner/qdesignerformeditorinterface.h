// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>

class QWidget;
class QExtensionManager;

// What a custom widget plugin gets in initialize(): the editor that the widget is made available in.
class QDesignerFormEditorInterface : public QObject {
    Q_OBJECT
public:
    explicit QDesignerFormEditorInterface(QObject *parent = nullptr);
    ~QDesignerFormEditorInterface() override;

    // The main window of the editor.
    QWidget *topLevel() const { return m_topLevel; }
    void setTopLevel(QWidget *topLevel) { m_topLevel = topLevel; }

    // The extension manager: factories registered with it give widget classes a task menu.
    QExtensionManager *extensionManager() const { return m_extensions; }
    void setExtensionManager(QExtensionManager *manager);

private:
    QWidget *m_topLevel = nullptr;
    QExtensionManager *m_extensions = nullptr;
};
