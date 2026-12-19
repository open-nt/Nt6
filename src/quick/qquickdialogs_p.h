// MIT License - see LICENSE
#pragma once

// The dialogs of QtQuick.Dialogs: MessageDialog, ColorDialog, FontDialog, FileDialog and FolderDialog. Each is a
// plain object that, when opened, makes its user interface from an embedded QML document
// (qrc:/nt/quickdialogs/<Name>Impl.qml), a Dialog of Nt Quick Controls shown in the overlay of the window it
// belongs to. The document reads and writes the dialog through its "dialog" property.

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qwindow.h>
#include <QtQml/qqmlparserstatus.h>

class QQuickItem;

// The base of the dialogs: title, visibility, result, open(), accept() and reject().
class QQuickAbstractDialog : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QWindow *parentWindow READ parentWindow WRITE setParentWindow NOTIFY parentWindowChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(int flags READ flags WRITE setFlags NOTIFY flagsChanged)
    Q_PROPERTY(int modality READ modality WRITE setModality NOTIFY modalityChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(int result READ result WRITE setResult NOTIFY resultChanged)

public:
    enum StandardCode { Rejected, Accepted };
    Q_ENUM(StandardCode)

    explicit QQuickAbstractDialog(QObject *parent = nullptr);
    ~QQuickAbstractDialog() override;

    QWindow *parentWindow() const { return m_parentWindow; }
    void setParentWindow(QWindow *window);
    QString title() const { return m_title; }
    void setTitle(const QString &title);
    int flags() const { return m_flags; }
    void setFlags(int flags);
    int modality() const { return m_modality; }
    void setModality(int modality);
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    int result() const { return m_result; }
    void setResult(int result);

    // The user interface while the dialog has one, for tests.
    QObject *implementation() const { return m_impl; }

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void open();
    Q_INVOKABLE void close();
    Q_INVOKABLE virtual void accept();
    Q_INVOKABLE virtual void reject();
    Q_INVOKABLE virtual void done(int result);

signals:
    void parentWindowChanged() { emitSignal(&QQuickAbstractDialog::parentWindowChanged); }
    void titleChanged() { emitSignal(&QQuickAbstractDialog::titleChanged); }
    void flagsChanged() { emitSignal(&QQuickAbstractDialog::flagsChanged); }
    void modalityChanged() { emitSignal(&QQuickAbstractDialog::modalityChanged); }
    void visibleChanged() { emitSignal(&QQuickAbstractDialog::visibleChanged); }
    void resultChanged() { emitSignal(&QQuickAbstractDialog::resultChanged); }
    void accepted() { emitSignal(&QQuickAbstractDialog::accepted); }
    void rejected() { emitSignal(&QQuickAbstractDialog::rejected); }

protected:
    // The name of the embedded document, without "Impl.qml".
    virtual QString implementationName() const = 0;
    // Called before the user interface shows, to copy the dialog's state into its working state.
    virtual void aboutToShow() {}

private:
    QQuickItem *resolveParentItem() const;
    bool ensureImplementation();
    void hideImplementation();

    QPointer<QWindow> m_parentWindow;
    QPointer<QObject> m_impl;
    QString m_title;
    int m_flags = 0;
    int m_modality = 1; // Qt::WindowModal
    bool m_visible = false;
    bool m_complete = false;
    bool m_pendingOpen = false;
    bool m_closing = false;
    int m_result = Rejected;
};

// MessageDialog: a text, an informative text, details and a set of standard buttons.
class QQuickMessageDialog : public QQuickAbstractDialog {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QString informativeText READ informativeText WRITE setInformativeText NOTIFY informativeTextChanged)
    Q_PROPERTY(QString detailedText READ detailedText WRITE setDetailedText NOTIFY detailedTextChanged)
    Q_PROPERTY(int buttons READ buttons WRITE setButtons NOTIFY buttonsChanged)

