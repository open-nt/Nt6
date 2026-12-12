// MIT License - see LICENSE
#include <QObject>

class Panel : public QObject {
    Q_OBJECT
    void build() {
        tr("plain tr");
        myTr("tr by another name");
        this->myTr("through an arrow");
        //% "ignored"
        myTr("with a source");
        translate("Shared", "plain translate");
        findMessage("Finder", "found", "comment");
        qsTr("qsTr is not C++");
        TRN("Noop", "translate noop by another name");
    }
};

class Plain {
    MY_DECLARE(PlainContext)
public:
    void build();
};

void Plain::build() { tr("declared"); }

const char *const kTexts[] = {NOOPX("noop by another name"), IDN("noop.id")};
