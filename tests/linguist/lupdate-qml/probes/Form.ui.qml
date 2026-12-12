import QtQuick
Item {
    property string a: qsTr()
    property string b: qsTr("x", 5)
    property string c: qsTr("y", "d", "notnum")
    property string d: qsTranslate("OnlyCtx")
    property string e: qsTrId()
    property string f: qsTrId("numid", 3)
    property string g: qsTr("multi"
                            + " line")
    property string h: qsTr(
        "late string")
    /*: block extra */
    property string i: qsTr("block comment")
    //: first line
    //: second line
    property string j: qsTr("two comment lines")
    //= meta-id
    property string k: qsTr("meta")
    property string l: QT_TRANSLATE_NOOP3("C3", "noop3", "dis3")
    property string m: QT_TR_N_NOOP("tr n noop")
    property string n: QT_TRANSLATE_N_NOOP("CN", "translate n noop")
    property string o: qsTr("a" + someVar)
    property string p: qsTr("repeat")
    property string q: qsTr("repeat")
}
