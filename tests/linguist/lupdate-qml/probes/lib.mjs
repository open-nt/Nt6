export function f() { return qsTr("from mjs"); }
var r = /qsTr\("not me"\)/g;
var s = 4 / 2 / qsTr("after div").length;
var t = `x ${qsTr("in template")} y`;
