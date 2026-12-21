// MIT License - see LICENSE
#pragma once

// The types of Qt.labs.platform: menus, a menu bar, a system tray icon, the dialogs and StandardPaths. Where Qt
// shows a native menu or dialog of the platform, Nt does what Qt does on a platform without one: it shows those of
// Nt Widgets (QMenu, QSystemTrayIcon, QFileDialog, QColorDialog, QFontDialog and QMessageBox), so the application
// must make a QApplication. Without one the types keep their state, but nothing is shown.

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qwindow.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>

#include <memory>

class QAction;
class QDialog;
class QMenu;
class QQuickItem;
class QSystemTrayIcon;
class QQuickLabsPlatformMenu;
class QQuickLabsPlatformMenuBar;
class QQuickLabsPlatformMenuItemGroup;
class QQuickLabsPlatformSystemTrayIcon;

namespace QtLabsPlatformPrivate {
// Returns true if the application is a QApplication, which the widgets that show the types need.
bool haveWidgets();
// Returns the window of the QML object \a object: the window of the first item or window among its parents.
QWindow *windowOf(const QObject *object);
} // namespace QtLabsPlatformPrivate

// The icon group of Menu, MenuItem and SystemTrayIcon: a theme name, a source and whether it is a mask.
class QQuickLabsPlatformIcon : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool mask READ isMask WRITE setMask NOTIFY maskChanged)

public:
    explicit QQuickLabsPlatformIcon(QObject *parent = nullptr) : QObject(parent) {}

    QString name() const { return m_name; }
    void setName(const QString &name);
    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    bool isMask() const { return m_mask; }
    void setMask(bool mask);

    // The icon: the theme icon of the name, falling back to the file of the source.
    QIcon icon() const;

signals:
    void nameChanged() { emitSignal(&QQuickLabsPlatformIcon::nameChanged); }
    void sourceChanged() { emitSignal(&QQuickLabsPlatformIcon::sourceChanged); }
    void maskChanged() { emitSignal(&QQuickLabsPlatformIcon::maskChanged); }
    void iconChanged() { emitSignal(&QQuickLabsPlatformIcon::iconChanged); }

private:
    QString m_name;
    QUrl m_source;
    bool m_mask = false;
};

// MenuItem: an item of a Menu, shown by a QAction.
class QQuickLabsPlatformMenuItem : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QQuickLabsPlatformMenu *menu READ menu NOTIFY menuChanged)
    Q_PROPERTY(QQuickLabsPlatformMenu *subMenu READ subMenu NOTIFY subMenuChanged)
    Q_PROPERTY(QQuickLabsPlatformMenuItemGroup *group READ group WRITE setGroup NOTIFY groupChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool separator READ isSeparator WRITE setSeparator NOTIFY separatorChanged)
    Q_PROPERTY(bool checkable READ isCheckable WRITE setCheckable NOTIFY checkableChanged)
    Q_PROPERTY(bool checked READ isChecked WRITE setChecked NOTIFY checkedChanged)
    Q_PROPERTY(int role READ role WRITE setRole NOTIFY roleChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QVariant shortcut READ shortcut WRITE setShortcut NOTIFY shortcutChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QQuickLabsPlatformIcon *icon READ icon CONSTANT)

public:
    // The values of QAction::MenuRole.
    enum MenuItemRole {
        NoRole,
        TextHeuristicRole,
        ApplicationSpecificRole,
        AboutQtRole,
        AboutRole,
        PreferencesRole,
        QuitRole
    };
    Q_ENUM(MenuItemRole)

    explicit QQuickLabsPlatformMenuItem(QObject *parent = nullptr);
    ~QQuickLabsPlatformMenuItem() override;

    QQuickLabsPlatformMenu *menu() const { return m_menu; }
    void setMenu(QQuickLabsPlatformMenu *menu);
    QQuickLabsPlatformMenu *subMenu() const { return m_subMenu; }
    void setSubMenu(QQuickLabsPlatformMenu *menu);
    QQuickLabsPlatformMenuItemGroup *group() const { return m_group; }
    void setGroup(QQuickLabsPlatformMenuItemGroup *group);
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    bool isSeparator() const { return m_separator; }
    void setSeparator(bool separator);
    bool isCheckable() const { return m_checkable; }
    void setCheckable(bool checkable);
    bool isChecked() const { return m_checked; }
    void setChecked(bool checked);
    int role() const { return m_role; }
    void setRole(int role);
    QString text() const;
    void setText(const QString &text);
    QVariant shortcut() const { return m_shortcut; }
    void setShortcut(const QVariant &shortcut);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QQuickLabsPlatformIcon *icon() const { return m_icon; }

    // The action that shows the item, made with the first menu that shows it.
    QAction *action();
    // The item is enabled and visible, with its group.
    bool isEffectivelyEnabled() const;
    bool isEffectivelyVisible() const;
    // Copies the state of the item to its action.
    void sync();

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void toggle();

