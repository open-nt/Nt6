// MIT License - see LICENSE
// The user interface of FontDialog: a list of families, the size and style, and a sample.
import QtQuick
import QtQuick.Controls

Dialog {
    id: root
    property QtObject dialog
    property bool syncing: false
    objectName: "ntFontDialog"
    title: dialog ? dialog.title : ""
    modal: true
    standardButtons: dialog && (dialog.options & 1) ? Dialog.NoButton : Dialog.Ok | Dialog.Cancel
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(parent ? parent.width - 24 : 420, 420)

    function load() {
        syncing = true
        var families = dialog.ntFamilies
        familyList.currentIndex = families.indexOf(dialog.ntFamily())
        sizeBox.value = dialog.ntPointSize()
        boldBox.checked = dialog.ntBold()
        italicBox.checked = dialog.ntItalic()
        syncing = false
    }

    function store() {
        if (syncing || !dialog)
            return
        var family = familyList.currentIndex >= 0 ? dialog.ntFamilies[familyList.currentIndex] : ""
        dialog.ntSetFont(family, sizeBox.value, boldBox.checked, italicBox.checked)
    }

    onAboutToShow: load()
    onAccepted: { if (dialog) dialog.accept() }
    onRejected: { if (dialog) dialog.reject() }

    Column {
        spacing: 6
        width: root.availableWidth
        ListView {
            id: familyList
            objectName: "families"
            width: parent.width
            height: 160
            clip: true
            model: root.dialog ? root.dialog.ntFamilies : []
            delegate: ItemDelegate {
                width: familyList.width
                text: modelData
                highlighted: ListView.isCurrentItem
                onClicked: { familyList.currentIndex = index; root.store() }
            }
        }
        Row {
            spacing: 8
            SpinBox { id: sizeBox; objectName: "size"; from: 1; to: 512; value: 12; onValueChanged: root.store() }
            CheckBox { id: boldBox; objectName: "bold"; text: qsTr("Bold"); onCheckedChanged: root.store() }
            CheckBox { id: italicBox; objectName: "italic"; text: qsTr("Italic"); onCheckedChanged: root.store() }
        }
        Label {
            objectName: "sample"
            width: parent.width
            height: 48
            clip: true
            text: qsTr("The quick brown fox jumps over the lazy dog")
            font: root.dialog ? root.dialog.currentFont : Qt.font({})
        }
    }
}
