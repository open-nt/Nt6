qsTr("plain qsTr");
myQsTr("qsTr by another name");
tr("tr is not a script function");
myQsTr();
myTrans("Ctx");
myTrans("Ctx", "translate by another name");
myQsTr(`template ${x}`);
//% "ignored"
myQsTr("with a source");
var n = QT_TR_NOOP("noop");