signals:
    void menuChanged() { emitSignal(&QQuickLabsPlatformMenuItem::menuChanged); }
    void subMenuChanged() { emitSignal(&QQuickLabsPlatformMenuItem::subMenuChanged); }
    void groupChanged() { emitSignal(&QQuickLabsPlatformMenuItem::groupChanged); }
    void enabledChanged() { emitSignal(&QQuickLabsPlatformMenuItem::enabledChanged); }
    void visibleChanged() { emitSignal(&QQuickLabsPlatformMenuItem::visibleChanged); }
    void separatorChanged() { emitSignal(&QQuickLabsPlatformMenuItem::separatorChanged); }
    void checkableChanged() { emitSignal(&QQuickLabsPlatformMenuItem::checkableChanged); }
    void checkedChanged() { emitSignal(&QQuickLabsPlatformMenuItem::checkedChanged); }
    void roleChanged() { emitSignal(&QQuickLabsPlatformMenuItem::roleChanged); }
    void textChanged() { emitSignal(&QQuickLabsPlatformMenuItem::textChanged); }
    void shortcutChanged() { emitSignal(&QQuickLabsPlatformMenuItem::shortcutChanged); }
    void fontChanged() { emitSignal(&QQuickLabsPlatformMenuItem::fontChanged); }
    void triggered() { emitSignal(&QQuickLabsPlatformMenuItem::triggered); }
    void hovered() { emitSignal(&QQuickLabsPlatformMenuItem::hovered); }

private:
    friend class QQuickLabsPlatformMenu;
    friend class QQuickLabsPlatformMenuItemGroup;
    void activate();

    QPointer<QQuickLabsPlatformMenu> m_menu;
    QPointer<QQuickLabsPlatformMenu> m_subMenu;
    QPointer<QQuickLabsPlatformMenuItemGroup> m_group;
    QQuickLabsPlatformIcon *m_icon;
    std::unique_ptr<QAction> m_action;
    QString m_text;
    QVariant m_shortcut;
    QFont m_font;
    int m_role = TextHeuristicRole;
    bool m_enabled = true;
    bool m_visible = true;
    bool m_separator = false;
    bool m_checkable = false;
    bool m_checked = false;
};

// MenuSeparator: a MenuItem that is a separator.
class QQuickLabsPlatformMenuSeparator : public QQuickLabsPlatformMenuItem {
    Q_OBJECT

public:
    explicit QQuickLabsPlatformMenuSeparator(QObject *parent = nullptr);
};

// MenuItemGroup: menu items of which, when it is exclusive, one at most is checked.
class QQuickLabsPlatformMenuItemGroup : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool exclusive READ isExclusive WRITE setExclusive NOTIFY exclusiveChanged)
    Q_PROPERTY(QQuickLabsPlatformMenuItem *checkedItem READ checkedItem WRITE setCheckedItem NOTIFY checkedItemChanged)
    Q_PROPERTY(QQmlListProperty<QQuickLabsPlatformMenuItem> items READ items NOTIFY itemsChanged)

public:
    explicit QQuickLabsPlatformMenuItemGroup(QObject *parent = nullptr);
    ~QQuickLabsPlatformMenuItemGroup() override;

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    bool isExclusive() const { return m_exclusive; }
    void setExclusive(bool exclusive);
    QQuickLabsPlatformMenuItem *checkedItem() const { return m_checkedItem; }
    void setCheckedItem(QQuickLabsPlatformMenuItem *item);
    QQmlListProperty<QQuickLabsPlatformMenuItem> items();
    QList<QQuickLabsPlatformMenuItem *> itemList() const;

    Q_INVOKABLE void addItem(QQuickLabsPlatformMenuItem *item);
    Q_INVOKABLE void removeItem(QQuickLabsPlatformMenuItem *item);
    Q_INVOKABLE void clear();

signals:
    void enabledChanged() { emitSignal(&QQuickLabsPlatformMenuItemGroup::enabledChanged); }
    void visibleChanged() { emitSignal(&QQuickLabsPlatformMenuItemGroup::visibleChanged); }
    void exclusiveChanged() { emitSignal(&QQuickLabsPlatformMenuItemGroup::exclusiveChanged); }
    void checkedItemChanged() { emitSignal(&QQuickLabsPlatformMenuItemGroup::checkedItemChanged); }
    void itemsChanged() { emitSignal(&QQuickLabsPlatformMenuItemGroup::itemsChanged); }
    void triggered(QQuickLabsPlatformMenuItem *item) { emitSignal(&QQuickLabsPlatformMenuItemGroup::triggered, item); }
    void hovered(QQuickLabsPlatformMenuItem *item) { emitSignal(&QQuickLabsPlatformMenuItemGroup::hovered, item); }

private:
    friend class QQuickLabsPlatformMenuItem;
    void itemCheckedChanged(QQuickLabsPlatformMenuItem *item);
    void syncItems();
    static void appendItem(QQmlListProperty<QQuickLabsPlatformMenuItem> *list, QQuickLabsPlatformMenuItem *item);
    static qsizetype itemCount(QQmlListProperty<QQuickLabsPlatformMenuItem> *list);
    static QQuickLabsPlatformMenuItem *itemAt(QQmlListProperty<QQuickLabsPlatformMenuItem> *list, qsizetype index);
    static void clearItems(QQmlListProperty<QQuickLabsPlatformMenuItem> *list);

    QList<QPointer<QQuickLabsPlatformMenuItem>> m_items;
    QPointer<QQuickLabsPlatformMenuItem> m_checkedItem;
    bool m_enabled = true;
    bool m_visible = true;
    bool m_exclusive = true;
};

