// MIT License - see LICENSE
// Nt Yang: modules, validation, and data between JSON (RFC 7951) and XML.

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>
#include <QtYang/QtYang>

#include <cstdio>
#include <cstdlib>
#include <utility>

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                              \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (false)

const char BaseModule[] = R"(
module base-types {
  yang-version 1.1;
  namespace "urn:base";
  prefix b;
  revision 2025-01-01;
  revision 2026-02-03 { description "newer, though second"; }
  identity medium;
  identity copper { base medium; }
  identity fast-copper { base copper; }
  typedef percent { type uint8 { range "0..100"; } }
  typedef name { type string { length "1..8"; pattern '[a-z][a-z0-9]*'; } }
}
)";

const char MainModule[] = R"(
module main {
  yang-version 1.1;
  namespace "urn:main";
  prefix m;
  import base-types { prefix b; }
  include main-sub;
  /* a comment } with a brace */
  feature extra;
  feature off;

  grouping stamp {
    leaf by { type string; }
    leaf at { type uint32; default 7; }
  }
  container top { // another
    leaf id { type b:name; mandatory true; }
    leaf load { type b:percent; }
    leaf big { type uint64; }
    leaf ratio { type decimal64 { fraction-digits 2; range "-1.5 .. 1.5"; } }
    leaf state { type enumeration { enum up; enum "going down"; } }
    leaf flags { type bits { bit a; bit b; bit c; } }
    leaf raw { type binary { length "1..4"; } }
    leaf on { type empty; }
    leaf yes { type boolean; }
    leaf kind { type identityref { base b:medium; } }
    leaf mixed { type union { type int8; type enumeration { enum auto; } } }
    leaf same { type leafref { path "../load"; } }
    leaf where { type instance-identifier { require-instance false; } }
    leaf counter { config false; type uint32; }
    leaf-list tag { type string; max-elements 2; }
    list port {
      key "slot name";
      unique "address";
      leaf slot { type int8; }
      leaf name { type string; }
      leaf address { type string; }
      uses stamp { refine at { default 9; } }
    }
    choice how {
      case first { leaf one { type string; } leaf one-more { type string; } }
      leaf two { type string; }
    }
    container optional { presence "is there"; leaf need { type string; mandatory true; } }
    container plain { leaf maybe { type string; } }
    leaf fancy { if-feature "extra and not off"; type string; }
    leaf hidden { if-feature off; type string; }
    anydata anything;
    anyxml free;
  }
  rpc reset { input { leaf delay { type uint8; mandatory true; } } output { leaf done { type boolean; } } }
  notification event { leaf text { type string; } }
}
)";

const char SubModule[] = R"(
submodule main-sub {
  yang-version 1.1;
  belongs-to main { prefix m; }
  container from-sub { leaf a { type int32; } }
}
)";

const char AugmentModule[] = R"(
module more {
  namespace "urn:more"; prefix x;
  import main { prefix m; }
  import base-types { prefix b; }
  identity fibre { base b:medium; }
  augment "/m:top" { leaf added { type string; } container box { leaf inside { type int8; } } }
  deviation /m:top/m:plain { deviate not-supported; }
  deviation /m:top/m:yes { deviate replace { type string; } }
  deviation /m:top/m:mixed { deviate add { default auto; } }
}
)";

QJsonObject json(const char *text) {
    QJsonParseError error;
    const QJsonObject object = QJsonDocument::fromJson(text, &error).object();
    if (error.error != QJsonParseError::NoError)
        std::fprintf(stderr, "bad JSON in the test: %s\n", text);
    return object;
}

QJsonObject top(const char *members) {
    return json((QByteArray("{\"main:top\": {\"id\": \"x\", ") + members + "}}").constData());
}

void load(QYangContext *yang) {
    CHECK(yang->addModule(MainModule));
    CHECK(yang->addModule(SubModule));
    CHECK(yang->addModule(BaseModule));
    CHECK(yang->addModule(AugmentModule));
    if (!yang->resolve())
        std::fprintf(stderr, "resolve: %s\n", qPrintable(yang->errorString()));
    CHECK(yang->resolve());
}

