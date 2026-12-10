// MIT License - see LICENSE
//
// Tests for Nt UI Tools: the .ui document tree (reading and writing back what was read) and QUiLoader building the
// widgets of forms from tests/ui. The widgets are on the offscreen platform.
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtUiTools/QtUiTools>
#include <QtWidgets/QtWidgets>

#include "ui_dom_p.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QByteArray readFile(const QString &name) {
    QFile f(QStringLiteral(NT_UI_DIR "/") + name);
    CHECK(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

static QWidget *loadForm(QUiLoader &loader, const QString &name, QWidget *parent = nullptr) {
    QBuffer buffer;
    buffer.setData(readFile(name));
    buffer.open(QIODevice::ReadOnly);
    return loader.load(&buffer, parent);
}

static void testDomRoundTrip() {
    for (const char *name : {"dialog.ui", "mainwindow.ui"}) {
        const QByteArray original = readFile(QString::fromLatin1(name));
        QBuffer in;
        in.setData(original);
        in.open(QIODevice::ReadOnly);
        QString error;
        const QtUiPrivate::DomPtr root = QtUiPrivate::readUi(&in, &error);
        CHECK(root && error.isEmpty());
        if (!root)
            continue;
        CHECK(root->attribute(QStringLiteral("version")) == QLatin1String("4.0"));
        const QByteArray written = QtUiPrivate::writeUi(*root);
        // Designer's text: the same bytes, whatever the line ends of the file in the repository.
        CHECK(written.trimmed() == original.trimmed());
    }
    QBuffer bad;
    bad.setData("<ui><widget></ui>");
    bad.open(QIODevice::ReadOnly);
    QString error;
    CHECK(!QtUiPrivate::readUi(&bad, &error));
    CHECK(error.startsWith(QLatin1String("line 1")));
    QBuffer notUi;
    notUi.setData("<html/>");
    notUi.open(QIODevice::ReadOnly);
    CHECK(!QtUiPrivate::readUi(&notUi, &error) && error.contains(QLatin1String("<ui>")));
}

static void testDialog() {
    QUiLoader loader;
    loader.setTranslationEnabled(false);
    QWidget *form = loadForm(loader, QStringLiteral("dialog.ui"));
    CHECK(form);
    if (!form)
        return;
    CHECK(loader.errorString().isEmpty());
    auto *dialog = qobject_cast<QDialog *>(form);
    CHECK(dialog && dialog->objectName() == QLatin1String("SettingsDialog"));
    CHECK(form->windowTitle() == QLatin1String("Settings"));
    CHECK(form->geometry() == QRect(0, 0, 420, 300));
    CHECK(dialog && dialog->isSizeGripEnabled());

    auto *layout = qobject_cast<QVBoxLayout *>(form->layout());
    CHECK(layout && layout->spacing() == 9);
    CHECK(layout && layout->contentsMargins() == QMargins(11, 12, 13, 14));

    auto *name = form->findChild<QLineEdit *>("nameEdit");
    CHECK(name && name->text() == QLatin1String("Ada") && name->maxLength() == 20);
    CHECK(name && name->placeholderText() == QLatin1String("Your name") && name->echoMode() == QLineEdit::Normal);
    auto *label = form->findChild<QLabel *>("nameLabel");
    CHECK(label && label->buddy() == name && label->text() == QLatin1String("&Name:"));
    auto *level = form->findChild<QLabel *>("levelLabel");
    CHECK(level && level->alignment() == Qt::AlignCenter);

    auto *form1 = qobject_cast<QFormLayout *>(form->findChild<QLayout *>("formLayout"));
    CHECK(form1 && form1->rowCount() == 3);
    CHECK(form1 && form1->labelAlignment() == (Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter));
    int row = -1;
    QFormLayout::ItemRole role = QFormLayout::LabelRole;
    if (form1) {
        form1->getWidgetPosition(form->findChild<QCheckBox *>("enableCheck"), &row, &role);
        CHECK(row == 2 && role == QFormLayout::SpanningRole);
    }

    auto *combo = form->findChild<QComboBox *>("levelCombo");
    CHECK(combo && combo->count() == 3 && combo->itemText(2) == QLatin1String("High"));
    CHECK(combo && combo->currentIndex() == 1);

    auto *enable = form->findChild<QCheckBox *>("enableCheck");
    CHECK(enable && enable->isChecked() && enable->shortcut() == QKeySequence(QStringLiteral("Ctrl+E")));

    auto *group = form->findChild<QGroupBox *>("groupBox");
    CHECK(group && group->title() == QLatin1String("Mode"));
    auto *box = group ? qobject_cast<QHBoxLayout *>(group->layout()) : nullptr;
    CHECK(box && box->count() == 3);
    CHECK(box && box->stretch(0) == 1 && box->stretch(1) == 2 && box->stretch(2) == 0);
    CHECK(box && box->itemAt(2)->spacerItem());
    CHECK(box && box->itemAt(2)->spacerItem()->sizeHint() == QSize(40, 20));

    auto *modeGroup = form->findChild<QButtonGroup *>("modeGroup");
    CHECK(modeGroup && modeGroup->buttons().size() == 2);
    auto *radioA = form->findChild<QRadioButton *>("radioA");
    CHECK(radioA && radioA->isChecked() && modeGroup && modeGroup->checkedButton() == radioA);
    auto *optionGroup = form->findChild<QButtonGroup *>("optionGroup");
    CHECK(optionGroup && optionGroup->buttons().size() == 1);

    auto *tabs = form->findChild<QTabWidget *>("tabs");
    CHECK(tabs && tabs->count() == 2 && tabs->currentIndex() == 1);
    CHECK(tabs && tabs->tabText(0) == QLatin1String("One") && tabs->tabText(1) == QLatin1String("Two"));
    CHECK(tabs && tabs->tabToolTip(1) == QLatin1String("The second page"));
    CHECK(tabs && tabs->sizePolicy().horizontalPolicy() == QSizePolicy::Expanding &&
          tabs->sizePolicy().verticalPolicy() == QSizePolicy::Preferred);
    CHECK(tabs && tabs->sizePolicy().horizontalStretch() == 1 && tabs->sizePolicy().verticalStretch() == 2);
    auto *list = form->findChild<QListWidget *>("list");
    CHECK(list && list->count() == 2 && list->item(1)->text() == QLatin1String("second"));
    CHECK(tabs && tabs->widget(1) == list);

    auto *grid = form->findChild<QGridLayout *>("gridLayout");
    CHECK(grid && grid->columnStretch(1) == 1 && grid->columnStretch(0) == 0);
    auto *slider = form->findChild<QSlider *>("slider");
    CHECK(slider && slider->orientation() == Qt::Vertical);
    int r = 0, c = 0, rs = 0, cs = 0;
    if (grid && slider) {
        grid->getItemPosition(grid->indexOf(slider), &r, &c, &rs, &cs);
        CHECK(r == 0 && c == 1 && rs == 2 && cs == 1);
    }
    auto *push = form->findChild<QPushButton *>("pushButton");
    CHECK(push && push->isFlat() && push->font().bold() && push->font().italic() && push->font().pointSize() == 11);
    CHECK(grid && push && grid->itemAt(grid->indexOf(push))->alignment() == Qt::AlignRight);
    auto *spin = form->findChild<QSpinBox *>("spin");
    CHECK(spin && spin->maximum() == 50 && spin->value() == 7 && spin->suffix() == QLatin1String(" px"));

    auto *buttons = form->findChild<QDialogButtonBox *>("buttonBox");
    CHECK(buttons && buttons->standardButtons() == (QDialogButtonBox::Ok | QDialogButtonBox::Cancel));
    CHECK(buttons && buttons->orientation() == Qt::Horizontal);

    // The connections: the Cancel button closes the dialog by rejecting it.
    bool rejected = false;
    QObject::connect(dialog, &QDialog::rejected, [&] { rejected = true; });
    emit buttons->rejected();
    CHECK(rejected);

    delete form;
}

static void testMainWindow() {
    QUiLoader loader;
    QWidget *form = loadForm(loader, QStringLiteral("mainwindow.ui"));
    CHECK(form);
    if (!form)
        return;
    auto *window = qobject_cast<QMainWindow *>(form);
    CHECK(window);
    if (!window)
        return;
    CHECK(window->windowTitle() == QLatin1String("Editor"));
    CHECK(window->centralWidget() && window->centralWidget()->objectName() == QLatin1String("centralwidget"));
    CHECK(window->menuBar() && window->menuBar()->objectName() == QLatin1String("menubar"));
    CHECK(window->statusBar() && window->statusBar()->objectName() == QLatin1String("statusbar"));
    auto *dock = form->findChild<QDockWidget *>("dock");
    CHECK(dock && window->dockWidgetArea(dock) == Qt::RightDockWidgetArea);
    CHECK(dock && dock->widget() && dock->widget()->objectName() == QLatin1String("dockContents"));
    auto *toolBar = form->findChild<QToolBar *>("toolBar");
    CHECK(toolBar && window->toolBarArea(toolBar) == Qt::TopToolBarArea);

    auto *open = form->findChild<QAction *>("actionOpen");
    auto *quit = form->findChild<QAction *>("actionQuit");
    CHECK(open && open->text() == QLatin1String("&Open") && open->shortcut() == QKeySequence(QStringLiteral("Ctrl+O")));
    CHECK(quit && quit->isCheckable());
    auto *menu = form->findChild<QMenu *>("menuFile");
    CHECK(menu && menu->title() == QLatin1String("&File"));
    CHECK(menu && menu->actions().size() == 3 && menu->actions().at(0) == open &&
          menu->actions().at(1)->isSeparator() && menu->actions().at(2) == quit);
    CHECK(toolBar && toolBar->actions().contains(open));
    CHECK(window->menuBar() && window->menuBar()->actions().contains(menu->menuAction()));

    auto *splitter = form->findChild<QSplitter *>("splitter");
    CHECK(splitter && splitter->count() == 3 && splitter->orientation() == Qt::Horizontal);
    auto *tree = form->findChild<QTreeWidget *>("tree");
    CHECK(tree && tree->columnCount() == 2 && tree->headerItem()->text(1) == QLatin1String("Size"));
    CHECK(tree && tree->topLevelItemCount() == 1 && tree->topLevelItem(0)->text(0) == QLatin1String("root") &&
          tree->topLevelItem(0)->text(1) == QLatin1String("1 kB") && tree->topLevelItem(0)->childCount() == 1);
    auto *table = form->findChild<QTableWidget *>("table");
    CHECK(table && table->rowCount() == 1 && table->columnCount() == 2);
    CHECK(table && table->item(0, 1) && table->item(0, 1)->text() == QLatin1String("x"));
    CHECK(table && table->verticalHeaderItem(0)->text() == QLatin1String("r1"));
    // A promoted class that nothing makes is made as the class it extends.
    auto *promoted = form->findChild<QPlainTextEdit *>("promoted");
    CHECK(promoted && promoted->toPlainText() == QLatin1String("promoted"));
    delete form;
}

class MakingLoader : public QUiLoader {
public:
    using QUiLoader::QUiLoader;
    QWidget *createWidget(const QString &className, QWidget *parent, const QString &name) override {
        if (className == QLatin1String("PromotedEdit")) {
            auto *w = new QLineEdit(parent);
            w->setObjectName(name);
            w->setProperty("madeByLoader", true);
            ++made;
            return w;
        }
        return QUiLoader::createWidget(className, parent, name);
    }
    int made = 0;
};

static void testLoaderApi() {
    QUiLoader loader;
    const QStringList widgets = loader.availableWidgets();
    for (const char *name : {"QWidget", "QPushButton", "QTreeWidget", "QMainWindow", "QDockWidget", "QGroupBox"})
        CHECK(widgets.contains(QLatin1String(name)));
    CHECK(loader.availableLayouts().contains(QLatin1String("QGridLayout")));
    CHECK(loader.createWidget(QStringLiteral("NoSuchWidget")) == nullptr);
    QWidget *parent = new QWidget;
    QWidget *button = loader.createWidget(QStringLiteral("QPushButton"), parent, QStringLiteral("go"));
    CHECK(button && button->parent() == parent && button->objectName() == QLatin1String("go"));
    QLayout *layout = loader.createLayout(QStringLiteral("QHBoxLayout"), parent, QStringLiteral("row"));
    CHECK(layout && parent->layout() == layout && layout->objectName() == QLatin1String("row"));
    QAction *action = loader.createAction(parent, QStringLiteral("act"));
    CHECK(action && action->objectName() == QLatin1String("act"));
    delete parent;

    loader.addPluginPath(QStringLiteral("/nowhere"));
    CHECK(loader.pluginPaths() == QStringList{QStringLiteral("/nowhere")});
    loader.clearPluginPaths();
    CHECK(loader.pluginPaths().isEmpty());
    loader.setLanguageChangeEnabled(true);
    CHECK(loader.isLanguageChangeEnabled());
    loader.setTranslationEnabled(false);
    CHECK(!loader.isTranslationEnabled());
    loader.setWorkingDirectory(QDir(QStringLiteral("/tmp")));
    CHECK(loader.workingDirectory() == QDir(QStringLiteral("/tmp")));

    // load() calls the virtual createWidget().
    MakingLoader making;
    QWidget *form = loadForm(making, QStringLiteral("mainwindow.ui"));
    CHECK(form && making.made == 1);
    auto *made = form ? form->findChild<QLineEdit *>("promoted") : nullptr;
    CHECK(made && made->property("madeByLoader").toBool());
    delete form;

    // A parent widget.
    QWidget host;
    QWidget *child = loadForm(loader, QStringLiteral("dialog.ui"), &host);
    CHECK(child && child->parent() == &host);
}

static void testErrors() {
    QUiLoader loader;
    QBuffer unreadable;
    CHECK(loader.load(&unreadable) == nullptr && !loader.errorString().isEmpty());

    auto loadText = [&](const char *text) {
        QBuffer buffer;
        buffer.setData(text);
        buffer.open(QIODevice::ReadOnly);
        return loader.load(&buffer);
    };
    CHECK(loadText("<ui version=\"4.0\"><widget class=\"QWidget\"") == nullptr);
    CHECK(loader.errorString().startsWith(QLatin1String("line")));
    CHECK(loadText("<ui version=\"4.0\"><class>X</class></ui>") == nullptr);
    CHECK(loader.errorString().contains(QLatin1String("no widget")));
    CHECK(loadText("<ui version=\"4.0\"><class>X</class><widget class=\"NoSuchClass\" name=\"x\"/></ui>") == nullptr);
    CHECK(loader.errorString().contains(QLatin1String("NoSuchClass")));
    QWidget *ok = loadText("<ui version=\"4.0\"><class>X</class><widget class=\"QWidget\" name=\"x\"/></ui>");
    CHECK(ok && loader.errorString().isEmpty());
    delete ok;
}

static void testTranslation() {
    class Translator : public QTranslator {
    public:
        QString translate(const char *context, const char *source, const char *disambiguation, int) const override {
            if (QByteArray(context) == "SettingsDialog" && QByteArray(source) == "Settings")
                return QStringLiteral("Einstellungen");
            (void)disambiguation;
            return QString();
        }
        bool isEmpty() const override { return false; }
    } translator;
    QCoreApplication::installTranslator(&translator);
    QUiLoader loader;
    QWidget *form = loadForm(loader, QStringLiteral("dialog.ui"));
    CHECK(form && form->windowTitle() == QLatin1String("Einstellungen"));
    delete form;
    loader.setTranslationEnabled(false);
    form = loadForm(loader, QStringLiteral("dialog.ui"));
    CHECK(form && form->windowTitle() == QLatin1String("Settings"));
    delete form;
    QCoreApplication::removeTranslator(&translator);
}

#ifdef NT_TEST_DESIGNER_PLUGIN_DIR
static void testPlugins() {
    QUiLoader loader;
    CHECK(!loader.availableWidgets().contains(QStringLiteral("TestGauge")));
    loader.addPluginPath(QStringLiteral(NT_TEST_DESIGNER_PLUGIN_DIR));
    CHECK(loader.pluginPaths() == QStringList{QStringLiteral(NT_TEST_DESIGNER_PLUGIN_DIR)});
    CHECK(loader.availableWidgets().contains(QStringLiteral("TestGauge")) &&
          loader.availableWidgets().contains(QStringLiteral("TestPanel")));
    QWidget *gauge = loader.createWidget(QStringLiteral("TestGauge"), nullptr, QStringLiteral("g"));
    CHECK(gauge && gauge->objectName() == QLatin1String("g") && gauge->property("level").toInt() == 7);
    delete gauge;
    QByteArray ui = R"(<ui version="4.0"><class>F</class><widget class="QWidget" name="F">
  <widget class="TestGauge" name="gauge"><property name="level"><number>42</number></property></widget>
  <widget class="TestPanel" name="panel"><widget class="QLabel" name="inside"/></widget>
 </widget></ui>)";
    QBuffer buffer(&ui);
    buffer.open(QIODevice::ReadOnly);
    std::unique_ptr<QWidget> form(loader.load(&buffer));
    CHECK(form && form->findChild<QWidget *>(QStringLiteral("gauge")) &&
          form->findChild<QWidget *>(QStringLiteral("gauge"))->property("level").toInt() == 42);
    CHECK(form &&
          form->findChild<QWidget *>(QStringLiteral("inside"))->parentWidget()->objectName() == QLatin1String("panel"));
    loader.clearPluginPaths();
    CHECK(!loader.availableWidgets().contains(QStringLiteral("TestGauge")));
    // A folder without plugins adds nothing.
    QUiLoader other;
    other.addPluginPath(QStringLiteral("/nonexistent"));
    CHECK(!other.availableWidgets().contains(QStringLiteral("TestGauge")));
}
#endif

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testDomRoundTrip();
    testDialog();
    testMainWindow();
    testLoaderApi();
    testErrors();
    testTranslation();
#ifdef NT_TEST_DESIGNER_PLUGIN_DIR
    testPlugins();
#endif
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("ui tools: all passed\n");
    return 0;
}