public:
    enum StandardButton {
        NoButton = 0x00000000,
        Ok = 0x00000400,
        Save = 0x00000800,
        SaveAll = 0x00001000,
        Open = 0x00002000,
        Yes = 0x00004000,
        YesToAll = 0x00008000,
        No = 0x00010000,
        NoToAll = 0x00020000,
        Abort = 0x00040000,
        Retry = 0x00080000,
        Ignore = 0x00100000,
        Close = 0x00200000,
        Cancel = 0x00400000,
        Discard = 0x00800000,
        Help = 0x01000000,
        Apply = 0x02000000,
        Reset = 0x04000000,
        RestoreDefaults = 0x08000000
    };
    Q_ENUM(StandardButton)
    enum ButtonRole {
        InvalidRole = -1,
        AcceptRole,
        RejectRole,
        DestructiveRole,
        ActionRole,
        HelpRole,
        YesRole,
        NoRole,
        ResetRole,
        ApplyRole
    };
    Q_ENUM(ButtonRole)

    explicit QQuickMessageDialog(QObject *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    QString informativeText() const { return m_informativeText; }
    void setInformativeText(const QString &text);
    QString detailedText() const { return m_detailedText; }
    void setDetailedText(const QString &text);
    int buttons() const { return m_buttons; }
    void setButtons(int buttons);

    // The role of the standard \a button.
    static int roleOf(int button);

    // Called by the user interface when \a button of \a box is clicked.
    Q_INVOKABLE void ntButtonClicked(QObject *box, QObject *button);
    // Clicks the standard \a button, as the user interface does.
    Q_INVOKABLE void ntClickStandardButton(int button);

signals:
    void textChanged() { emitSignal(&QQuickMessageDialog::textChanged); }
    void informativeTextChanged() { emitSignal(&QQuickMessageDialog::informativeTextChanged); }
    void detailedTextChanged() { emitSignal(&QQuickMessageDialog::detailedTextChanged); }
    void buttonsChanged() { emitSignal(&QQuickMessageDialog::buttonsChanged); }
    void buttonClicked(int button, int role) { emitSignal(&QQuickMessageDialog::buttonClicked, button, role); }

protected:
    QString implementationName() const override { return QStringLiteral("MessageDialog"); }

private:
    QString m_text;
    QString m_informativeText;
    QString m_detailedText;
    int m_buttons = Ok;
};

// ColorDialog: picks a colour by hue, saturation, value and alpha, or as text.
class QQuickColorDialog : public QQuickAbstractDialog {
    Q_OBJECT
    Q_PROPERTY(QColor selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)
    Q_PROPERTY(QColor ntCurrent READ current WRITE setCurrent NOTIFY currentChanged)

public:
    enum ColorDialogOption {
        ShowAlphaChannel = 0x1,
        NoButtons = 0x2,
        DontUseNativeDialog = 0x4,
        NoEyeDropperButton = 0x8
    };
    Q_ENUM(ColorDialogOption)

    explicit QQuickColorDialog(QObject *parent = nullptr);

    QColor selectedColor() const { return m_selected; }
    void setSelectedColor(const QColor &color);
    int options() const { return m_options; }
    void setOptions(int options);
    QColor current() const { return m_current; }
    void setCurrent(const QColor &color);

    // The hue (0 to 1, or -1 for a grey), saturation, value and alpha of the colour being edited.
    Q_INVOKABLE qreal ntHue() const;
    Q_INVOKABLE qreal ntSaturation() const;
    Q_INVOKABLE qreal ntValue() const;
    Q_INVOKABLE qreal ntAlpha() const;
    // Sets the colour being edited from hue, saturation, value and alpha, each 0 to 1.
    Q_INVOKABLE void ntSetHsva(qreal h, qreal s, qreal v, qreal a);
    // Sets the colour being edited from \a text ("#rrggbb", "#aarrggbb" or a colour name); false if it is not one.
    Q_INVOKABLE bool ntSetText(const QString &text);
    // The colour being edited as "#rrggbb", or "#aarrggbb" with the alpha channel shown.
    Q_INVOKABLE QString ntText() const;

    void accept() override;

signals:
    void selectedColorChanged() { emitSignal(&QQuickColorDialog::selectedColorChanged); }
    void optionsChanged() { emitSignal(&QQuickColorDialog::optionsChanged); }
    void currentChanged() { emitSignal(&QQuickColorDialog::currentChanged); }

protected:
    QString implementationName() const override { return QStringLiteral("ColorDialog"); }
    void aboutToShow() override { setCurrent(m_selected); }

private:
    QColor m_selected = QColor(Qt::white);
    QColor m_current = QColor(Qt::white);
    int m_options = 0;
};

// FontDialog: picks a family, a style and a size.
class QQuickFontDialog : public QQuickAbstractDialog {
    Q_OBJECT
    Q_PROPERTY(QFont selectedFont READ selectedFont WRITE setSelectedFont NOTIFY selectedFontChanged)
    Q_PROPERTY(QFont currentFont READ currentFont WRITE setCurrentFont NOTIFY currentFontChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)
    Q_PROPERTY(QStringList ntFamilies READ families CONSTANT)

public:
    enum FontDialogOption {
        NoButtons = 0x1,
        DontUseNativeDialog = 0x2,
        ScalableFonts = 0x4,
        NonScalableFonts = 0x8,
        MonospacedFonts = 0x10,
        ProportionalFonts = 0x20
    };
    Q_ENUM(FontDialogOption)