// Menu: a menu of a MenuBar, a submenu, the menu of a SystemTrayIcon or a context menu, shown by a QMenu.
class QQuickLabsPlatformMenu : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_PROPERTY(QQmlListProperty<QQuickLabsPlatformMenuItem> items READ items NOTIFY itemsChanged)
    Q_PROPERTY(QQuickLabsPlatformMenuBar *menuBar READ menuBar NOTIFY menuBarChanged)
    Q_PROPERTY(QQuickLabsPlatformMenu *parentMenu READ parentMenu NOTIFY parentMenuChanged)
    Q_PROPERTY(QQuickLabsPlatformSystemTrayIcon *systemTrayIcon READ systemTrayIcon NOTIFY systemTrayIconChanged)
    Q_PROPERTY(QQuickLabsPlatformMenuItem *menuItem READ menuItem CONSTANT)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(int minimumWidth READ minimumWidth WRITE setMinimumWidth NOTIFY minimumWidthChanged)
    Q_PROPERTY(int type READ type WRITE setType NOTIFY typeChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QQuickLabsPlatformIcon *icon READ icon CONSTANT)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    enum MenuType { DefaultMenu, EditMenu };
    Q_ENUM(MenuType)

    explicit QQuickLabsPlatformMenu(QObject *parent = nullptr);
    ~QQuickLabsPlatformMenu() override;

    QQmlListProperty<QObject> data();
    QQmlListProperty<QQuickLabsPlatformMenuItem> items();
    QList<QQuickLabsPlatformMenuItem *> itemList() const;
    QQuickLabsPlatformMenuBar *menuBar() const { return m_menuBar; }
    void setMenuBar(QQuickLabsPlatformMenuBar *menuBar);
    QQuickLabsPlatformMenu *parentMenu() const { return m_parentMenu; }
    void setParentMenu(QQuickLabsPlatformMenu *menu);
    QQuickLabsPlatformSystemTrayIcon *systemTrayIcon() const { return m_systemTrayIcon; }
    void setSystemTrayIcon(QQuickLabsPlatformSystemTrayIcon *icon);
    QQuickLabsPlatformMenuItem *menuItem() const { return m_menuItem; }
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    int minimumWidth() const { return m_minimumWidth; }
    void setMinimumWidth(int width);
    int type() const { return m_type; }
    void setType(int type);
    QString title() const { return m_title; }
    void setTitle(const QString &title);
    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QQuickLabsPlatformIcon *icon() const { return m_icon; }

    // The menu that shows this one, made when it is first needed; null without a QApplication.
    QMenu *widget();

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void addItem(QQuickLabsPlatformMenuItem *item);
    Q_INVOKABLE void insertItem(int index, QQuickLabsPlatformMenuItem *item);
    Q_INVOKABLE void removeItem(QQuickLabsPlatformMenuItem *item);
    Q_INVOKABLE void addMenu(QQuickLabsPlatformMenu *submenu);
    Q_INVOKABLE void insertMenu(int index, QQuickLabsPlatformMenu *submenu);
    Q_INVOKABLE void removeMenu(QQuickLabsPlatformMenu *submenu);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void open();
    Q_INVOKABLE void open(QObject *targetOrItem);
    Q_INVOKABLE void open(QObject *target, QObject *item);
    Q_INVOKABLE void close();

signals:
    void itemsChanged() { emitSignal(&QQuickLabsPlatformMenu::itemsChanged); }
    void menuBarChanged() { emitSignal(&QQuickLabsPlatformMenu::menuBarChanged); }
    void parentMenuChanged() { emitSignal(&QQuickLabsPlatformMenu::parentMenuChanged); }
    void systemTrayIconChanged() { emitSignal(&QQuickLabsPlatformMenu::systemTrayIconChanged); }
    void enabledChanged() { emitSignal(&QQuickLabsPlatformMenu::enabledChanged); }
    void visibleChanged() { emitSignal(&QQuickLabsPlatformMenu::visibleChanged); }
    void minimumWidthChanged() { emitSignal(&QQuickLabsPlatformMenu::minimumWidthChanged); }
    void typeChanged() { emitSignal(&QQuickLabsPlatformMenu::typeChanged); }
    void titleChanged() { emitSignal(&QQuickLabsPlatformMenu::titleChanged); }
    void fontChanged() { emitSignal(&QQuickLabsPlatformMenu::fontChanged); }
    void aboutToShow() { emitSignal(&QQuickLabsPlatformMenu::aboutToShow); }
    void aboutToHide() { emitSignal(&QQuickLabsPlatformMenu::aboutToHide); }

