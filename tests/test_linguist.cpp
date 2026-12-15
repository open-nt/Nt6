// MIT License - see LICENSE
//
// Tests of the Nt Linguist tools: the TS reader, the .qm writer against the files Qt's lrelease wrote for the cases in
// tests/linguist/cases.txt, the ntlrelease command line and the .ui extractor of ntlupdate. ntlupdate itself is tested
// by tests/linguist/lupdate/compare.sh against what Qt's lupdate wrote.

#include "translator.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qprocess.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtranslator.h>

#include <cstdio>

using namespace NtLinguist;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static const QString kDir = QStringLiteral(NT_LINGUIST_DIR);

static QByteArray readAll(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static void testReadTs() {
    Translator t;
    QString error;
    CHECK(readTs(readAll(kDir + QStringLiteral("/basic.ts")), &t, &error) && error.isEmpty());
    CHECK(t.language == QLatin1String("de_DE") && t.sourceLanguage == QLatin1String("en") && t.messages.size() == 14);
    const Message &open = t.messages.at(0);
    CHECK(open.context == QLatin1String("Window") && open.sourceText == QLatin1String("Open") &&
          open.translations == QStringList{QStringLiteral("Öffnen")} && open.locations.size() == 1 &&
          open.locations.first().fileName == QLatin1String("a.cpp") && open.locations.first().line == 3);
    CHECK(t.messages.at(1).comment == QLatin1String("menu"));
    CHECK(t.messages.at(4).type == Message::Type::Unfinished && t.messages.at(6).type == Message::Type::Vanished &&
          t.messages.at(7).type == Message::Type::Obsolete);
    CHECK(t.messages.at(9).extraComment == QLatin1String("for devs") &&
          t.messages.at(9).translatorComment == QLatin1String("tc"));
    CHECK(t.messages.at(10).plural && t.messages.at(10).translations.size() == 2 &&
          t.messages.at(11).translations.at(1).isEmpty());

    CHECK(readTs(readAll(kDir + QStringLiteral("/variants.ts")), &t, &error));
    CHECK(t.messages.at(0).translations.first() == QStringLiteral("Sehr lang\u009cKurz"));
    CHECK(t.messages.at(1).sourceText == QStringLiteral("Tab\there") &&
          t.messages.at(1).translations.first() == QStringLiteral("Tab\thier\a"));
    CHECK(t.messages.at(2).id == QLatin1String("my-id"));

    CHECK(readTs(readAll(kDir + QStringLiteral("/dependencies.ts")), &t, &error) &&
          (t.dependencies == QStringList{QStringLiteral("one"), QStringLiteral("sub/two")}));
    CHECK(!readTs("<TS><context></TS>", &t, &error) && !error.isEmpty());
    CHECK(!readTs("<other/>", &t, &error));
}

// Each case of cases.txt gives the bytes lrelease wrote.
static void testWriteQm() {
    const QList<QByteArray> lines = readAll(kDir + QStringLiteral("/cases.txt")).split('\n');
    int cases = 0;
    for (const QByteArray &line : lines) {
        if (line.trimmed().isEmpty() || line.startsWith('#'))
            continue;
        const QList<QByteArray> words = line.simplified().split(' ');
        QmOptions o;
        for (qsizetype i = 2; i < words.size(); ++i) {
            if (words[i] == "-compress") {
                o.compress = true;
            } else if (words[i] == "-nounfinished") {
                o.noUnfinished = true;
            } else if (words[i] == "-removeidentical") {
                o.removeIdentical = true;
            } else if (words[i] == "-markuntranslated") {
                o.markUntranslated = true;
                o.untranslatedPrefix = QString::fromUtf8(words.value(++i));
            }
        }
        Translator t;
        QString error;
        CHECK(readTs(readAll(kDir + u'/' + QString::fromUtf8(words[0])), &t, &error));
        dropDuplicates(&t);
        const QByteArray got = writeQm(t, o, nullptr);
        const QByteArray expected = readAll(kDir + u'/' + QString::fromUtf8(words[1]));
        if (got != expected) {
            qsizetype at = 0;
            while (at < got.size() && at < expected.size() && got[at] == expected[at])
                ++at;
            std::printf("FAIL %s: %lld bytes, expected %lld; first difference at %lld\n", words[1].constData(),
                        static_cast<long long>(got.size()), static_cast<long long>(expected.size()),
                        static_cast<long long>(at));
            ++g_failures;
        }
        ++cases;
    }
    CHECK(cases >= 35);
}

static void testStats() {
    Translator t;
    QString error;
    CHECK(readTs(readAll(kDir + QStringLiteral("/basic.ts")), &t, &error));
    QmStats s;
    writeQm(t, QmOptions(), &s);
    CHECK(s.finished == 9 && s.unfinished == 2 && s.untranslated == 1 && s.droppedComments == 0);
    QmOptions o;
    o.removeIdentical = true;
    writeQm(t, o, &s);
    CHECK(s.finished == 8 && s.unfinished == 2);
    CHECK(readTs(readAll(kDir + QStringLiteral("/idbased.ts")), &t, &error));
    writeQm(t, QmOptions(), &s);
    CHECK(s.droppedComments == 1 && s.finished == 5);
}

static void testDuplicates() {
    Translator t;
    QString error;
    CHECK(readTs(readAll(kDir + QStringLiteral("/duplicates.ts")), &t, &error) && t.messages.size() == 14);
    const QStringList reports = dropDuplicates(&t);
    CHECK(t.messages.size() == 9);
    CHECK((reports ==
           QStringList{
               QStringLiteral("* ID: same\n* Line in .ts file: 17\n* Duplicate at line: 18\n"),
               QStringLiteral("* ID: dupid\n* Line in .ts file: 21\n* Duplicate at line: 22\n"),
               QStringLiteral("* Context: W\n* Source: Dup\n* Comment: c\n* Line in .ts file: 11\n"
                              "* Duplicate at line: 12\n"),
               QStringLiteral("* Context: W\n* Source: Dup2\n* Line in .ts file: 13\n* Duplicate at line: 14\n"),
               QStringLiteral("* Context: W\n* Source: Dup3\n* Line in .ts file: 15\n* Duplicate at line: 16\n"),
           }));
    // An untranslated message takes the translation of its repetition.
    CHECK(readTs(readAll(kDir + QStringLiteral("/merges.ts")), &t, &error));
    dropDuplicates(&t);
    CHECK(t.messages.at(0).id == QLatin1String("i1") &&
          t.messages.at(0).translations == QStringList{QStringLiteral("t1")} &&
          t.messages.at(0).type == Message::Type::Unfinished);
}

// What ntlrelease writes, QTranslator reads.
static void testRoundTrip() {
    Translator t;
    QString error;
    CHECK(readTs(readAll(kDir + QStringLiteral("/basic.ts")), &t, &error));
    const QByteArray qm = writeQm(t, QmOptions(), nullptr);
    QTranslator tr;
    CHECK(tr.load(reinterpret_cast<const uchar *>(qm.constData()), int(qm.size())));
    CHECK(tr.translate("Window", "Open") == QStringLiteral("Öffnen") &&
          tr.translate("Other", "Open") == QLatin1String("Aufmachen"));
    CHECK(tr.translate("Window", "Save", "menu") == QStringLiteral("Speichern Menü") &&
          tr.translate("Window", "Save", "button") == QLatin1String("Speichern Knopf"));
    CHECK(tr.translate("Window", "%n file(s)", nullptr, 5) == QLatin1String("%n Dateien") &&
          tr.translate("Window", "Unfinished") == QLatin1String("Unfertig") &&
          tr.translate("Window", "Empty").isNull() && tr.translate("Window", "Gone").isNull());
    CHECK(readTs(readAll(kDir + QStringLiteral("/idbased.ts")), &t, &error));
    const QByteArray ids = writeQm(t, QmOptions(), nullptr);
    CHECK(tr.load(reinterpret_cast<const uchar *>(ids.constData()), int(ids.size())));
    QCoreApplication::installTranslator(&tr);
    CHECK(qtTrId("app-hello") == QLatin1String("Hallo ID") &&
          QCoreApplication::translate("Ctx", "Plain") == QLatin1String("Schlicht"));
    QCoreApplication::removeTranslator(&tr);

    // Arabic has six forms; its ranges (3-10, 11-99 of n % 100) are read whether or not n is below them.
    Translator arabic;
    arabic.language = QStringLiteral("ar");
    Message forms;
    forms.context = QStringLiteral("Window");
    forms.sourceText = QStringLiteral("%n file(s)");
    forms.plural = true;
    forms.translations = {QStringLiteral("f0"), QStringLiteral("f1"), QStringLiteral("f2"),
                          QStringLiteral("f3"), QStringLiteral("f4"), QStringLiteral("f5")};
    arabic.messages.append(forms);
    const QByteArray ar = writeQm(arabic, QmOptions(), nullptr);
    CHECK(tr.load(reinterpret_cast<const uchar *>(ar.constData()), int(ar.size())));
    QStringList got;
    for (int n : {0, 1, 2, 3, 10, 11, 99, 100, 102, 103, 111})
        got.append(tr.translate("Window", "%n file(s)", nullptr, n));
    CHECK(got.join(u' ') == QLatin1String("f0 f1 f2 f3 f3 f4 f4 f5 f5 f3 f4"));
}

static void testNumerusRules() {
    CHECK(numerusRules(QStringLiteral("de")) == QByteArray("\x01\x01", 2));
    CHECK(numerusRules(QStringLiteral("de_AT")) == numerusRules(QStringLiteral("de-AT")));
    CHECK(numerusRules(QStringLiteral("pt")) == QByteArray("\x03\x01", 2) &&
          numerusRules(QStringLiteral("pt_PT")) == QByteArray("\x01\x01", 2) &&
          numerusRules(QStringLiteral("pt_BR")) == numerusRules(QStringLiteral("pt")));
    CHECK(numerusRules(QStringLiteral("ja")).isEmpty() && numerusRules(QStringLiteral("xx")).isEmpty() &&
          numerusRules(QString()).isEmpty());
    CHECK(elfHash("Open") == 0x000566beu && elfHash("") == 1u);
}

static void testNumerusFormNames() {
    CHECK(numerusFormNames(QStringLiteral("de_DE")) ==
          (QStringList{QStringLiteral("Singular"), QStringLiteral("Plural")}));
    CHECK(numerusFormNames(QStringLiteral("pl")) ==
          (QStringList{QStringLiteral("Singular"), QStringLiteral("Paucal"), QStringLiteral("Plural")}));
    CHECK(numerusFormNames(QStringLiteral("ar")).first() == QLatin1String("Nullar") &&
          numerusFormNames(QStringLiteral("ar")).last() == QLatin1String("Plural (100-102, ...)"));
    CHECK(numerusFormNames(QStringLiteral("ja")).isEmpty() && numerusFormNames(QStringLiteral("xx")).isEmpty());
    // As many names as forms, for every language that has plural rules.
    const QString languages = QStringLiteral(
        "aa ab af am ar as ay az ba be bg bn br bs ca co cs cy da de dv el en eo es et eu fi fil fo fr fur fy "
        "ga gd gl gu gv ha he hi hr hy ia ie ik is it iu ka kk kl km kn ks ku kw ky la lb lg ln lo lt lv mg "
        "mi mk ml mn mr mt nb ne nl nn nso oc or pa pl ps pt pt_AO pt_CH pt_CV pt_GQ pt_GW pt_LU pt_MO pt_MZ "
        "pt_PT pt_ST pt_TL qu rm rn ro ru rw sa sd se si sk sl sm sn so sq sr ss st sv sw ta te tg ti tk tn "
        "to ts ug uk ur uz vo wa wo xh yi zu");
    for (const QString &language : languages.split(u' '))
        CHECK(numerusFormNames(language).size() == numerusFormCount(language));
}

static void testNumerusForm() {
    const auto forms = [](const char *language, std::initializer_list<int> counts) {
        const QByteArray rules = numerusRules(QString::fromLatin1(language));
        QList<int> result;
        for (int n : counts)
            result.append(numerusForm(rules, n));
        return result;
    };
    CHECK(forms("de", {0, 1, 2, 21}) == (QList<int>{1, 0, 1, 1}));
    CHECK(forms("fr", {0, 1, 2}) == (QList<int>{0, 0, 1}));
    CHECK(forms("pl", {1, 2, 4, 5, 12, 22, 25, 101}) == (QList<int>{0, 1, 1, 2, 2, 1, 2, 2}));
    CHECK(forms("ar", {0, 1, 2, 3, 10, 11, 99, 100, 102}) == (QList<int>{0, 1, 2, 3, 3, 4, 4, 5, 5}));
    CHECK(forms("ja", {0, 1, 2}) == (QList<int>{0, 0, 0}));
}

static QString run(const QStringList &args, int *exitCode, QString *errors = nullptr) {
    QProcess p;
    p.start(QStringLiteral(NT_LRELEASE), args);
    p.waitForFinished(30000);
    *exitCode = p.exitCode();
    if (errors)
        *errors = QString::fromLocal8Bit(p.readAllStandardError());
    return QString::fromLocal8Bit(p.readAllStandardOutput());
}

static void testCommandLine() {
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    const QString qm = tmp.filePath(QStringLiteral("basic.qm"));
    int code = -1;
    QString output = run({kDir + QStringLiteral("/basic.ts"), QStringLiteral("-qm"), qm}, &code);
    CHECK(code == 0 && output == QStringLiteral("Updating '%1'...\n"
                                                "    Generated 11 translation(s) (9 finished and 2 unfinished)\n"
                                                "    Ignored 1 untranslated source text(s)\n")
                                     .arg(qm));
    CHECK(readAll(qm) == readAll(kDir + QStringLiteral("/basic.qm")));

    output = run({QStringLiteral("-silent"), QStringLiteral("-compress"), kDir + QStringLiteral("/basic.ts"),
                  QStringLiteral("-qm"), qm},
                 &code);
    CHECK(code == 0 && output.isEmpty() && readAll(qm) == readAll(kDir + QStringLiteral("/basic-compress.qm")));

    // Without -qm, each file gets a .qm file beside it.
    QFile::copy(kDir + QStringLiteral("/variants.ts"), tmp.filePath(QStringLiteral("v.ts")));
    QFile::copy(kDir + QStringLiteral("/idbased.ts"), tmp.filePath(QStringLiteral("i.ts")));
    QString errors;
    output =
        run({QStringLiteral("-silent"), tmp.filePath(QStringLiteral("v.ts")), tmp.filePath(QStringLiteral("i.ts"))},
            &code, &errors);
    CHECK(code == 0 &&
          readAll(tmp.filePath(QStringLiteral("v.qm"))) == readAll(kDir + QStringLiteral("/variants.qm")) &&
          readAll(tmp.filePath(QStringLiteral("i.qm"))) == readAll(kDir + QStringLiteral("/idbased.qm")));
    CHECK(output == QLatin1String("Excess context/disambiguation dropped from 1 message(s).\n"));

    // A project description lists the TS files.
    QFile project(tmp.filePath(QStringLiteral("project.json")));
    CHECK(project.open(QIODevice::WriteOnly) &&
          project.write(R"([{"projectFile": "app.pro", "translations": ["v.ts"], "subProjects": []}])") > 0);
    project.close();
    QFile::remove(tmp.filePath(QStringLiteral("v.qm")));
    run({QStringLiteral("-silent"), QStringLiteral("-project"), project.fileName()}, &code);
    CHECK(code == 0 && readAll(tmp.filePath(QStringLiteral("v.qm"))) == readAll(kDir + QStringLiteral("/variants.qm")));

    run({QStringLiteral("-silent"), QStringLiteral("-fail-on-unfinished"), kDir + QStringLiteral("/basic.ts"),
         QStringLiteral("-qm"), qm},
        &code);
    CHECK(code != 0);
    run({tmp.filePath(QStringLiteral("missing.ts"))}, &code, &errors);
    CHECK(code != 0 && errors.contains(QLatin1String("missing.ts")));
    run({}, &code);
    CHECK(code != 0);
    output = run({QStringLiteral("-version")}, &code);
    CHECK(code == 0 && output.startsWith(QLatin1String("ntlrelease version ")));
}

// The texts of a Qt Designer form, as lupdate finds them.
static void testExtractUi() {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("form.ui"));
    QFile f(path);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"      // 1
            "<ui version=\"4.0\">\n"                            // 2
            " <widget name=\"early\"><string>Before</string>\n" // 3: before <class>, left out
            " <class>Dialog</class>\n"                          // 4
            " <property><string comment=\"c\" extracomment=\"e\">&amp;Name</string></property>\n"
            " <property><string notr=\"true\">Not this</string></property>\n"
            " <property><string>  </string></property>\n"
            " <property><string id=\"form.id\">With id</string></property>\n"
            " <property><stringlist comment=\"l\">\n" // 9
            "  <string>One</string>\n"
            "  <string>Two</string>\n"
            " </stringlist></property>\n"
            " <customwidgets><customwidget><class>Other</class></customwidget></customwidgets>\n"
            " <property><string>Last</string></property>\n" // 14
            " </widget>\n"
            "</ui>\n");
    f.close();
    Extraction extraction;
    QString error;
    CHECK(extractUi(path, &extraction, &error));
    const QList<Message> &m = extraction.messages;
    CHECK(m.size() == 5);
    if (m.size() != 5)
        return;
    CHECK(m.at(0).context == QLatin1String("Dialog") && m.at(0).sourceText == QLatin1String("&Name"));
    CHECK(m.at(0).comment == QLatin1String("c") && m.at(0).extraComment == QLatin1String("e"));
    CHECK(m.at(0).locations.size() == 1 && m.at(0).locations.at(0).line == 5);
    CHECK(m.at(1).id == QLatin1String("form.id") && m.at(1).context.isEmpty());
    CHECK(m.at(2).sourceText == QLatin1String("One") && m.at(2).comment == QLatin1String("l"));
    CHECK(m.at(3).sourceText == QLatin1String("Two") && m.at(3).locations.at(0).line == 9);
    CHECK(m.at(4).sourceText == QLatin1String("Last") && m.at(4).context == QLatin1String("Dialog"));
    CHECK(m.at(4).type == Message::Type::Unfinished);

    // A form that is not well-formed gives nothing, and lupdate's report.
    QFile bad(dir.filePath(QStringLiteral("bad.ui")));
    CHECK(bad.open(QIODevice::WriteOnly));
    bad.write("<ui><class>C</class><string>x</string>\n<widget></ui>\n");
    bad.close();
    Extraction none;
    CHECK(!extractUi(bad.fileName(), &none, &error));
    CHECK(none.messages.isEmpty());
    CHECK(error.startsWith(QLatin1String("XML error: Parse error at line 2, column ")));
    CHECK(error.endsWith(QLatin1String("\nParse error in UI file")));
    CHECK(!extractUi(dir.filePath(QStringLiteral("missing.ui")), &none, &error));
    CHECK(error.startsWith(QLatin1String("Cannot open ")));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testReadTs();
    testWriteQm();
    testStats();
    testDuplicates();
    testRoundTrip();
    testNumerusRules();
    testNumerusFormNames();
    testNumerusForm();
    testCommandLine();
    testExtractUi();
    if (g_failures == 0)
        std::printf("all linguist tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
