.pragma library
// TRANSLATOR UtilCtx A comment for the context
function greet() {
    //: js comment
    return qsTr("From js");
}
var x = qsTranslate("JsCtx", "translated in js");
var y = QT_TR_NOOP("js noop");
var t = `template`;
var z = qsTr(`template literal`);