private:
    friend class QQuickLabsPlatformMenuItem;
    void popupAt(const QPoint &globalPos, QQuickLabsPlatformMenuItem *item);
    void rebuild();
    void syncWidget();
    void syncMenuItem();
    static void appendData(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *list);
    static QObject *dataAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void clearData(QQmlListProperty<QObject> *list);
    static void appendItem(QQmlListProperty<QQuickLabsPlatformMenuItem> *list, QQuickLabsPlatformMenuItem *item);
    static qsizetype itemCount(QQmlListProperty<QQuickLabsPlatformMenuItem> *list);
    static QQuickLabsPlatformMenuItem *itemAt(QQmlListProperty<QQuickLabsPlatformMenuItem> *list, qsizetype index);
    static void clearItems(QQmlListProperty<QQuickLabsPlatformMenuItem> *list);

    QList<QObject *> m_data;
    QList<QPointer<QQuickLabsPlatformMenuItem>> m_items;
    QPointer<QQuickLabsPlatformMenuBar> m_menuBar;
    QPointer<QQuickLabsPlatformMenu> m_parentMenu;
    QPointer<QQuickLabsPlatformSystemTrayIcon> m_systemTrayIcon;
    QQuickLabsPlatformMenuItem *m_menuItem;
    QQuickLabsPlatformIcon *m_icon;
    std::unique_ptr<QMenu> m_widget;
    QString m_title;
    QFont m_font;
    int m_minimumWidth = -1;
    int m_type = DefaultMenu;
    bool m_enabled = true;
    bool m_visible = true;
    bool m_complete = false;
};

// MenuBar: the menus of a window's menu bar.
class QQuickLabsPlatformMenuBar : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_PROPERTY(QQmlListProperty<QQuickLabsPlatformMenu> menus READ menus NOTIFY menusChanged)
    Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    explicit QQuickLabsPlatformMenuBar(QObject *parent = nullptr);
    ~QQuickLabsPlatformMenuBar() override;

    QQmlListProperty<QObject> data();
    QQmlListProperty<QQuickLabsPlatformMenu> menus();
    QList<QQuickLabsPlatformMenu *> menuList() const;
    QWindow *window() const;
    void setWindow(QWindow *window);

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void addMenu(QQuickLabsPlatformMenu *menu);
    Q_INVOKABLE void insertMenu(int index, QQuickLabsPlatformMenu *menu);
    Q_INVOKABLE void removeMenu(QQuickLabsPlatformMenu *menu);
    Q_INVOKABLE void clear();

signals:
    void menusChanged() { emitSignal(&QQuickLabsPlatformMenuBar::menusChanged); }
    void windowChanged() { emitSignal(&QQuickLabsPlatformMenuBar::windowChanged); }

private:
    static void appendData(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *list);
    static QObject *dataAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void clearData(QQmlListProperty<QObject> *list);
    static void appendMenu(QQmlListProperty<QQuickLabsPlatformMenu> *list, QQuickLabsPlatformMenu *menu);
    static qsizetype menuCount(QQmlListProperty<QQuickLabsPlatformMenu> *list);
    static QQuickLabsPlatformMenu *menuAt(QQmlListProperty<QQuickLabsPlatformMenu> *list, qsizetype index);
    static void clearMenus(QQmlListProperty<QQuickLabsPlatformMenu> *list);

    QList<QObject *> m_data;
    QList<QPointer<QQuickLabsPlatformMenu>> m_menus;
    QPointer<QWindow> m_window;
    bool m_windowSet = false;
};

// SystemTrayIcon: an icon in the system tray, shown by a QSystemTrayIcon.
class QQuickLabsPlatformSystemTrayIcon : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(bool available READ isAvailable CONSTANT)
    Q_PROPERTY(bool supportsMessages READ supportsMessages CONSTANT)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QString tooltip READ tooltip WRITE setTooltip NOTIFY tooltipChanged)
    Q_PROPERTY(QQuickLabsPlatformMenu *menu READ menu WRITE setMenu NOTIFY menuChanged)
    Q_PROPERTY(QRect geometry READ geometry NOTIFY geometryChanged)
    Q_PROPERTY(QQuickLabsPlatformIcon *icon READ icon CONSTANT)

public:
    // The values of QSystemTrayIcon::ActivationReason.
    enum ActivationReason { Unknown, Context, DoubleClick, Trigger, MiddleClick };
    Q_ENUM(ActivationReason)
    // The values of QSystemTrayIcon::MessageIcon.
    enum MessageIcon { NoIcon, Information, Warning, Critical };
    Q_ENUM(MessageIcon)

    explicit QQuickLabsPlatformSystemTrayIcon(QObject *parent = nullptr);
    ~QQuickLabsPlatformSystemTrayIcon() override;

    bool isAvailable() const;
    bool supportsMessages() const;
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    QString tooltip() const { return m_tooltip; }
    void setTooltip(const QString &tooltip);
    QQuickLabsPlatformMenu *menu() const { return m_menu; }
    void setMenu(QQuickLabsPlatformMenu *menu);
    QRect geometry() const;
    QQuickLabsPlatformIcon *icon() const { return m_icon; }

    // The tray icon that shows this one, while it is visible; null without a QApplication.
    QSystemTrayIcon *widget() const { return m_tray.get(); }

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void show();
    Q_INVOKABLE void hide();
    Q_INVOKABLE void showMessage(const QString &title, const QString &message, int icon = Information,
                                 int msecs = 10000);

