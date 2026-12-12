import QtQuick
import QtQuick.Controls
import "util.js" as Util

ApplicationWindow {
    id: window
    width: 640
    height: 480
    visible: true
    //: The title of the main window
    title: qsTr("Inventory")

    property int count: 0
    property string summary: qsTr("%n item(s) in stock", "", count)

    header: ToolBar {
        Row {
            ToolButton {
                text: qsTr("&Add")
                onClicked: window.count++
            }
            ToolButton {
                text: qsTr("&Remove", "item")
                enabled: window.count > 0
                onClicked: {
                    window.count--
                    //~ Severity low
                    status.text = qsTr("Removed one item")
                }
            }
        }
    }

    Label {
        id: status
        anchors.centerIn: parent
        text: Util.greeting(window.count)
    }

    Settings {
        id: settings
    }

    Component.onCompleted: {
        // TRANSLATOR Inventory The window that lists the stock
        console.log(qsTranslate("Log", "Started with %1 items").arg(count))
    }
}