void testModules() {
    QYangContext yang;
    CHECK(yang.addModule(MainModule));
    CHECK(yang.missingModules() == QStringList({QStringLiteral("base-types"), QStringLiteral("main-sub")}));
    CHECK(!yang.resolve() && yang.errorString().contains(QLatin1String("main needs")));
    load(&yang);
    CHECK(yang.missingModules().isEmpty());
    CHECK(yang.modules() ==
          QStringList({QStringLiteral("base-types"), QStringLiteral("main"), QStringLiteral("more")}));
    CHECK(yang.revision(QStringLiteral("base-types")) == QLatin1String("2026-02-03"));
    CHECK(yang.revision(QStringLiteral("main")).isEmpty() && yang.revision(QStringLiteral("none")).isNull());
    CHECK(yang.namespaceUri(QStringLiteral("more")) == QLatin1String("urn:more"));
    CHECK(yang.contains(QStringLiteral("main:top/port/address")));
    CHECK(yang.contains(QStringLiteral("main:top/more:box/inside")));
    CHECK(yang.contains(QStringLiteral("main:from-sub/a")));
    CHECK(!yang.contains(QStringLiteral("main:top/plain")));
    // All features are on until setFeatures() says which ones are.
    CHECK(yang.contains(QStringLiteral("main:top/hidden")) && !yang.contains(QStringLiteral("main:top/fancy")));
    CHECK(yang.contains(QStringLiteral("main:top/one")) && !yang.contains(QStringLiteral("main:top/how")));
    CHECK(!yang.contains(QStringLiteral("other:top")));

    // Features that were turned off.
    yang.setFeatures(QStringLiteral("main"), {});
    CHECK(!yang.contains(QStringLiteral("main:top/fancy")));
    yang.setFeatures(QStringLiteral("main"), {QStringLiteral("extra")});
    CHECK(yang.contains(QStringLiteral("main:top/fancy")) && !yang.contains(QStringLiteral("main:top/hidden")));

    // What is not YANG, with the line of the mistake.
    QYangContext bad;
    for (const char *text : {"", "module", "module a {", "module a { leaf b { type string; }", "container a;",
                             "module a { namespace \"urn:a\"; prefix a; leaf \"b; }", "module a { } }", "/* open",
                             "module a { namespace \"urn:a\"; prefix a; leaf b { type string; } } module c { }"}) {
        CHECK(!bad.addModule(text));
        CHECK(!bad.errorString().isEmpty());
    }
    CHECK(bad.modules().isEmpty());
    CHECK(!bad.addModule("module a {\n  namespace \"urn:a\";\n  prefix a\n}"));
    CHECK(bad.errorString().contains(QLatin1String("4")) || bad.errorString().contains(QLatin1String("3")));
    // Deep nesting must not end in the stack.
    QByteArray deep = "module d { namespace \"urn:d\"; prefix d; ";
    for (int i = 0; i < 100000; ++i)
        deep += "container c { ";
    CHECK(!bad.addModule(deep));

    // What refers to nothing.
    for (const char *body :
         {"leaf a { type nothing; }", "uses nothing;", "augment \"/x:none\" { leaf a { type string; } }",
          "typedef t { type t; } leaf a { type t; }", "grouping g { uses g; } uses g;", "leaf a { type o:thing; }"}) {
        QYangContext broken;
        CHECK(broken.addModule(QByteArray("module x { namespace \"urn:x\"; prefix x; ") + body + " }"));
        if (broken.resolve())
            std::fprintf(stderr, "accepted: %s\n", body);
        CHECK(!broken.resolve());
        CHECK(!broken.errorString().isEmpty());
        CHECK(broken.toXml(json("{\"x:a\": 1}")).isNull());
    }
}

