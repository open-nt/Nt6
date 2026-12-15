import QtQuick
Item {
    //: c1
    property int f: 3 +
        4 +
        5
    property string a: QT_TR_NOOP("noop", "dis")
    property string b: QT_TRANSLATE_NOOP("C", "tn", "dis2")
    property string c: qsTranslate(ctxVar, "x")
    property string d: qsTranslate("C", someVar)
    property string e: qsTrId(idVar)
    property string g: qsTr("x", someVar)
    property string h: qsTr("h", "dis", 1, 2)
    property string i: qsTrId("idn", n, extra)
    property string j: QT_TRID_NOOP("tid", "two")
    property string k: qsTr("k").arg(qsTr("inner"))
    property string l: Qt.qsTr("Qt dot")
    property string m: qsTr(("paren"))
    property string n2: qsTr("a" + "b" + "c")
    property string o: qsTr("o" + 'p' + `q`)
    property string p: qsTr(`tmpl ${x}`)
}