signals:
    void visibleChanged() { emitSignal(&QQuickLabsPlatformSystemTrayIcon::visibleChanged); }
    void tooltipChanged() { emitSignal(&QQuickLabsPlatformSystemTrayIcon::tooltipChanged); }
    void menuChanged() { emitSignal(&QQuickLabsPlatformSystemTrayIcon::menuChanged); }
    void geometryChanged() { emitSignal(&QQuickLabsPlatformSystemTrayIcon::geometryChanged); }
    void activated(int reason) { emitSignal(&QQuickLabsPlatformSystemTrayIcon::activated, reason); }
    void messageClicked() { emitSignal(&QQuickLabsPlatformSystemTrayIcon::messageClicked); }

private:
    void sync();

    QQuickLabsPlatformIcon *m_icon;
    QPointer<QQuickLabsPlatformMenu> m_menu;
    std::unique_ptr<QSystemTrayIcon> m_tray;
    QString m_tooltip;
    bool m_visible = false;
    bool m_complete = false;
};

// Dialog: the base of the dialogs. A dialog of Nt Widgets shows it, opened without blocking.
class QQuickLabsPlatformDialog : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_PROPERTY(QWindow *parentWindow READ parentWindow WRITE setParentWindow NOTIFY parentWindowChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(int flags READ flags WRITE setFlags NOTIFY flagsChanged)
    Q_PROPERTY(int modality READ modality WRITE setModality NOTIFY modalityChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(int result READ result WRITE setResult NOTIFY resultChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    enum StandardCode { Rejected, Accepted };
    Q_ENUM(StandardCode)

    explicit QQuickLabsPlatformDialog(QObject *parent = nullptr);
    ~QQuickLabsPlatformDialog() override;

    QQmlListProperty<QObject> data();
    QWindow *parentWindow() const;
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

    // The dialog that shows this one while it is open, for tests; null without a QApplication.
    QDialog *widget() const { return m_widget.get(); }

    void classBegin() override {}
    void componentComplete() override;

    Q_INVOKABLE void open();
    Q_INVOKABLE void close();
    Q_INVOKABLE virtual void accept();
    Q_INVOKABLE virtual void reject();
    Q_INVOKABLE void done(int result);

signals:
    void parentWindowChanged() { emitSignal(&QQuickLabsPlatformDialog::parentWindowChanged); }
    void titleChanged() { emitSignal(&QQuickLabsPlatformDialog::titleChanged); }
    void flagsChanged() { emitSignal(&QQuickLabsPlatformDialog::flagsChanged); }
    void modalityChanged() { emitSignal(&QQuickLabsPlatformDialog::modalityChanged); }
    void visibleChanged() { emitSignal(&QQuickLabsPlatformDialog::visibleChanged); }
    void resultChanged() { emitSignal(&QQuickLabsPlatformDialog::resultChanged); }
    void accepted() { emitSignal(&QQuickLabsPlatformDialog::accepted); }
    void rejected() { emitSignal(&QQuickLabsPlatformDialog::rejected); }

protected:
    // Makes the dialog that shows this one.
    virtual QDialog *createWidget() = 0;
    // Copies the state of this dialog to the widget before it opens.
    virtual void syncToWidget(QDialog *widget) = 0;
    // Copies the choice of the user from the widget when it is accepted.
    virtual void acceptWidget(QDialog *widget) = 0;
    // Called when the widget finishes with \a code; accepts or rejects by default.
    virtual void widgetFinished(int code);
    QDialog *ensureWidget();

private:
    void hideWidget();
    static void appendData(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *list);
    static QObject *dataAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void clearData(QQmlListProperty<QObject> *list);

    QList<QObject *> m_data;
    QPointer<QWindow> m_parentWindow;
    std::unique_ptr<QDialog> m_widget;
    QString m_title;
    int m_flags = 0x00000003; // Qt::Dialog
    int m_modality = 1;       // Qt::WindowModal
    int m_result = Rejected;
    bool m_visible = false;
    bool m_complete = false;
    bool m_pendingOpen = false;
    bool m_closing = false;
};

// The selectedNameFilter group of FileDialog: the index of the chosen filter, its name and its extensions.
class QQuickLabsPlatformFileNameFilter : public QObject {
    Q_OBJECT
    Q_PROPERTY(int index READ index WRITE setIndex NOTIFY indexChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QStringList extensions READ extensions NOTIFY extensionsChanged)

public:
    explicit QQuickLabsPlatformFileNameFilter(QObject *parent = nullptr) : QObject(parent) {}

    int index() const { return m_index; }
    void setIndex(int index);
    QString name() const { return m_name; }
    QStringList extensions() const { return m_extensions; }

    // Sets the filters to choose from, as FileDialog.nameFilters gives them.
    void setFilters(const QStringList &filters);
    QStringList filters() const { return m_filters; }

signals:
    void indexChanged(int index) { emitSignal(&QQuickLabsPlatformFileNameFilter::indexChanged, index); }
    void nameChanged(const QString &name) { emitSignal(&QQuickLabsPlatformFileNameFilter::nameChanged, name); }
    void extensionsChanged(const QStringList &extensions) {
        emitSignal(&QQuickLabsPlatformFileNameFilter::extensionsChanged, extensions);
    }

private:
    void update();

    QStringList m_filters;
    QString m_name;
    QStringList m_extensions;
    int m_index = -1;
};

// FileDialog: chooses files to open or a file to save.
class QQuickLabsPlatformFileDialog : public QQuickLabsPlatformDialog {
    Q_OBJECT
    Q_PROPERTY(int fileMode READ fileMode WRITE setFileMode NOTIFY fileModeChanged)
    Q_PROPERTY(QUrl file READ file WRITE setFile NOTIFY fileChanged)
    Q_PROPERTY(QList<QUrl> files READ files WRITE setFiles NOTIFY filesChanged)
    Q_PROPERTY(QUrl currentFile READ currentFile WRITE setCurrentFile NOTIFY currentFileChanged)
    Q_PROPERTY(QList<QUrl> currentFiles READ currentFiles WRITE setCurrentFiles NOTIFY currentFilesChanged)
    Q_PROPERTY(QUrl folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)
    Q_PROPERTY(QStringList nameFilters READ nameFilters WRITE setNameFilters NOTIFY nameFiltersChanged)
    Q_PROPERTY(QQuickLabsPlatformFileNameFilter *selectedNameFilter READ selectedNameFilter CONSTANT)
    Q_PROPERTY(QString defaultSuffix READ defaultSuffix WRITE setDefaultSuffix NOTIFY defaultSuffixChanged)
    Q_PROPERTY(QString acceptLabel READ acceptLabel WRITE setAcceptLabel NOTIFY acceptLabelChanged)
    Q_PROPERTY(QString rejectLabel READ rejectLabel WRITE setRejectLabel NOTIFY rejectLabelChanged)

public:
    enum FileMode { OpenFile, OpenFiles, SaveFile };
    Q_ENUM(FileMode)
    // The values of QFileDialog::Option.
    enum FileOption {
        DontResolveSymlinks = 0x00000002,
        DontConfirmOverwrite = 0x00000004,
        ReadOnly = 0x00000010,
        HideNameFilterDetails = 0x00000020
    };
    Q_ENUM(FileOption)

    explicit QQuickLabsPlatformFileDialog(QObject *parent = nullptr);

    int fileMode() const { return m_fileMode; }
    void setFileMode(int mode);
    QUrl file() const { return m_files.value(0); }
    void setFile(const QUrl &file);
    QList<QUrl> files() const { return m_files; }
    void setFiles(const QList<QUrl> &files);
    QUrl currentFile() const { return m_currentFiles.value(0); }
    void setCurrentFile(const QUrl &file);
    QList<QUrl> currentFiles() const { return m_currentFiles; }
    void setCurrentFiles(const QList<QUrl> &files);
    QUrl folder() const { return m_folder; }
    void setFolder(const QUrl &folder);
    int options() const { return m_options; }
    void setOptions(int options);
    QStringList nameFilters() const { return m_filter->filters(); }
    void setNameFilters(const QStringList &filters);
    QQuickLabsPlatformFileNameFilter *selectedNameFilter() const { return m_filter; }
    QString defaultSuffix() const { return m_defaultSuffix; }
    void setDefaultSuffix(const QString &suffix);
    QString acceptLabel() const { return m_acceptLabel; }
    void setAcceptLabel(const QString &label);
    QString rejectLabel() const { return m_rejectLabel; }
    void setRejectLabel(const QString &label);

signals:
    void fileModeChanged() { emitSignal(&QQuickLabsPlatformFileDialog::fileModeChanged); }
    void fileChanged() { emitSignal(&QQuickLabsPlatformFileDialog::fileChanged); }
    void filesChanged() { emitSignal(&QQuickLabsPlatformFileDialog::filesChanged); }
    void currentFileChanged() { emitSignal(&QQuickLabsPlatformFileDialog::currentFileChanged); }
    void currentFilesChanged() { emitSignal(&QQuickLabsPlatformFileDialog::currentFilesChanged); }
    void folderChanged() { emitSignal(&QQuickLabsPlatformFileDialog::folderChanged); }
    void optionsChanged() { emitSignal(&QQuickLabsPlatformFileDialog::optionsChanged); }
    void nameFiltersChanged() { emitSignal(&QQuickLabsPlatformFileDialog::nameFiltersChanged); }
    void defaultSuffixChanged() { emitSignal(&QQuickLabsPlatformFileDialog::defaultSuffixChanged); }
    void acceptLabelChanged() { emitSignal(&QQuickLabsPlatformFileDialog::acceptLabelChanged); }
    void rejectLabelChanged() { emitSignal(&QQuickLabsPlatformFileDialog::rejectLabelChanged); }

protected:
    QDialog *createWidget() override;
    void syncToWidget(QDialog *widget) override;
    void acceptWidget(QDialog *widget) override;

private:
    QQuickLabsPlatformFileNameFilter *m_filter;
    QList<QUrl> m_files;
    QList<QUrl> m_currentFiles;
    QUrl m_folder;
    QString m_defaultSuffix;
    QString m_acceptLabel;
    QString m_rejectLabel;
    int m_fileMode = OpenFile;
    int m_options = 0;
};

// FolderDialog: chooses a folder.
class QQuickLabsPlatformFolderDialog : public QQuickLabsPlatformDialog {
    Q_OBJECT
    Q_PROPERTY(QUrl folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QUrl currentFolder READ currentFolder WRITE setCurrentFolder NOTIFY currentFolderChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)
    Q_PROPERTY(QString acceptLabel READ acceptLabel WRITE setAcceptLabel NOTIFY acceptLabelChanged)
    Q_PROPERTY(QString rejectLabel READ rejectLabel WRITE setRejectLabel NOTIFY rejectLabelChanged)

public:
    // The values of QFileDialog::Option.
    enum FolderOption { ShowDirsOnly = 0x00000001, DontResolveSymlinks = 0x00000002, ReadOnly = 0x00000010 };
    Q_ENUM(FolderOption)

    explicit QQuickLabsPlatformFolderDialog(QObject *parent = nullptr) : QQuickLabsPlatformDialog(parent) {}

    QUrl folder() const { return m_folder; }
    void setFolder(const QUrl &folder);
    QUrl currentFolder() const { return m_currentFolder; }
    void setCurrentFolder(const QUrl &folder);
    int options() const { return m_options; }
    void setOptions(int options);
    QString acceptLabel() const { return m_acceptLabel; }
    void setAcceptLabel(const QString &label);
    QString rejectLabel() const { return m_rejectLabel; }
    void setRejectLabel(const QString &label);

signals:
    void folderChanged() { emitSignal(&QQuickLabsPlatformFolderDialog::folderChanged); }
    void currentFolderChanged() { emitSignal(&QQuickLabsPlatformFolderDialog::currentFolderChanged); }
    void optionsChanged() { emitSignal(&QQuickLabsPlatformFolderDialog::optionsChanged); }
    void acceptLabelChanged() { emitSignal(&QQuickLabsPlatformFolderDialog::acceptLabelChanged); }
    void rejectLabelChanged() { emitSignal(&QQuickLabsPlatformFolderDialog::rejectLabelChanged); }

protected:
    QDialog *createWidget() override;
    void syncToWidget(QDialog *widget) override;
    void acceptWidget(QDialog *widget) override;

private:
    QUrl m_folder;
    QUrl m_currentFolder;
    QString m_acceptLabel;
    QString m_rejectLabel;
    int m_options = 0;
};

// ColorDialog: chooses a colour.
class QQuickLabsPlatformColorDialog : public QQuickLabsPlatformDialog {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor currentColor READ currentColor WRITE setCurrentColor NOTIFY currentColorChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)

public:
    // The values of QColorDialog::ColorDialogOption.
    enum ColorOption { ShowAlphaChannel = 0x00000001, NoButtons = 0x00000002 };
    Q_ENUM(ColorOption)

    explicit QQuickLabsPlatformColorDialog(QObject *parent = nullptr) : QQuickLabsPlatformDialog(parent) {}

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor currentColor() const { return m_currentColor; }
    void setCurrentColor(const QColor &color);
    int options() const { return m_options; }
    void setOptions(int options);

signals:
    void colorChanged() { emitSignal(&QQuickLabsPlatformColorDialog::colorChanged); }
    void currentColorChanged() { emitSignal(&QQuickLabsPlatformColorDialog::currentColorChanged); }
    void optionsChanged() { emitSignal(&QQuickLabsPlatformColorDialog::optionsChanged); }

protected:
    QDialog *createWidget() override;
    void syncToWidget(QDialog *widget) override;
    void acceptWidget(QDialog *widget) override;

private:
    QColor m_color = Qt::white;
    QColor m_currentColor = Qt::white;
    int m_options = 0;
};

// FontDialog: chooses a font.
class QQuickLabsPlatformFontDialog : public QQuickLabsPlatformDialog {
    Q_OBJECT
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QFont currentFont READ currentFont WRITE setCurrentFont NOTIFY currentFontChanged)
    Q_PROPERTY(int options READ options WRITE setOptions NOTIFY optionsChanged)

public:
    // The values of QFontDialog::FontDialogOption.
    enum FontOption {
        NoButtons = 0x00000001,
        ScalableFonts = 0x00000004,
        NonScalableFonts = 0x00000008,
        MonospacedFonts = 0x00000010,
        ProportionalFonts = 0x00000020
    };
    Q_ENUM(FontOption)

    explicit QQuickLabsPlatformFontDialog(QObject *parent = nullptr) : QQuickLabsPlatformDialog(parent) {}

    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QFont currentFont() const { return m_currentFont; }
    void setCurrentFont(const QFont &font);
    int options() const { return m_options; }
    void setOptions(int options);

signals:
    void fontChanged() { emitSignal(&QQuickLabsPlatformFontDialog::fontChanged); }
    void currentFontChanged() { emitSignal(&QQuickLabsPlatformFontDialog::currentFontChanged); }
    void optionsChanged() { emitSignal(&QQuickLabsPlatformFontDialog::optionsChanged); }

protected:
    QDialog *createWidget() override;
    void syncToWidget(QDialog *widget) override;
    void acceptWidget(QDialog *widget) override;

private:
    QFont m_font;
    QFont m_currentFont;
    int m_options = 0;
};

