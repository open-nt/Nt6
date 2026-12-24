// MIT License - see LICENSE
//
// Tests for the QML classes for C++: QQmlPropertyMap read and written from bindings, QQmlListReference on list
// properties, QQmlExpression in contexts and scopes and with notifications, QQmlScriptString properties and
// their literals, and the arithmetic and comparisons of QJSPrimitiveValue.
#include <QtCore/qcoreapplication.h>
#include <QtQml/QtQml>

#include "qml_cpp_classes.h"

#include <cmath>
#include <cstdio>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QObject *make(QQmlEngine &engine, const char *qml) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///test.qml")));
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static void testPropertyMap() {
    QQmlEngine engine;
    QQmlPropertyMap map;
    map.insert(QStringLiteral("title"), QStringLiteral("Report"));
    map.insert(QVariantHash{{QStringLiteral("pages"), 12}});
    CHECK(map.count() == 2 && map.size() == 2 && !map.isEmpty());
    CHECK(map.keys() == (QStringList{QStringLiteral("title"), QStringLiteral("pages")}));
    CHECK(map.contains(QStringLiteral("pages")) && !map.contains(QStringLiteral("missing")));
    CHECK(map[QStringLiteral("pages")].toInt() == 12);
    engine.rootContext()->setContextProperty(QStringLiteral("settings"), &map);
    std::unique_ptr<QObject> root(make(engine, R"QML(
import QtQml 2.15
QtObject {
    property string label: settings.title + " (" + settings.pages + ")"
    property bool hasPages: "pages" in settings
    function write(v) { settings.pages = v }
}
)QML"));
    CHECK(root);
    if (!root)
        return;
    CHECK(root->property("label").toString() == QStringLiteral("Report (12)"));
    map.insert(QStringLiteral("pages"), 20);
    CHECK(root->property("label").toString() == QStringLiteral("Report (20)"));
    map.clear(QStringLiteral("title"));
    CHECK(map.contains(QStringLiteral("title")) && !map.value(QStringLiteral("title")).isValid());
    CHECK(root->property("label").toString() == QStringLiteral("undefined (20)"));
    map.insert(QStringLiteral("title"), QStringLiteral("Book"));

    // Writes from QML go through updateValue() and emit valueChanged().
    QString changedKey;
    QVariant changedValue;
    QObject::connect(&map, &QQmlPropertyMap::valueChanged, [&](const QString &key, const QVariant &value) {
        changedKey = key;
        changedValue = value;
    });
    QQmlExpression(QQmlEngine::contextForObject(root.get()), root.get(), QStringLiteral("write(33)")).evaluate();
    CHECK(map.value(QStringLiteral("pages")).toInt() == 33);
    CHECK(changedKey == QStringLiteral("pages") && changedValue.toInt() == 33);
    CHECK(root->property("label").toString() == QStringLiteral("Book (33)"));

    // Keys that name members are refused, and a frozen map takes no new keys.
    map.insert(QStringLiteral("valueChanged"), 1);
    map.insert(QStringLiteral("objectName"), 1);
    CHECK(!map.contains(QStringLiteral("valueChanged")) && !map.contains(QStringLiteral("objectName")));
    map.freeze();
    map.insert(QStringLiteral("late"), 1);
    CHECK(!map.contains(QStringLiteral("late")));
    map.insert(QStringLiteral("pages"), 1);
    CHECK(map.value(QStringLiteral("pages")).toInt() == 1);

    // A subclass checks what QML writes.
    PositiveMap positive;
    positive.insert(QStringLiteral("size"), 4);
    engine.rootContext()->setContextProperty(QStringLiteral("positive"), &positive);
    std::unique_ptr<QObject> other(make(engine, R"QML(
import QtQml 2.15
QtObject {
    property int size: positive.size
    function write(v) { positive.size = v }
}
)QML"));
    CHECK(other && other->property("size").toInt() == 4);
    if (other) {
        QQmlExpression(QQmlEngine::contextForObject(other.get()), other.get(), QStringLiteral("write(-3)")).evaluate();
        CHECK(positive.value(QStringLiteral("size")).toInt() == 4);
        QQmlExpression(QQmlEngine::contextForObject(other.get()), other.get(), QStringLiteral("write(9)")).evaluate();
        CHECK(positive.value(QStringLiteral("size")).toInt() == 9 && other->property("size").toInt() == 9);
    }
}

static void testListReference() {
    Shelf shelf;
    QQmlListReference invalid;
    CHECK(!invalid.isValid() && invalid.count() == 0 && !invalid.append(&shelf));
    CHECK(!QQmlListReference(&shelf, "missing").isValid());
    CHECK(!QQmlListReference(&shelf, "count").isValid());

    QQmlListReference books(&shelf, "books");
    CHECK(books.isValid() && books.object() == &shelf);
    CHECK(books.canAppend() && books.canAt() && books.canClear() && books.canCount() && books.canReplace() &&
          books.canRemoveLast() && books.isManipulable() && books.isReadable());
    Book a;
    Book b;
    QObject notABook;
    CHECK(books.append(&a) && books.append(&b) && books.count() == 2 && books.size() == 2);
    CHECK(books.at(0) == &a && books.at(1) == &b && books.at(2) == nullptr && books.at(-1) == nullptr);
    CHECK(books.listElementType() == &Book::staticMetaObject);
    CHECK(!books.append(&notABook));
    CHECK(books.replace(0, &b) && shelf.m_books.at(0) == &b);
    CHECK(!books.replace(5, &a));
    CHECK(books.removeLast() && books.count() == 1);
    CHECK(books.clear() && books.count() == 0);

    // The list from QQmlProperty::read(), and copies through QVariant.
    const QQmlListReference fromVariant(QQmlProperty::read(&shelf, QStringLiteral("things")));
    CHECK(fromVariant.isValid() && fromVariant.listElementType() == &QObject::staticMetaObject);
    CHECK(QQmlListReference(QVariant::fromValue(fromVariant)) == fromVariant);
    CHECK(fromVariant != books);

    // replace() and removeLast() rebuilt from append, count, at and clear.
    QObject x;
    QObject y;
    QObject z;
    CHECK(fromVariant.append(&x) && fromVariant.append(&y) && fromVariant.append(&z));
    CHECK(fromVariant.canReplace() && fromVariant.canRemoveLast());
    CHECK(fromVariant.replace(1, &z) && shelf.m_things == (QList<QObject *>{&x, &z, &z}));
    CHECK(fromVariant.removeLast() && shelf.m_things == (QList<QObject *>{&x, &z}));

    // A reference is invalid once its object is gone.
    auto *gone = new Shelf;
    const QQmlListReference dangling(gone, "books");
    CHECK(dangling.isValid());
    delete gone;
    CHECK(!dangling.isValid() && dangling.object() == nullptr && dangling.count() == 0);
}

static void testExpression() {
    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("offset"), 5);
    std::unique_ptr<QObject> root(make(engine, R"QML(
import QtQml 2.15
QtObject {
    id: top
    property int width: 10
    property QtObject inner: QtObject { id: child; property int depth: 3 }
}
)QML"));
    CHECK(root);
    if (!root)
        return;
    QQmlContext *ctx = QQmlEngine::contextForObject(root.get());
    CHECK(ctx);

    QQmlExpression e(ctx, root.get(), QStringLiteral("width * 2 + offset"));
    CHECK(e.engine() == &engine && e.context() == ctx && e.scopeObject() == root.get());
    bool undefined = true;
    CHECK(e.evaluate(&undefined).toInt() == 25 && !undefined && !e.hasError());
    CHECK(QQmlExpression(ctx, root.get(), QStringLiteral("child.depth + top.width")).evaluate().toInt() == 13);
    CHECK(QQmlExpression(ctx, nullptr, QStringLiteral("offset * 2")).evaluate().toInt() == 10);

    // A body of statements that returns its value.
    CHECK(QQmlExpression(ctx, root.get(), QStringLiteral("var a = width; return a + 1")).evaluate().toInt() == 11);

    // undefined, errors and clearError().
    QQmlExpression u(ctx, root.get(), QStringLiteral("undefined"));
    u.evaluate(&undefined);
    CHECK(undefined && !u.hasError());
    QQmlExpression bad(ctx, root.get(), QStringLiteral("noSuchName + 1"));
    bad.setSourceLocation(QStringLiteral("file:///where.qml"), 7, 3);
    CHECK(bad.sourceFile() == QStringLiteral("file:///where.qml") && bad.lineNumber() == 7 && bad.columnNumber() == 3);
    bad.evaluate(&undefined);
    CHECK(undefined && bad.hasError() && bad.error().line() == 7);
    CHECK(bad.error().description().contains(QStringLiteral("noSuchName")));
    CHECK(bad.error().url() == QUrl(QStringLiteral("file:///where.qml")));
    bad.clearError();
    CHECK(!bad.hasError());
    QQmlExpression syntax(ctx, root.get(), QStringLiteral("1 +* 2"));
    syntax.evaluate();
    CHECK(syntax.hasError());
    QQmlExpression empty;
    empty.evaluate(&undefined);
    CHECK(undefined && empty.hasError() && empty.engine() == nullptr);

    // setExpression() compiles again.
    e.setExpression(QStringLiteral("width - 1"));
    CHECK(e.expression() == QStringLiteral("width - 1") && e.evaluate().toInt() == 9);

    // Notifications: valueChanged() when what the last evaluation read changes.
    QQmlExpression watched(ctx, root.get(), QStringLiteral("width + child.depth"));
    int changes = 0;
    QObject::connect(&watched, &QQmlExpression::valueChanged, [&] { ++changes; });
    CHECK(watched.evaluate().toInt() == 13);
    root->setProperty("width", 20);
    CHECK(changes == 0); // not watching
    watched.setNotifyOnValueChanged(true);
    CHECK(watched.notifyOnValueChanged());
    CHECK(watched.evaluate().toInt() == 23);
    root->setProperty("width", 30);
    CHECK(changes == 1 && watched.evaluate().toInt() == 33);
    root->property("inner").value<QObject *>()->setProperty("depth", 4);
    CHECK(changes == 2 && watched.evaluate().toInt() == 34);
    watched.setNotifyOnValueChanged(false);
    root->setProperty("width", 1);
    CHECK(changes == 2);

    // C++ properties with NOTIFY signals, and context properties.
    Rule rule;
    rule.setLimit(2);
    engine.rootContext()->setContextProperty(QStringLiteral("rule"), &rule);
    QQmlExpression cpp(engine.rootContext(), nullptr, QStringLiteral("rule.limit * offset"));
    cpp.setNotifyOnValueChanged(true);
    int cppChanges = 0;
    QObject::connect(&cpp, &QQmlExpression::valueChanged, [&] { ++cppChanges; });
    CHECK(cpp.evaluate().toInt() == 10);
    rule.setLimit(3);
    CHECK(cppChanges == 1 && cpp.evaluate().toInt() == 15);
    engine.rootContext()->setContextProperty(QStringLiteral("offset"), 6);
    CHECK(cppChanges >= 2 && cpp.evaluate().toInt() == 18);

    // An expression outlives its engine without harm.
    auto *other = new QQmlEngine;
    auto *late = new QQmlExpression(other->rootContext(), nullptr, QStringLiteral("1 + 1"));
    late->setNotifyOnValueChanged(true);
    CHECK(late->evaluate().toInt() == 2);
    delete other;
    late->evaluate(&undefined);
    CHECK(undefined && late->hasError());
    delete late;
}

static void testScriptString() {
    qmlRegisterType<Rule>("Test.Cpp", 1, 0, "Rule");
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
import QtQml 2.15
import Test.Cpp 1.0
QtObject {
    id: top
    property int count: 4
    property Rule check: Rule { limit: 3; when: top.count > limit }
    property Rule text: Rule { when: "a \"quoted\"\n line" }
    property Rule number: Rule { when: -2.5e1 }
    property Rule yes: Rule { when: true }
    property Rule none: Rule { when: null }
    property Rule nothing: Rule { when: undefined }
}
)QML"));
    CHECK(root);
    if (!root)
        return;
    auto rule = [&](const char *name) { return root->property(name).value<QObject *>(); };
    auto *check = qobject_cast<Rule *>(rule("check"));
    CHECK(check);
    if (!check)
        return;
    const QQmlScriptString when = check->when();
    CHECK(!when.isEmpty() && !when.isNullLiteral() && !when.isUndefinedLiteral());
    CHECK(when.stringLiteral().isEmpty());
    bool ok = true;
    when.numberLiteral(&ok);
    CHECK(!ok);
    when.booleanLiteral(&ok);
    CHECK(!ok);
    CHECK(when == check->when() && when != QQmlScriptString());
    CHECK(QQmlScriptString().isEmpty());

    // Evaluated in the object's scope, again and again.
    QQmlExpression e(when);
    CHECK(e.scopeObject() == check && e.context() != nullptr);
    CHECK(e.sourceFile() == QStringLiteral("file:///test.qml") && e.lineNumber() == 7);
    CHECK(e.evaluate().toBool());
    root->setProperty("count", 2);
    CHECK(!e.evaluate().toBool());
    check->setLimit(1);
    CHECK(e.evaluate().toBool());

    // Literals.
    const QQmlScriptString text = qobject_cast<Rule *>(rule("text"))->when();
    CHECK(text.stringLiteral() == QStringLiteral("a \"quoted\"\n line"));
    const QQmlScriptString number = qobject_cast<Rule *>(rule("number"))->when();
    CHECK(number.numberLiteral(&ok) == -25.0 && ok);
    const QQmlScriptString yes = qobject_cast<Rule *>(rule("yes"))->when();
    CHECK(yes.booleanLiteral(&ok) && ok);
    CHECK(qobject_cast<Rule *>(rule("none"))->when().isNullLiteral());
    CHECK(qobject_cast<Rule *>(rule("nothing"))->when().isUndefinedLiteral());
}

static void testPrimitiveValue() {
    using V = QJSPrimitiveValue;
    CHECK(V().type() == V::Undefined && V(QJSPrimitiveUndefined()).type() == V::Undefined);
    CHECK(V(QJSPrimitiveNull()).type() == V::Null && V(true).type() == V::Boolean);
    CHECK(V(3).type() == V::Integer && V(2.5).type() == V::Double && V(QStringLiteral("s")).type() == V::String);

    // Conversions.
    CHECK(!V().toBoolean() && !V(QJSPrimitiveNull()).toBoolean() && !V(0).toBoolean() && V(-1).toBoolean());
    CHECK(!V(std::nan("")).toBoolean() && !V(QString()).toBoolean() && V(QStringLiteral("0")).toBoolean());
    CHECK(std::isnan(V().toDouble()) && V(QJSPrimitiveNull()).toDouble() == 0 && V(true).toDouble() == 1);
    CHECK(V(QStringLiteral(" 12 ")).toDouble() == 12 && std::isnan(V(QStringLiteral("x")).toDouble()));
    CHECK(V(QString()).toDouble() == 0);
    CHECK(V(4294967297.0).toInteger() == 1 && V(-1.9).toInteger() == -1 && V(std::nan("")).toInteger() == 0);
    CHECK(V(2147483648.0).toInteger() == -2147483647 - 1);
    CHECK(V().toString() == QStringLiteral("undefined") && V(QJSPrimitiveNull()).toString() == QStringLiteral("null"));
    CHECK(V(false).toString() == QStringLiteral("false") && V(0.1).toString() == QStringLiteral("0.1"));
    CHECK(V(1e21).toString() == QStringLiteral("1e+21") && V(-0.0).toString() == QStringLiteral("0"));

    // Meta-types, data and variants.
    CHECK(!V().metaType().isValid() && V().data() == nullptr && !V().toVariant().isValid());
    CHECK(V(QJSPrimitiveNull()).metaType() == QMetaType::fromType<std::nullptr_t>());
    CHECK(V(7).metaType() == QMetaType::fromType<int>() && *static_cast<const int *>(V(7).constData()) == 7);
    CHECK(V(QStringLiteral("t")).toVariant() == QVariant(QStringLiteral("t")));
    CHECK(V(QVariant(5)).type() == V::Integer && V(QVariant(5.5)).type() == V::Double);
    CHECK(V(QVariant(qint64(1) << 40)).type() == V::Double && V(QVariant::fromValue(nullptr)).type() == V::Null);
    CHECK(V(QVariant(QStringLiteral("q"))).toString() == QStringLiteral("q"));
    const int seven = 7;
    CHECK(V(QMetaType::fromType<int>(), &seven).toInteger() == 7);
    CHECK(V(QVariant::fromValue(V(true))).type() == V::Boolean);

    // Arithmetic.
    CHECK((V(3) + V(4)).type() == V::Integer && (V(3) + V(4)).toInteger() == 7);
    CHECK((V(3) + V(QStringLiteral("4"))).toString() == QStringLiteral("34"));
    CHECK((V(true) + V(1)).toInteger() == 2 && std::isnan((V() + V(1)).toDouble()));
    CHECK((V(QJSPrimitiveNull()) + V(1)).toInteger() == 1);
    CHECK((V(2147483647) + V(1)).type() == V::Double && (V(2147483647) + V(1)).toDouble() == 2147483648.0);
    CHECK((V(10) - V(QStringLiteral("4"))).toInteger() == 6 && (V(3) * V(QStringLiteral("4"))).toInteger() == 12);
    CHECK((V(0) * V(-5)).type() == V::Double && std::signbit((V(0) * V(-5)).toDouble()));
    CHECK((V(7) / V(2)).toDouble() == 3.5 && std::isinf((V(1) / V(0)).toDouble()));
    CHECK((V(7) % V(3)).toInteger() == 1 && (V(-7) % V(3)).toInteger() == -1);
    CHECK(std::isnan((V(1) % V(0)).toDouble()) && (V(5.5) % V(2)).toDouble() == 1.5);
    CHECK((-V(3)).toInteger() == -3 && std::signbit((-V(0)).toDouble()) && (+V(QStringLiteral("8"))).toInteger() == 8);
    V counter(QStringLiteral("5"));
    CHECK((counter++).toInteger() == 5 && counter.toInteger() == 6 && counter.type() == V::Integer);
    CHECK((++counter).toInteger() == 7 && (counter--).toInteger() == 7 && (--counter).toInteger() == 5);

    // Equality and order.
    CHECK(V(1) == V(1.0) && V(1) != V(QStringLiteral("1")) && V(1).equals(V(QStringLiteral("1"))));
    CHECK(V().equals(V(QJSPrimitiveNull())) && !(V() == V(QJSPrimitiveNull())) && !V().equals(V(0)));
    CHECK(V(true).equals(V(1)) && !V(std::nan("")).equals(V(std::nan(""))) && V(std::nan("")) != V(std::nan("")));
    CHECK(V(QStringLiteral("a")) == V(QStringLiteral("a")) && V().strictlyEquals(V()));
    CHECK(V(1) < V(2) && V(QStringLiteral("10")) < V(QStringLiteral("9")) && V(QStringLiteral("10")) > V(9));
    CHECK(!(V(std::nan("")) < V(1)) && !(V(std::nan("")) >= V(1)) && V(2) >= V(2) && V(2) <= V(2.5));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testPropertyMap();
    testListReference();
    testExpression();
    testScriptString();
    testPrimitiveValue();
    if (g_failures) {
        std::printf("%d QML C++ class check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all QML C++ class tests passed\n");
    return 0;
}
