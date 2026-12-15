import QtQuick
Item {
    property string a: qsTr("hex \x41 nul \0 brace \u{1F600} cont \
inued")
    property string b: "qsTr('inside string')"
    property string c: obj.qsTr("member call")
    property string d: myqsTr("prefixed")
    //: comment far away

    property string e: qsTr("after blank")
    //: consumed?
    property int f: 3
    property string g: qsTr("after code")
    //% "line one"
    //% "line two"
    property string h: qsTrId("two-percent")
    //~ K1 V1
    //~ K2 V2
    property string i: qsTr("two extras")
    // TRANSLATOR QmlCtx qml translator comment
    property string j: qsTr("x", "", n) + qsTr("y")
}
