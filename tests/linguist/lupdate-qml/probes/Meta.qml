import QtQuick
Item {
    //: c1
    property int f: 3

    property string a: qsTr("a1") + qsTr("a2") //: trailing
    property string b: qsTr("b")
    //: c3
    Text {
        text: qsTr("in text")
    }
    function g() {
        //: c4
        var v = 1;
        return qsTr("after var")
    }
    function h() {
        var w = qsTr("w1") /*: mid */ + qsTr("w2")
    }
    //: c5
    signal s()
    property string z: qsTr("z")
    //: at end
}