    explicit QQuickFontDialog(QObject *parent = nullptr);

    QFont selectedFont() const { return m_selected; }
    void setSelectedFont(const QFont &font);
    QFont currentFont() const { return m_current; }
    void setCurrentFont(const QFont &font);
    int options() const { return m_options; }
    void setOptions(int options);
    QStringList families() const;

    // The parts of the font being edited.
    Q_INVOKABLE QString ntFamily() const { return m_current.family(); }
    Q_INVOKABLE int ntPointSize() const;
    Q_INVOKABLE bool ntBold() const { return m_current.bold(); }
    Q_INVOKABLE bool ntItalic() const { return m_current.italic(); }
    // Sets the font being edited.
    Q_INVOKABLE void ntSetFont(const QString &family, int pointSize, bool bold, bool italic);

    void accept() override;

signals:
    void selectedFontChanged() { emitSignal(&QQuickFontDialog::selectedFontChanged); }
    void currentFontChanged() { emitSignal(&QQuickFontDialog::currentFontChanged); }
    void optionsChanged() { emitSignal(&QQuickFontDialog::optionsChanged); }

protected:
    QString implementationName() const override { return QStringLiteral("FontDialog"); }
    void aboutToShow() override { setCurrentFont(m_selected); }

private:
    QFont m_selected;
    QFont m_current;
    int m_options = 0;
};

// The folder browsing that FileDialog and FolderDialog share.
class QQuickFolderBrowsingDialog : public QQuickAbstractDialog {
    Q_OBJECT
    Q_PROPERTY(QUrl currentFolder READ currentFolder WRITE setCurrentFolder NOTIFY currentFolderChanged)

public:
    explicit QQuickFolderBrowsingDialog(QObject *parent = nullptr);

    QUrl currentFolder() const { return m_folder; }
    void setCurrentFolder(const QUrl &folder);

    // The entries of the current folder, folders first, each a map of "name", "url" and "folder"; with
    // \a foldersOnly only the folders. \a patterns are wildcard patterns that the files must match.
    Q_INVOKABLE QVariantList ntEntries(bool foldersOnly, const QStringList &patterns = {}) const;
    // Goes into the folder at \a url, or up to the parent of the current folder.
    Q_INVOKABLE void ntEnter(const QUrl &url);
    Q_INVOKABLE void ntUp();
    // The current folder as a local path.
    Q_INVOKABLE QString ntFolderPath() const;
    // Goes to the folder at the local \a path; false if there is none.
    Q_INVOKABLE bool ntSetFolderPath(const QString &path);

signals:
    void currentFolderChanged() { emitSignal(&QQuickFolderBrowsingDialog::currentFolderChanged); }

private:
    QUrl m_folder;
};

// FileDialog: opens one or more files, or chooses a file to save.
class QQuickFileDialog : public QQuickFolderBrowsingDialog {
    Q_OBJECT
    Q_PROPERTY(int fileMode READ fileMode WRITE setFileMode NOTIFY fileModeChanged)
    Q_PROPERTY(QUrl selectedFile READ selectedFile WRITE setSelectedFile NOTIFY selectedFileChanged)
    Q_PROPERTY(QList<QUrl> selectedFiles READ selectedFiles NOTIFY selectedFilesChanged)
    Q_PROPERTY(QUrl currentFile READ currentFile WRITE setCurrentFile NOTIFY currentFileChanged)
    Q_PROPERTY(QStringList nameFilters READ nameFilters WRITE setNameFilters NOTIFY nameFiltersChanged)
    Q_PROPERTY(int ntFilterIndex READ filterIndex WRITE setFilterIndex NOTIFY filterIndexChanged)
    Q_PROPERTY(QString defaultSuffix READ defaultSuffix WRITE setDefaultSuffix NOTIFY defaultSuffixChanged)
    Q_PROPERTY(QString acceptLabel READ acceptLabel WRITE setAcceptLabel NOTIFY acceptLabelChanged)
    Q_PROPERTY(QString rejectLabel READ rejectLabel WRITE setRejectLabel NOTIFY rejectLabelChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)

public:
    enum FileMode { OpenFile, OpenFiles, SaveFile };
    Q_ENUM(FileMode)
    enum FileDialogOption {
        DontResolveSymlinks = 0x2,
        DontConfirmOverwrite = 0x4,
        DontUseNativeDialog = 0x10,
        ReadOnly = 0x20,
        HideNameFilterDetails = 0x40
    };
    Q_ENUM(FileDialogOption)

    explicit QQuickFileDialog(QObject *parent = nullptr);