void testSearchPath() {
    const QTemporaryDir dir;
    const auto write = [&dir](const char *name, const QByteArray &text) {
        QFile file(dir.filePath(QString::fromLatin1(name)));
        CHECK(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
    };
    write("main.yang", MainModule);
    write("main-sub@2020-01-01.yang", SubModule);
    write("base-types@2026-02-03.yang", BaseModule);
    write("base-types@2024-01-01.yang", "module base-types { namespace \"urn:old\"; prefix b; revision 2024-01-01; }");
    write("wrong.yang", "module other { namespace \"urn:o\"; prefix o; }");
    QYangContext yang;
    CHECK(!yang.loadModule(QStringLiteral("main")));
    yang.addSearchPath(dir.path());
    CHECK(yang.searchPaths() == QStringList(dir.path()));
    CHECK(yang.loadModule(QStringLiteral("main")) && yang.resolve());
    CHECK(yang.namespaceUri(QStringLiteral("base-types")) == QLatin1String("urn:base")); // the newest
    CHECK(yang.loadModule(QStringLiteral("base-types"), QStringLiteral("2024-01-01")));
    CHECK(yang.revision(QStringLiteral("base-types")) == QLatin1String("2024-01-01"));
    CHECK(!yang.loadModule(QStringLiteral("base-types"), QStringLiteral("2023-01-01")));
    CHECK(!yang.loadModule(QStringLiteral("wrong")) && !yang.loadModule(QStringLiteral("none")));
    CHECK(!yang.loadModule(QStringLiteral("../main")));
}

void testValidate() {
    QYangContext yang;
    load(&yang);
    const auto valid = [&yang](const char *members, QYangContext::ValidationOptions options = QYangContext::FullData) {
        const QList<QYangError> errors = yang.validate(top(members), options);
        for (const QYangError &error : errors)
            std::fprintf(stderr, "  %s: %s\n", members, qPrintable(error.toString()));
        return errors.isEmpty();
    };
    const auto invalid = [&yang](const char *members, const char *path = nullptr,
                                 QYangContext::ValidationOptions options = QYangContext::FullData) {
        const QList<QYangError> errors = yang.validate(top(members), options);
        if (errors.size() != 1)
            std::fprintf(stderr, "  %s: %d errors\n", members, int(errors.size()));
        return errors.size() == 1 && !errors.first().message().isEmpty() &&
               (!path || errors.first().path() == QLatin1String(path));
    };
    CHECK(valid("\"load\": 100, \"big\": \"18446744073709551615\", \"ratio\": \"-1.25\""));
    CHECK(invalid("\"load\": 101", "/main:top/load") && invalid("\"load\": -1") && invalid("\"load\": 1.5"));
    CHECK(invalid("\"load\": \"5\"")); // RFC 7951: a number
    CHECK(invalid("\"big\": 5"));      // and a string
    CHECK(invalid("\"big\": \"18446744073709551616\""));
    CHECK(invalid("\"ratio\": \"1.234\"") && invalid("\"ratio\": \"1.6\"") && invalid("\"ratio\": 1"));
    CHECK(valid("\"state\": \"going down\", \"flags\": \"a c\"") && valid("\"flags\": \"\""));
    CHECK(invalid("\"state\": \"down\"") && invalid("\"flags\": \"a d\"") && invalid("\"flags\": \"a a\""));
    CHECK(valid("\"raw\": \"AQID\"") && invalid("\"raw\": \"AQIDBAU=\"") && invalid("\"raw\": \"?\""));
    CHECK(valid("\"on\": [null]") && invalid("\"on\": null"));
    CHECK(valid("\"kind\": \"base-types:fast-copper\"") && valid("\"kind\": \"more:fibre\""));
    CHECK(invalid("\"kind\": \"base-types:medium\"") && invalid("\"kind\": \"base-types:none\""));
    CHECK(valid("\"mixed\": -128") && valid("\"mixed\": \"auto\"") && invalid("\"mixed\": 128"));
    CHECK(valid("\"same\": 3") && invalid("\"same\": 101"));
    CHECK(valid("\"yes\": \"text\"") && invalid("\"yes\": true")); // the deviation
    CHECK(valid("\"where\": \"/main:top/port[slot='1'][name='a']/address\""));
    CHECK(valid("\"tag\": [\"a\", \"b\"]") && invalid("\"tag\": [\"a\", \"b\", \"c\"]"));
    CHECK(invalid("\"tag\": [\"a\", \"a\"]") && invalid("\"tag\": \"a\""));
    CHECK(valid("\"port\": [{\"slot\": 1, \"name\": \"a\"}, {\"slot\": 1, \"name\": \"b\"}]"));
    CHECK(invalid("\"port\": [{\"slot\": 1, \"name\": \"a\"}, {\"slot\": 1, \"name\": \"a\"}]"));
    CHECK(invalid("\"port\": [{\"slot\": 1}]"));
    CHECK(invalid("\"port\": [{\"slot\": 1, \"name\": \"a\", \"address\": \"x\"},"
                  "{\"slot\": 2, \"name\": \"a\", \"address\": \"x\"}]"));
    CHECK(valid("\"one\": \"a\", \"one-more\": \"b\"") && invalid("\"one\": \"a\", \"two\": \"b\""));
    CHECK(valid("\"optional\": {\"need\": \"a\"}") && invalid("\"optional\": {}", "/main:top/optional/need"));
    CHECK(valid("\"optional\": {}", QYangContext::PartialData));
    CHECK(valid("\"counter\": 1") && invalid("\"counter\": 1", "/main:top/counter", QYangContext::ConfigOnly));
    CHECK(valid("\"more:added\": \"a\", \"more:box\": {\"inside\": 1}"));
    CHECK(invalid("\"added\": \"a\"") && invalid("\"plain\": {}") && invalid("\"fancy\": \"a\""));
    CHECK(valid("\"anything\": {\"a\": [1, {\"b\": null}]}"));

    CHECK(yang.validate(json("{\"main:top\": {}}")).size() == 1); // id is mandatory
    CHECK(yang.validate(json("{}")).isEmpty());                   // the data may be of other modules
    CHECK(yang.validate(json("{}"), QYangContext::PartialData).isEmpty());
    CHECK(yang.validate(json("{\"top\": {}}")).size() >= 1); // no module name
    CHECK(yang.validate(json("{\"main:top\": {\"id\": \"UP\"}}")).size() == 1);
    CHECK(yang.validate(json("{\"main:top\": {\"id\": \"toolongname\"}}")).size() == 1);

    // Data in a node, an operation and a notification.
    const QString path = QStringLiteral("main:top");
    CHECK(yang.validate(json("{\"main:load\": 5}"), QYangContext::PartialData, path).isEmpty());
    CHECK(yang.validate(json("{\"main:load\": 500}"), QYangContext::PartialData, path).size() == 1);
    CHECK(yang.validate(json("{\"main:input\": {\"delay\": 5}}"), {}, QStringLiteral("main:reset")).isEmpty());
    CHECK(yang.validate(json("{\"main:input\": {}}"), {}, QStringLiteral("main:reset")).size() == 1);
    CHECK(yang.validate(json("{}"), {}, QStringLiteral("main:none")).size() == 1);
}

void testXml() {
    QYangContext yang;
    load(&yang);
    const QJsonObject data =
        top("\"load\": 5, \"big\": \"9007199254740993\", \"ratio\": \"0.5\", \"state\": \"going down\", \"on\": [null],"
            "\"kind\": \"more:fibre\", \"mixed\": \"auto\", \"tag\": [\"a & <b>\", \"\u00e9\"],"
            "\"where\": \"/main:top/port[slot='1'][name='a']/address\","
            "\"port\": [{\"slot\": 1, \"name\": \"a\", \"by\": \"me\"}, {\"slot\": 2, \"name\": \"b\"}],"
            "\"more:box\": {\"inside\": -3}, \"optional\": {\"need\": \"\"}");
    QString error = QStringLiteral("old");
    const QByteArray xml = yang.toXml(data, QString(), &error);
    CHECK(error.isEmpty());
    CHECK(xml.startsWith("<top xmlns=\"urn:main\">") && xml.endsWith("</top>"));
    CHECK(xml.contains("<box xmlns=\"urn:more\"><inside>-3</inside></box>") && xml.contains("<on></on>"));
    CHECK(xml.contains("a &amp; &lt;b&gt;") && xml.contains("=\"urn:more\">") && xml.contains(":fibre</kind>"));
    CHECK(xml.indexOf("<slot>") < xml.indexOf("<name>") && xml.indexOf("<name>") < xml.indexOf("<by>")); // keys first
    const QJsonObject back = yang.fromXml(xml, QString(), &error);
    if (back != data)
        std::fprintf(stderr, "%s\n%s\n%s\n", xml.constData(), qPrintable(error),
                     QJsonDocument(back).toJson(QJsonDocument::Compact).constData());
    CHECK(back == data && error.isEmpty());

    // With other prefixes, white space, and the elements of NETCONF around it.
    const QJsonObject other = yang.fromXml(
        "<?xml version=\"1.0\"?>\n<data xmlns=\"urn:ietf:params:xml:ns:netconf:base:1.0\" xmlns:q=\"urn:main\">\n"
        "<q:top xmlns:c=\"urn:base\"><q:id> x</q:id>\n<q:load> 5 </q:load><q:kind>c:copper</q:kind></q:top></data>",
        QString(), &error);
    CHECK(error.isEmpty() || error.contains(QLatin1String("id"))); // white space counts in a string
    const QJsonObject plain =
        yang.fromXml("<data xmlns=\"urn:ietf:params:xml:ns:netconf:base:1.0\"><q:top xmlns:q=\"urn:main\" "
                     "xmlns:c=\"urn:base\"><q:id>x</q:id><q:load> 5 </q:load>"
                     "<q:kind>c:copper</q:kind></q:top></data>",
                     QString(), &error);
    CHECK(error.isEmpty() && plain == top("\"load\": 5, \"kind\": \"base-types:copper\""));

    // What anydata holds need not be in a module.
    CHECK(yang.fromXml("<top xmlns=\"urn:main\"><anything><a>1</a><b><c/><c>x</c></b></anything></top>", QString(),
                       &error) ==
          json("{\"main:top\": {\"anything\": {\"main:a\": \"1\", \"main:b\": {\"c\": [\"\", \"x\"]}}}}"));
    CHECK(error.isEmpty());
    CHECK(yang.fromXml("<top xmlns=\"urn:main\"><anything><from-sub><a>1</a></from-sub></anything></top>") ==
          json("{\"main:top\": {\"anything\": {\"main:from-sub\": {\"a\": 1}}}}"));

    // anyxml holds any value in JSON (RFC 7951, 5.6), of which XML keeps the text and the shape.
    const QJsonObject raw = json("{\"main:top\": {\"free\": 2000}}");
    CHECK(yang.validate(raw, QYangContext::PartialData).isEmpty());
    CHECK(yang.validate(json("{\"main:top\": {\"free\": [1, null]}}"), QYangContext::PartialData).isEmpty());
    CHECK(yang.toXml(raw) == "<top xmlns=\"urn:main\"><free>2000</free></top>");
    CHECK(yang.toXml(json("{\"main:top\": {\"free\": \"a<b\"}}")) ==
          "<top xmlns=\"urn:main\"><free>a&lt;b</free></top>");
    CHECK(yang.toXml(json("{\"main:top\": {\"free\": [1]}}"), QString(), &error).isEmpty() && !error.isEmpty());
    CHECK(yang.fromXml("<top xmlns=\"urn:main\"><free><a>1</a><a>2</a></free></top>", QString(), &error) ==
          json("{\"main:top\": {\"free\": {\"a\": [\"1\", \"2\"]}}}"));
    CHECK(error.isEmpty());

    // An entry in its list, and an operation.
    const QString in = QStringLiteral("main:top");
    CHECK(yang.fromXml("<port xmlns=\"urn:main\"><slot>1</slot><name>a</name></port>", in, &error) ==
          json("{\"main:port\": [{\"slot\": 1, \"name\": \"a\"}]}"));
    CHECK(yang.toXml(json("{\"main:port\": [{\"name\": \"a\", \"slot\": 1}]}"), in) ==
          "<port xmlns=\"urn:main\"><slot>1</slot><name>a</name></port>");
    CHECK(yang.fromXml("<output xmlns=\"urn:main\"><done>true</done></output>", QStringLiteral("main:reset")) ==
          json("{\"main:output\": {\"done\": true}}"));
    CHECK(yang.fromXml("<data xmlns=\"urn:ietf:params:xml:ns:netconf:base:1.0\"/>", QString(), &error).isEmpty() &&
          error.isEmpty());

    // What does not fit says why.
    for (const char *text :
         {"<top xmlns=\"urn:main\"><load>many</load></top>", "<top xmlns=\"urn:main\"><none/></top>",
          "<top xmlns=\"urn:none\"/>", "<top xmlns=\"urn:main\">", "not XML", "{\"main:top\": {}}",
          "<!DOCTYPE top [<!ENTITY e \"x\">]><top xmlns=\"urn:main\"><id>&e;</id></top>",
          "<top xmlns=\"urn:main\"><kind>copper</kind></top>", "<top xmlns=\"urn:main\"><kind>z:copper</kind></top>"}) {
        error.clear();
        yang.fromXml(text, QString(), &error);
        if (error.isEmpty())
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!error.isEmpty());
    }
    yang.fromXml("<top xmlns=\"urn:main\"><kind xmlns:z=\"urn:z\">z:a</kind></top>", QString(), &error);
    CHECK(error.contains(QLatin1String("urn:z")));
    CHECK(yang.toXml(json("{\"main:top\": {\"load\": \"many\"}}"), QString(), &error).isNull() && !error.isEmpty());
    CHECK(yang.toXml(json("{\"main:nothing\": 1}"), QString(), &error).isNull() && !error.isEmpty());
    QByteArray deep;
    for (int i = 0; i < 100000; ++i)
        deep += "<top xmlns=\"urn:main\">";
    yang.fromXml(deep, QString(), &error);
    CHECK(!error.isEmpty());
}

