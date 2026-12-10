// MIT License - see LICENSE
// The main file of the ntlupdate fixture: the forms of "Writing Source Code for Translation".
#include "dialog.hxx"

#define GREETING "Hello from a macro"

static const char *const colours[] = {
    QT_TRANSLATE_NOOP("Colours", "Red"),
    QT_TRANSLATE_NOOP("Colours", "Green"),
    QT_TRANSLATE_NOOP3("Colours", "Orange", "the fruit"),
};

static const char *idBased[] = {
    //% "Welcome to the editor"
    QT_TRID_NOOP("editor.welcome"),
};

class MainWindow : public QObject {
    Q_OBJECT
public:
    void build();
    QString status(int count) const;
};

void MainWindow::build()
{
    tr("File");
    tr("Open", "menu");
    tr("Open", "button");
    //: Shown in the title bar
    //~ Context Main window
    tr("Untitled");
    tr("Tab\tand \"quotes\"");
    tr(R"(A raw "string")");
    tr("Two " "pieces");
    auto later = [this] { return tr("From a lambda"); };
    later();
    tr(GREETING);
    //% "Quit the editor"
    qtTrId("editor.quit");
    //= editor.close
    tr("Close");
    QT_TR_NOOP("Marked only");
}

QString MainWindow::status(int count) const
{
    return tr("%n item(s) selected", nullptr, count);
}

static QString orphan()
{
    return QObject::tr("Without a class");
}

class NoMacro : public QObject {
public:
    QString text() { return tr("Lacks the macro"); }
};
