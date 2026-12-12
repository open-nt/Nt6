import QtQuick
import QtQuick.Controls

Item {
    property alias okButton: ok
    Button {
        id: ok
        text: qsTr("OK")
    }
    Button {
        text: qsTr("Cancel")
    }
}
