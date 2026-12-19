// MIT License - see LICENSE
// The user interface of FolderDialog: the folder and the folders in it.
import QtQuick
import QtQuick.Controls

Dialog {
    id: root
    property QtObject dialog
    property var entries: []
    objectName: "ntFolderDialog"
    title: dialog ? dialog.title : ""
    modal: true
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(parent ? parent.width - 24 : 480, 480)

    function refresh() {
        if (!dialog)
            return
        folderField.text = dialog.ntFolderPath()
        entries = dialog.ntEntries(true, [])
    }

    onAboutToShow: refresh()
    onRejected: { if (dialog) dialog.reject() }

    Connections {
        target: root.dialog
        function onCurrentFolderChanged() { root.refresh() }
    }

    Column {
        spacing: 6
        width: root.availableWidth
        Row {
            spacing: 6
            width: parent.width
            Button { id: upButton; objectName: "up"; text: qsTr("Up"); onClicked: root.dialog.ntUp() }
            TextField {
                id: folderField
                objectName: "folder"
                width: parent.width - upButton.width - parent.spacing
                onEditingFinished: { if (!root.dialog.ntSetFolderPath(text)) text = root.dialog.ntFolderPath() }
            }
        }
        ListView {
            id: entryList
            objectName: "entries"
            width: parent.width
            height: 200
            clip: true
            model: root.entries
            delegate: ItemDelegate {
                width: entryList.width
                text: modelData.name + "/"
                onClicked: root.dialog.ntEnter(modelData.url)
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "accept"
            text: root.dialog && root.dialog.acceptLabel.length > 0 ? root.dialog.acceptLabel : qsTr("Choose")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        Button {
            objectName: "reject"
            text: root.dialog && root.dialog.rejectLabel.length > 0 ? root.dialog.rejectLabel : qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        onAccepted: root.dialog.accept()
        onRejected: root.dialog.reject()
    }
}
