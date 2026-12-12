.pragma library

// The greeting on the main window.
function greeting(count) {
    if (count === 0)
        return qsTr("The store is empty");
    //: %1 is a number
    return qsTr("Welcome back, %1 items wait").arg(count);
}

var labels = {
    "small": QT_TRANSLATE_NOOP("Sizes", "Small"),
    "large": QT_TRANSLATE_NOOP("Sizes", "Large")
};

function farewell() {
    return qsTr("Goodbye");
}
