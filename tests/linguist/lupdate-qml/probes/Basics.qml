import QtQuick
import "util.js" as Util

Item {
    id: root
    //: A comment for the translator
    //~ Key Value
    property string a: qsTr("Hello")
    property string b: qsTr("Hello", "disamb")
    property string c: qsTr("%n file(s)", "", count)
    property string d: qsTranslate("Other", "In other")
    property string e: qsTranslate("Other", "In other", "dis", 3)
    //% "Id source"
    property string f: qsTrId("my-id")
    property string g: QT_TR_NOOP("noop")
    property string h: QT_TRANSLATE_NOOP("Ctx", "translate noop")
    property string i: QT_TRID_NOOP("noop-id")
    property string j: qsTr("con" + "cat")
    property string k: qsTr('single \'quoted\'')
    property string l: qsTr("esc \"x\" \n \t é é")
    property string m: qsTr(someVar)
    function f2() { return qsTr("in function") }
    Text { text: qsTr("nested") }
}