// MessageDialog: a message with standard buttons.
class QQuickLabsPlatformMessageDialog : public QQuickLabsPlatformDialog {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QString informativeText READ informativeText WRITE setInformativeText NOTIFY informativeTextChanged)
    Q_PROPERTY(QString detailedText READ detailedText WRITE setDetailedText NOTIFY detailedTextChanged)
    Q_PROPERTY(int buttons READ buttons WRITE setButtons NOTIFY buttonsChanged)

public:
    // The values of QMessageBox::StandardButton.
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

    explicit QQuickLabsPlatformMessageDialog(QObject *parent = nullptr) : QQuickLabsPlatformDialog(parent) {}

    QString text() const { return m_text; }
    void setText(const QString &text);
    QString informativeText() const { return m_informativeText; }
    void setInformativeText(const QString &text);
    QString detailedText() const { return m_detailedText; }
    void setDetailedText(const QString &text);
    int buttons() const { return m_buttons; }
    void setButtons(int buttons);

    // Answers as if the user clicked the standard \a button: the result, the signals and closing.
    void buttonClicked(int button);

signals:
    void textChanged() { emitSignal(&QQuickLabsPlatformMessageDialog::textChanged); }
    void informativeTextChanged() { emitSignal(&QQuickLabsPlatformMessageDialog::informativeTextChanged); }
    void detailedTextChanged() { emitSignal(&QQuickLabsPlatformMessageDialog::detailedTextChanged); }
    void buttonsChanged() { emitSignal(&QQuickLabsPlatformMessageDialog::buttonsChanged); }
    void clicked(int button) { emitSignal(&QQuickLabsPlatformMessageDialog::clicked, button); }
    void okClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::okClicked); }
    void saveClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::saveClicked); }
    void saveAllClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::saveAllClicked); }
    void openClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::openClicked); }
    void yesClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::yesClicked); }
    void yesToAllClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::yesToAllClicked); }
    void noClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::noClicked); }
    void noToAllClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::noToAllClicked); }
    void abortClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::abortClicked); }
    void retryClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::retryClicked); }
    void ignoreClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::ignoreClicked); }
    void closeClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::closeClicked); }
    void cancelClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::cancelClicked); }
    void discardClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::discardClicked); }
    void helpClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::helpClicked); }
    void applyClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::applyClicked); }
    void resetClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::resetClicked); }
    void restoreDefaultsClicked() { emitSignal(&QQuickLabsPlatformMessageDialog::restoreDefaultsClicked); }

