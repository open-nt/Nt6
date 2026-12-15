import QtQuick
import QtQuick.Controls

Page {
    title: qsTr("Settings")
    readonly property var units: [QT_TR_NOOP("Pieces"), QT_TR_NOOP("Boxes"), QT_TR_NOOP("Pallets")]

    Column {
        CheckBox {
            text: qsTr("Warn when stock is low")
        }
        //% "Reorder level"
        Label { text: qsTrId("settings-reorder-level") }
        ComboBox {
            model: units.map(u => qsTranslate("Settings", u))
        }
        Label {
            text: `${qsTr("Unit")}: ${units[0]}`
        }
    }
}
