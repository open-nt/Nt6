// MIT License - see LICENSE
// Definitions out of their classes, through a using directive.
#include "dialog.hxx"

using namespace Editor;

QString Dialog::files(int n) const
{
    //: The number of files that were found
    return tr("%n file(s) found", "", n);
}

QString Dialog::openFile() const
{
    return tr("Open the files");
}

/*
    TRANSLATOR Editor::Dialog

    Settings of the editor.
*/

QString saveText()
{
    return QCoreApplication::translate("Editor::Dialog", "Save the file");
}

template <typename T>
class Holder : public QObject {
    Q_OBJECT
public:
    QString describe() const { return tr("Holds a value"); }
};
