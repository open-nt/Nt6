// MIT License - see LICENSE
// The user interface of FileDialog: the folder, its entries, the name of the file and the name filters.
import QtQuick
import QtQuick.Controls

Dialog {
    id: root
    property QtObject dialog
    property var entries: []
    readonly property bool saving: dialog ? dialog.fileMode === 2 : false
    readonly property bool multiple: dialog ? dialog.fileMode === 1 : false
    objectName: "ntFileDialog"
    title: dialog ? dialog.title : ""
    modal: true
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(parent ? parent.width - 24 : 480, 480)

    function refresh() {
        if (!dialog)
            return
        folderField.text = dialog.ntFolderPath()
        entries = dialog.ntEntries(false, dialog.ntPatterns(dialog.ntFilterIndex))
        nameField.text = dialog.ntCurrentNames().join(" ")
    }

    function choose(entry) {
        if (entry.folder) {
            dialog.ntEnter(entry.url)
            return
        }
        var names = dialog.ntCurrentNames()
        if (multiple) {
            var at = names.indexOf(entry.name)
            if (at >= 0)
                names.splice(at, 1)
            else
                names.push(entry.name)
        } else {
            names = [entry.name]
        }
        dialog.ntSetCurrentNames(names)
        nameField.text = names.join(" ")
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
                text: modelData.folder ? modelData.name + "/" : modelData.name
                highlighted: root.dialog.ntCurrentNames().indexOf(modelData.name) >= 0
                onClicked: root.choose(modelData)
            }
        }
        TextField {
            id: nameField
            objectName: "name"
            width: parent.width
            placeholderText: root.saving ? qsTr("File name") : ""
            onTextEdited: root.dialog.ntSetCurrentNames(root.multiple ? text.split(" ") : [text])
        }
        ComboBox {
            objectName: "filters"
            width: parent.width
            visible: root.dialog ? root.dialog.nameFilters.length > 0 : false
            model: root.dialog ? root.dialog.nameFilters : []
            currentIndex: root.dialog ? root.dialog.ntFilterIndex : 0
            onActivated: (index) => { root.dialog.ntFilterIndex = index; root.refresh() }
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: "accept"
            text: root.dialog && root.dialog.acceptLabel.length > 0 ? root.dialog.acceptLabel
                                                                    : (root.saving ? qsTr("Save") : qsTr("Open"))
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
