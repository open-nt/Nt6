// MIT License - see LICENSE
//
// Tests for ntuic: the headers it makes from tests/ui (through nt_wrap_ui) build the same widget tree with setupUi()
// as QUiLoader builds from the form at run time.
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtUiTools/QtUiTools>
#include <QtWidgets/QtWidgets>

#include "ui_dialog.h"
#include "ui_mainwindow.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

// Describes an object and everything below it: class, name, the readable properties that differ from nothing, layouts.
static void dump(const QObject *o, int depth, QStringList &out) {
    QString line = QString(depth * 2, QLatin1Char(' ')) + QString::fromLatin1(o->metaObject()->className()) +
                   QLatin1Char(' ') + o->objectName();
    const QMetaObject *mo = o->metaObject();
    for (int i = 0; i < mo->propertyCount(); ++i) {
        const QMetaProperty p = mo->property(i);
        const QString name = QString::fromLatin1(p.name());
        if (name == QLatin1String("objectName") || name == QLatin1String("geometry") || name == QLatin1String("pos") ||
            name == QLatin1String("size") || name == QLatin1String("rect") || name == QLatin1String("sizeHint") ||
            name == QLatin1String("minimumSizeHint") || name == QLatin1String("frameGeometry") ||
            name == QLatin1String("normalGeometry") || name == QLatin1String("x") || name == QLatin1String("y") ||
            name == QLatin1String("width") || name == QLatin1String("height") ||
            name == QLatin1String("childrenRect") || name == QLatin1String("childrenRegion") ||
            name == QLatin1String("focus") || name == QLatin1String("visible") ||
            name == QLatin1String("windowOpacity"))
            continue;
        const QVariant v = p.read(o);
        if (v.isValid() && v.canConvert<QString>())
            line += QLatin1Char(' ') + name + QLatin1Char('=') + v.toString();
    }
    out << line;
    const QList<QObject *> kids = o->children();
    for (const QObject *k : kids)
        dump(k, depth + 1, out);
    if (const auto *w = qobject_cast<const QWidget *>(o)) {
        if (const QLayout *l = w->layout()) {
            QStringList items;
            for (int i = 0; i < l->count(); ++i) {
                QLayoutItem *it = l->itemAt(i);
                items << (it->widget()       ? it->widget()->objectName()
                          : it->spacerItem() ? QStringLiteral("spacer")
                                             : QStringLiteral("layout"));
            }
            out << QString((depth + 1) * 2, QLatin1Char(' ')) + QStringLiteral("layout items: ") +
                       items.join(QLatin1Char(','));
        }
    }
}

static QWidget *load(const char *name) {
    QUiLoader loader;
    QFile f(QStringLiteral(NT_UI_DIR "/") + QString::fromLatin1(name));
    CHECK(f.open(QIODevice::ReadOnly));
    return loader.load(&f);
}

static void compare(QWidget *generated, QWidget *loaded, const char *what) {
    CHECK(generated && loaded);
    if (!generated || !loaded)
        return;
    QStringList a, b;
    dump(generated, 0, a);
    dump(loaded, 0, b);
    CHECK(a.size() > 15);
    CHECK(a.size() == b.size());
    for (qsizetype i = 0; i < std::min(a.size(), b.size()); ++i) {
        if (a.at(i) != b.at(i)) {
            std::printf("%s differs at line %lld\n  ntuic : %s\n  loader: %s\n", what, static_cast<long long>(i),
                        qPrintable(a.at(i)), qPrintable(b.at(i)));
            ++g_failures;
            break;
        }
    }
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);

    QDialog dialog;
    Ui::SettingsDialog ui;
    ui.setupUi(&dialog);
    CHECK(ui.nameEdit && ui.levelCombo && ui.tabs);
    CHECK(ui.modeGroup && ui.optionGroup);
    CHECK(ui.radioA->group() == ui.modeGroup || ui.radioA->group() == ui.optionGroup);
    CHECK(ui.nameLabel->buddy() == ui.nameEdit);
    QWidget *loadedDialog = load("dialog.ui");
    compare(&dialog, loadedDialog, "dialog.ui");
    delete loadedDialog;

    QMainWindow window;
    Ui::MainWindow mw;
    mw.setupUi(&window);
    CHECK(window.centralWidget());
    QWidget *loadedWindow = load("mainwindow.ui");
    compare(&window, loadedWindow, "mainwindow.ui");
    delete loadedWindow;

    // retranslateUi can run again.
    ui.retranslateUi(&dialog);

    std::printf(g_failures ? "%d failure(s)\n" : "all uic tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