    int fileMode() const { return m_fileMode; }
    void setFileMode(int mode);
    QUrl selectedFile() const { return m_selectedFiles.value(0); }
    void setSelectedFile(const QUrl &file);
    QList<QUrl> selectedFiles() const { return m_selectedFiles; }
    QUrl currentFile() const { return m_currentFiles.value(0); }
    void setCurrentFile(const QUrl &file);
    QStringList nameFilters() const { return m_nameFilters; }
    void setNameFilters(const QStringList &filters);
    int filterIndex() const { return m_filterIndex; }
    void setFilterIndex(int index);
    QString defaultSuffix() const { return m_defaultSuffix; }
    void setDefaultSuffix(const QString &suffix);
    QString acceptLabel() const { return m_acceptLabel; }
    void setAcceptLabel(const QString &label);
    QString rejectLabel() const { return m_rejectLabel; }
    void setRejectLabel(const QString &label);
    int options() const { return m_options; }
    void setOptions(int options);

    // The wildcard patterns of the name filter at \a index: "Images (*.png *.jpg)" gives "*.png" and "*.jpg".
    Q_INVOKABLE QStringList ntPatterns(int index) const;
    // The files being chosen, as names in the current folder.
    Q_INVOKABLE QStringList ntCurrentNames() const;
    // Sets the files being chosen from their \a names in the current folder.
    Q_INVOKABLE void ntSetCurrentNames(const QStringList &names);

    void accept() override;

signals:
    void fileModeChanged() { emitSignal(&QQuickFileDialog::fileModeChanged); }
    void selectedFileChanged() { emitSignal(&QQuickFileDialog::selectedFileChanged); }
    void selectedFilesChanged() { emitSignal(&QQuickFileDialog::selectedFilesChanged); }
    void currentFileChanged() { emitSignal(&QQuickFileDialog::currentFileChanged); }
    void nameFiltersChanged() { emitSignal(&QQuickFileDialog::nameFiltersChanged); }
    void filterIndexChanged() { emitSignal(&QQuickFileDialog::filterIndexChanged); }
    void defaultSuffixChanged() { emitSignal(&QQuickFileDialog::defaultSuffixChanged); }
    void acceptLabelChanged() { emitSignal(&QQuickFileDialog::acceptLabelChanged); }
    void rejectLabelChanged() { emitSignal(&QQuickFileDialog::rejectLabelChanged); }
    void optionsChanged() { emitSignal(&QQuickFileDialog::optionsChanged); }

protected:
    QString implementationName() const override { return QStringLiteral("FileDialog"); }
    void aboutToShow() override;

private:
    int m_fileMode = OpenFile;
    QList<QUrl> m_selectedFiles;
    QList<QUrl> m_currentFiles;
    QStringList m_nameFilters;
    int m_filterIndex = 0;
    QString m_defaultSuffix;
    QString m_acceptLabel;
    QString m_rejectLabel;
    int m_options = 0;
};

// FolderDialog: chooses a folder.
class QQuickFolderDialog : public QQuickFolderBrowsingDialog {
    Q_OBJECT
    Q_PROPERTY(QUrl selectedFolder READ selectedFolder WRITE setSelectedFolder NOTIFY selectedFolderChanged)
    Q_PROPERTY(QString acceptLabel READ acceptLabel WRITE setAcceptLabel NOTIFY acceptLabelChanged)
    Q_PROPERTY(QString rejectLabel READ rejectLabel WRITE setRejectLabel NOTIFY rejectLabelChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)

public:
    enum FolderDialogOption {
        ShowDirsOnly = 0x1,
        DontResolveSymlinks = 0x2,
        DontUseNativeDialog = 0x10,
        ReadOnly = 0x20
    };
    Q_ENUM(FolderDialogOption)

    explicit QQuickFolderDialog(QObject *parent = nullptr);

    QUrl selectedFolder() const { return m_selected; }
    void setSelectedFolder(const QUrl &folder);
    QString acceptLabel() const { return m_acceptLabel; }
    void setAcceptLabel(const QString &label);
    QString rejectLabel() const { return m_rejectLabel; }
    void setRejectLabel(const QString &label);
    int options() const { return m_options; }
    void setOptions(int options);

    void accept() override;

signals:
    void selectedFolderChanged() { emitSignal(&QQuickFolderDialog::selectedFolderChanged); }
    void acceptLabelChanged() { emitSignal(&QQuickFolderDialog::acceptLabelChanged); }
    void rejectLabelChanged() { emitSignal(&QQuickFolderDialog::rejectLabelChanged); }
    void optionsChanged() { emitSignal(&QQuickFolderDialog::optionsChanged); }

protected:
    QString implementationName() const override { return QStringLiteral("FolderDialog"); }

private:
    QUrl m_selected;
    QString m_acceptLabel;
    QString m_rejectLabel;
    int m_options = 0;
};
