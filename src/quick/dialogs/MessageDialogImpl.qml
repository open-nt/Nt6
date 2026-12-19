// MIT License - see LICENSE
// The user interface of MessageDialog: the texts above a row of standard buttons.
import QtQuick
import QtQuick.Controls

Dialog {
    id: root
    property QtObject dialog
    objectName: "ntMessageDialog"
    title: dialog ? dialog.title : ""
    modal: true
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(parent ? parent.width - 24 : 400, Math.max(280, texts.implicitWidth + leftPadding + rightPadding))

    Column {
        id: texts
        spacing: 8
        width: root.availableWidth
        Label {
            objectName: "text"
            width: parent.width
            text: root.dialog ? root.dialog.text : ""
            wrapMode: Text.WordWrap
            font.bold: true
        }
        Label {
            objectName: "informativeText"
            width: parent.width
            visible: text.length > 0
            text: root.dialog ? root.dialog.informativeText : ""
            wrapMode: Text.WordWrap
        }
        Label {
            objectName: "detailedText"
            width: parent.width
            visible: text.length > 0
            text: root.dialog ? root.dialog.detailedText : ""
            wrapMode: Text.WordWrap
            opacity: 0.8
        }
    }

    footer: DialogButtonBox {
        id: box
        objectName: "buttonBox"
        standardButtons: root.dialog ? root.dialog.buttons : 0
        onClicked: (button) => root.dialog.ntButtonClicked(box, button)
    }

    onRejected: { if (dialog) dialog.reject() }
}
