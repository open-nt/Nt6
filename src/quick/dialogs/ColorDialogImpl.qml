// MIT License - see LICENSE
// The user interface of ColorDialog: hue, saturation, value and alpha sliders, the colour as text and a swatch.
import QtQuick
import QtQuick.Controls

Dialog {
    id: root
    property QtObject dialog
    property real hue: 0
    property bool syncing: false
    readonly property bool showAlpha: dialog ? (dialog.options & 1) !== 0 : false
    objectName: "ntColorDialog"
    title: dialog ? dialog.title : ""
    modal: true
    standardButtons: dialog && (dialog.options & 2) ? Dialog.NoButton : Dialog.Ok | Dialog.Cancel
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: 320

    function load() {
        syncing = true
        var h = dialog.ntHue()
        if (h >= 0)
            hue = h
        hueSlider.value = hue
        saturationSlider.value = dialog.ntSaturation()
        valueSlider.value = dialog.ntValue()
        alphaSlider.value = dialog.ntAlpha()
        hexField.text = dialog.ntText()
        syncing = false
    }

    function store() {
        if (syncing || !dialog)
            return
        hue = hueSlider.value
        dialog.ntSetHsva(hueSlider.value, saturationSlider.value, valueSlider.value, alphaSlider.value)
        syncing = true
        hexField.text = dialog.ntText()
        syncing = false
    }

    onAboutToShow: load()
    onAccepted: { if (dialog) dialog.accept() }
    onRejected: { if (dialog) dialog.reject() }

    Column {
        spacing: 6
        width: root.availableWidth
        Rectangle {
            objectName: "swatch"
            width: parent.width
            height: 48
            radius: 4
            border.color: "#808080"
            color: root.dialog ? root.dialog.ntCurrent : "white"
        }
        Label { text: qsTr("Hue") }
        Slider { id: hueSlider; objectName: "hue"; width: parent.width; from: 0; to: 1; onValueChanged: root.store() }
        Label { text: qsTr("Saturation") }
        Slider { id: saturationSlider; objectName: "saturation"; width: parent.width; from: 0; to: 1; onValueChanged: root.store() }
        Label { text: qsTr("Value") }
        Slider { id: valueSlider; objectName: "value"; width: parent.width; from: 0; to: 1; onValueChanged: root.store() }
        Label { text: qsTr("Alpha"); visible: root.showAlpha }
        Slider {
            id: alphaSlider; objectName: "alpha"; width: parent.width; from: 0; to: 1; value: 1
            visible: root.showAlpha; onValueChanged: root.store()
        }
        TextField {
            id: hexField
            objectName: "hex"
            width: parent.width
            onEditingFinished: { if (!root.syncing && root.dialog.ntSetText(text)) root.load() }
        }
    }
}