// The schema as an application sees it that builds a form from it.
void testNodes() {
    QYangContext yang;
    CHECK(!QYangNode().isValid() && QYangNode().kind() == QYangNode::Invalid && QYangNode().path().isEmpty());
    CHECK(!QYangNode().parent().isValid() && QYangNode().children().isEmpty() && QYangNode().minimum().isEmpty());
    CHECK(yang.addModule(R"(
module other {
  namespace "urn:other"; prefix o;
  identity speed; identity fast { base speed; } identity faster { base fast; }
  typedef seconds { type uint16 { range "1..3600"; } units "seconds"; default 30; }
})"));
    CHECK(yang.addModule(R"(
module form {
  yang-version 1.1; namespace "urn:form"; prefix f;
  import other { prefix o; }
  grouping timer { leaf wait { type o:seconds; } leaf-list tag { type string; default a; default b; } }
  container top {
    description "Everything";
    list port {
      key "name"; min-elements 1; max-elements 8;
      leaf name { type string { length "1..15"; } description "The port"; }
      leaf on { type boolean; default true; }
      leaf mode { type enumeration { enum access; enum trunk; } mandatory true; }
      leaf flags { type bits { bit one; bit two; } }
      leaf load { type decimal64 { fraction-digits 2; range "-1.5..99.95"; } }
      leaf narrow { type int32 { range "1..10 | 20..30"; } }
      leaf wide { type int64; }
      leaf kind { type identityref { base o:speed; } }
      leaf state { config false; type string; }
      leaf either { type union { type int8; type string; } }
      leaf must-wait { type o:seconds; mandatory true; }
      uses timer { refine wait { default 5; description "Refined"; } refine tag { default c; } }
      choice how { case x { leaf ex { type empty; } } leaf why { when "../on"; type string; } }
    }
    leaf main-port { type leafref { path "../port/name"; } }
    container extra { presence "on"; }
  }
  rpc reset { input { leaf now { type boolean; } } }
})"));
    const QYangNode root = yang.node();
    CHECK(root.isValid() && root.kind() == QYangNode::Root && root.path().isEmpty() && root.children().size() == 2);
    const QYangNode top = yang.node(QStringLiteral("form:top"));
    CHECK(top.kind() == QYangNode::Container && top.description() == QLatin1String("Everything") && !top.isPresence());
    CHECK(top.module() == QLatin1String("form") && top.parent() == root && top != root && top.isConfig());
    CHECK(yang.node(QStringLiteral("form:top/extra")).isPresence());
    CHECK(!yang.node(QStringLiteral("form:none")).isValid());
    const QYangNode port = yang.node(QStringLiteral("form:top/port=x"));
    CHECK(port.kind() == QYangNode::List && port.keys() == QStringList(QStringLiteral("name")));
    CHECK(port.minimumElements() == 1 && port.maximumElements() == 8 && port.valueType() == QYangNode::NoValue);
    const auto leaf = [&port](const char *name) {
        const QList<QYangNode> nodes = port.dataChildren();
        for (const QYangNode &node : nodes) {
            if (node.name() == QLatin1String(name))
                return node;
        }
        return QYangNode();
    };
    CHECK(leaf("name").isKey() && leaf("name").isMandatory() && leaf("name").maximum() == QLatin1String("15"));
    CHECK(leaf("name").path() == QLatin1String("form:top/port/name"));
    CHECK(leaf("on").valueType() == QYangNode::Boolean);
    CHECK(leaf("on").defaultValues() == QStringList(QStringLiteral("true")));
    CHECK(leaf("mode").valueNames().size() == 2 && leaf("mode").isMandatory() && !leaf("mode").isKey());
    CHECK(leaf("flags").valueType() == QYangNode::Bits && leaf("flags").valueNames().size() == 2);
    CHECK(leaf("load").minimum() == QLatin1String("-1.5") && leaf("load").maximum() == QLatin1String("99.95"));
    CHECK(leaf("load").fractionDigits() == 2);
    CHECK(leaf("narrow").minimum() == QLatin1String("1") && leaf("narrow").maximum() == QLatin1String("30"));
    CHECK(leaf("wide").minimum() == QLatin1String("-9223372036854775808"));
    CHECK(leaf("state").isValid() && !leaf("state").isConfig() && leaf("either").valueType() == QYangNode::Union);
    CHECK(leaf("either").minimum().isEmpty());
    CHECK(yang.identities(leaf("kind")) == (QStringList{QStringLiteral("other:fast"), QStringLiteral("other:faster")}));
    CHECK(yang.identities(leaf("on")).isEmpty());
    // From the typedef, but not for a leaf that must be given; a refinement comes first.
    CHECK(leaf("must-wait").defaultValues().isEmpty() && leaf("must-wait").units() == QLatin1String("seconds"));
    CHECK(leaf("wait").defaultValues() == QStringList(QStringLiteral("5")));
    CHECK(leaf("wait").description() == QLatin1String("Refined"));
    CHECK(leaf("tag").kind() == QYangNode::LeafList);
    CHECK(leaf("tag").defaultValues() == QStringList(QStringLiteral("c")));
    // Choices are in children() and not in the data.
    CHECK(leaf("ex").valueType() == QYangNode::Empty && leaf("ex").parent().kind() == QYangNode::Case);
    CHECK(leaf("ex").path() == QLatin1String("form:top/port/ex") && !leaf("how").isValid());
    CHECK(leaf("ex").parent().parent().path() == port.path());
    CHECK(leaf("why").isConditional() && port.children().last().kind() == QYangNode::Choice);
    const QYangNode reference = yang.node(QStringLiteral("form:top/main-port"));
    CHECK(reference.valueType() == QYangNode::LeafRef && yang.leafrefTarget(reference) == leaf("name"));
    CHECK(!yang.leafrefTarget(port).isValid());
    CHECK(yang.node(QStringLiteral("form:reset")).kind() == QYangNode::Rpc);

    // A node outlives a change of the context.
    CHECK(yang.addModule("module more { namespace \"urn:more\"; prefix m; leaf a { type string; } }"));
    CHECK(yang.node().children().size() == 3 && port.dataChildren().size() > 10);
    CHECK(yang.node(QStringLiteral("form:top/port")) != port && !yang.leafrefTarget(reference).isValid());
}

// Every published module of third_party/yang loads and resolves, on its own and with all the others. The modules are
// split into parts, to run at the same time; the first part also loads all of them together.
void testPublishedModules(int part, int parts) {
    const QString root = QStringLiteral(NT_YANG_MODULES_DIR);
    QStringList folders;
    QStringList names;
    for (const char *publisher : {"ietf", "iana", "ieee"}) {
        const QString folder = root + QLatin1Char('/') + QLatin1String(publisher);
        const QStringList files = QDir(folder).entryList({QStringLiteral("*.yang")}, QDir::Files);
        CHECK(!files.isEmpty());
        folders.append(folder);
        for (const QString &file : files)
            names.append(file.chopped(5).section(QLatin1Char('@'), 0, 0)); // name.yang or name@revision.yang
    }
    CHECK(names.size() > 300);

    QYangContext all;
    for (const QString &folder : std::as_const(folders))
        all.addSearchPath(folder);
    const auto load = [](QYangContext &yang, const QString &name) {
        if (yang.loadModule(name) && yang.resolve() && yang.missingModules().isEmpty())
            return;
        std::fprintf(stderr, "%s: %s (missing: %s)\n", qPrintable(name), qPrintable(yang.errorString()),
                     qPrintable(yang.missingModules().join(QLatin1Char(' '))));
        ++failures;
    };
    for (qsizetype i = part; i < names.size(); i += parts) {
        QYangContext yang;
        for (const QString &folder : std::as_const(folders))
            yang.addSearchPath(folder);
        load(yang, names.at(i));
    }
    if (part != 0)
        return;
    for (const QString &name : std::as_const(names))
        CHECK(all.loadModule(name));
    CHECK(all.resolve() && all.missingModules().isEmpty());
    // A module of the IEEE augments one of the IETF.
    CHECK(all.contains(QStringLiteral("ietf-interfaces:interfaces/interface/ieee802-dot1q-bridge:bridge-port")));
}

} // namespace

// Without arguments, everything. CTest runs the parts next to each other: "basic", and "modules <part> <parts>".
int main(int argc, char *argv[]) {
    const QByteArray what = argc > 1 ? QByteArray(argv[1]) : QByteArray();
    const int part = argc > 3 ? std::atoi(argv[2]) : 0;
    const int parts = argc > 3 ? std::atoi(argv[3]) : 1;
    if ((!what.isEmpty() && what != "basic" && what != "modules") || part < 0 || part >= parts) {
        std::fprintf(stderr, "usage: %s [basic | modules <part> <parts>]\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (what != "modules") {
        testModules();
        testSearchPath();
        testValidate();
        testXml();
        testNodes();
    }
    if (what != "basic")
        testPublishedModules(part, parts);
    if (failures > 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::puts("All Nt Yang tests passed");
    return EXIT_SUCCESS;
}