protected:
    QDialog *createWidget() override;
    void syncToWidget(QDialog *widget) override;
    void acceptWidget(QDialog *) override {}
    void widgetFinished(int code) override;

private:
    QString m_text;
    QString m_informativeText;
    QString m_detailedText;
    int m_buttons = NoButton;
    bool m_answered = false;
};

// StandardPaths: the singleton that reaches QStandardPaths, with URLs.
class QQuickLabsPlatformStandardPaths : public QObject {
    Q_OBJECT

public:
    // The values of QStandardPaths::StandardLocation.
    enum StandardLocation {
        DesktopLocation,
        DocumentsLocation,
        FontsLocation,
        ApplicationsLocation,
        MusicLocation,
        MoviesLocation,
        PicturesLocation,
        TempLocation,
        HomeLocation,
        AppLocalDataLocation,
        CacheLocation,
        GenericDataLocation,
        RuntimeLocation,
        ConfigLocation,
        DownloadLocation,
        GenericCacheLocation,
        GenericConfigLocation,
        AppDataLocation,
        AppConfigLocation,
        PublicShareLocation,
        TemplatesLocation,
        StateLocation,
        GenericStateLocation
    };
    Q_ENUM(StandardLocation)
    enum LocateOption { LocateFile = 0x0, LocateDirectory = 0x1 };
    Q_ENUM(LocateOption)

    explicit QQuickLabsPlatformStandardPaths(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString displayName(int type) const;
    Q_INVOKABLE QUrl findExecutable(const QString &executableName, const QStringList &paths = QStringList()) const;
    Q_INVOKABLE QUrl locate(int type, const QString &fileName, int options = LocateFile) const;
    Q_INVOKABLE QList<QUrl> locateAll(int type, const QString &fileName, int options = LocateFile) const;
    Q_INVOKABLE QList<QUrl> standardLocations(int type) const;
    Q_INVOKABLE QUrl writableLocation(int type) const;
    Q_INVOKABLE void setTestModeEnabled(bool testMode);
};
