// MIT License - see LICENSE
//
// Text in complex scripts: the bidirectional levels and visual order of mixed left-to-right and right-to-left text,
// Arabic joining, and the drawing, measuring, outlines and PDF output of shaped lines. The font tests use DejaVu Sans,
// which has Hebrew and Arabic, and are skipped where it is not installed or Nt GUI has no FreeType. Runs on the
// offscreen platform.
#include <QtTest>

#include <QtCore/qbuffer.h>
#include <QtCore/qfile.h>
#include <QtGui/qfont.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpdfwriter.h>

#include "qfontengine_p.h"
#include "qtextlayout_p.h"
#include "qtextshaping_p.h"

#include <memory>
#include <vector>

namespace {

const char *const kDejaVu = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";

std::vector<unsigned char> levels(const char16_t *text) { return QtPrivate::bidiLevels(QString::fromUtf16(text)); }

std::vector<unsigned char> expected(std::initializer_list<int> values) {
    std::vector<unsigned char> out;
    for (const int v : values)
        out.push_back(static_cast<unsigned char>(v));
    return out;
}

// The characters the glyphs of a shaped line stand for, left to right, without spaces.
QString visual(const QtPrivate::ShapedLine &line) {
    QString out;
    for (const QtPrivate::LineGlyph &g : line.glyphs)
        if (g.codePoint != ' ')
            out.append(QChar(static_cast<char16_t>(g.codePoint)));
    return out;
}

} // namespace

class TestTextShaping : public QObject {
    Q_OBJECT

    std::shared_ptr<QFontEngine> m_engine;
    int m_fontId = -1;

    QFont font() const {
        QFont f(QStringLiteral("DejaVu Sans"));
        f.setPixelSize(24);
        return f;
    }

    bool haveFont() const { return m_engine != nullptr; }

private slots:
    void initTestCase() {
        if (!QFile::exists(QString::fromLatin1(kDejaVu)))
            return;
        m_fontId = QFontDatabase::addApplicationFont(QString::fromLatin1(kDejaVu));
        if (m_fontId < 0)
            return; // no FreeType
        m_engine = QFontEngine::create(font());
        if (m_engine->familyName() != QLatin1String("DejaVu Sans"))
            m_engine.reset();
    }

    void cleanupTestCase() {
        m_engine.reset();
        if (m_fontId >= 0)
            QFontDatabase::removeApplicationFont(m_fontId);
    }

    void needsShaping() {
        QVERIFY(!QtPrivate::needsShaping(QStringLiteral("Hello, world")));
        QVERIFY(!QtPrivate::needsShaping(QString::fromUtf16(u"na\u00efve caf\u00e9")));
        QVERIFY(QtPrivate::needsShaping(QString::fromUtf16(u"cafe\u0301")));               // combining acute
        QVERIFY(QtPrivate::needsShaping(QString::fromUtf16(u"\u05e9\u05dc\u05d5\u05dd"))); // Hebrew
        QVERIFY(QtPrivate::needsShaping(QString::fromUtf16(u"\u0633\u0644\u0627\u0645"))); // Arabic
        QVERIFY(QtPrivate::needsShaping(QString::fromUtf16(u"\u0928\u092e\u0938\u094d\u0924\u0947"))); // Devanagari
        QVERIFY(QtPrivate::needsShaping(QString::fromUtf16(u"\u0e2a\u0e27\u0e31\u0e2a\u0e14\u0e35"))); // Thai
        QVERIFY(QtPrivate::needsShaping(QString::fromUtf16(u"a\u200fb"))); // right-to-left mark
    }

    void bidiLevels() {
        QCOMPARE(levels(u"abc"), expected({0, 0, 0}));
        QCOMPARE(levels(u"\u05d0\u05d1"), expected({1, 1}));
        // Neutrals between two runs of different directions take the direction of the paragraph.
        QCOMPARE(levels(u"ab \u05d0\u05d1 cd"), expected({0, 0, 0, 1, 1, 0, 0, 0}));
        // Numbers in right-to-left text are left to right, one level up; spaces between them and Hebrew are Hebrew.
        QCOMPARE(levels(u"\u05d0 12"), expected({1, 1, 2, 2}));
        // After Arabic letters, European digits are Arabic numbers.
        QCOMPARE(levels(u"\u0628 12"), expected({1, 1, 2, 2}));
        // In left-to-right text a number after Hebrew is still a number, at level 2, and the space before it Hebrew.
        QCOMPARE(levels(u"a \u05d0 1"), expected({0, 0, 1, 1, 2}));
        // A separator between two numbers joins them; white space at the end of the line is at the paragraph level.
        QCOMPARE(levels(u"\u05d0 1.5 "), expected({1, 1, 2, 2, 2, 1}));
        // The first strong character decides the paragraph, so a line that starts in Hebrew is right to left.
        QCOMPARE(levels(u"\u05d0 a"), expected({1, 1, 2}));
        // A mark has the level of its base; a surrogate pair has one level for both halves.
        QCOMPARE(levels(u"\u05d0\u05b8b"), expected({1, 1, 2}));
        QCOMPARE(levels(u"\U00010900a"), expected({1, 1, 2}));
        // A tab is at the paragraph level.
        QCOMPARE(levels(u"\u05d0\t\u05d1"), expected({1, 1, 1}));
        QCOMPARE(levels(u"a\t\u05d0"), expected({0, 0, 1}));
    }

    void latinIsUnchanged() {
        if (!haveFont())
            QSKIP("DejaVu Sans is not installed, or Nt GUI was built without FreeType");
        const QString text = QStringLiteral("Typography AV");
        const QtPrivate::ShapedLine line = QtPrivate::shapeLine(*m_engine, text);
        QCOMPARE(qsizetype(line.glyphs.size()), text.size());
        // The shaper's advances and kerning are the ones the unshaped path uses, to within rounding of each glyph.
        const double unshaped = QtPrivate::textWidthF(*m_engine, text);
        QVERIFY2(
            std::abs(static_cast<double>(line.width64) / 64.0 - unshaped) <= 0.1 * static_cast<double>(text.size()),
            qPrintable(QStringLiteral("%1 against %2").arg(static_cast<double>(line.width64) / 64.0).arg(unshaped)));
        for (std::size_t i = 1; i < line.glyphs.size(); ++i)
            QVERIFY(line.glyphs[i].x64 > line.glyphs[i - 1].x64);
    }

    void hebrewIsRightToLeft() {
        if (!haveFont())
            QSKIP("DejaVu Sans is not installed, or Nt GUI was built without FreeType");
        // Alef bet is drawn bet first, at the left.
        QCOMPARE(visual(QtPrivate::shapeLine(*m_engine, QString::fromUtf16(u"\u05d0\u05d1"))),
                 QString::fromUtf16(u"\u05d1\u05d0"));
        // Left-to-right text with a Hebrew word and a number: "a", then the number, then the Hebrew word reversed.
        QCOMPARE(visual(QtPrivate::shapeLine(*m_engine, QString::fromUtf16(u"a \u05d0\u05d1 12"))),
                 QString::fromUtf16(u"a12\u05d1\u05d0"));
        // A right-to-left line with an English word keeps the word's letters in order.
        QCOMPARE(visual(QtPrivate::shapeLine(*m_engine, QString::fromUtf16(u"\u05d0 Nt \u05d1"))),
                 QString::fromUtf16(u"\u05d1Nt\u05d0"));
    }

    void arabicJoins() {
        if (!haveFont())
            QSKIP("DejaVu Sans is not installed, or Nt GUI was built without FreeType");
        // Without a shaper, beh beh beh takes its initial, medial and final forms, and lam alef is one ligature.
        QCOMPARE(QtPrivate::presentationForms(*m_engine, QString::fromUtf16(u"\u0628\u0628\u0628")),
                 QString::fromUtf16(u"\ufe91\ufe92\ufe90"));
        QCOMPARE(QtPrivate::presentationForms(*m_engine, QString::fromUtf16(u"\u0644\u0627")),
                 QString::fromUtf16(u"\ufefb"));
        QCOMPARE(QtPrivate::presentationForms(*m_engine, QString::fromUtf16(u"\u0628\u0644\u0627")),
                 QString::fromUtf16(u"\ufe91\ufefc"));
        // Alef joins only on its right, so the beh after it starts a word again; a mark between letters is skipped.
        QCOMPARE(QtPrivate::presentationForms(*m_engine, QString::fromUtf16(u"\u0627\u0628")),
                 QString::fromUtf16(u"\ufe8d\ufe8f"));
        QCOMPARE(QtPrivate::presentationForms(*m_engine, QString::fromUtf16(u"\u0628\u064e\u0628")),
                 QString::fromUtf16(u"\ufe91\u064e\ufe90"));
        // Latin and Hebrew are left as they are.
        QCOMPARE(QtPrivate::presentationForms(*m_engine, QString::fromUtf16(u"ab\u05d0")),
                 QString::fromUtf16(u"ab\u05d0"));

        const QtPrivate::ShapedLine joined = QtPrivate::shapeLine(*m_engine, QString::fromUtf16(u"\u0628\u0628"));
        QCOMPARE(joined.glyphs.size(), std::size_t(2));
        if (QFontEngine::canShape()) {
            // HarfBuzz picks the joined glyphs from the font's own tables: neither is the isolated beh.
            std::vector<QFontEngine::ShapedGlyph> alone;
            QVERIFY(m_engine->shape(QString::fromUtf16(u"\u0628"), 0, 1, true, alone));
            QCOMPARE(alone.size(), std::size_t(1));
            for (const QtPrivate::LineGlyph &g : joined.glyphs) {
                QVERIFY(g.index >= 0);
                QVERIFY(static_cast<unsigned>(g.index) != alone[0].index);
            }
        } else {
            // Drawn right to left: the final form on the left, the initial one on the right.
            QCOMPARE(joined.glyphs[0].codePoint, char32_t(0xfe90));
            QCOMPARE(joined.glyphs[1].codePoint, char32_t(0xfe91));
        }
    }

    void mirroring() {
        if (!haveFont())
            QSKIP("DejaVu Sans is not installed, or Nt GUI was built without FreeType");
        // In a right-to-left line "(alef)" is drawn as ")alef(" turned round: an opening parenthesis on the left.
        const QtPrivate::ShapedLine line = QtPrivate::shapeLine(*m_engine, QString::fromUtf16(u"\u05d0(\u05d1)"));
        QCOMPARE(line.glyphs.size(), std::size_t(4));
        const QtPrivate::LineGlyph &first = line.glyphs[0];
        if (first.index >= 0) {
            std::vector<QFontEngine::ShapedGlyph> paren;
            QVERIFY(m_engine->shape(QStringLiteral("("), 0, 1, false, paren));
            QCOMPARE(static_cast<unsigned>(first.index), paren[0].index);
        } else {
            QCOMPARE(first.codePoint, char32_t('('));
        }
    }

    void measuresAndDraws() {
        if (!haveFont())
            QSKIP("DejaVu Sans is not installed, or Nt GUI was built without FreeType");
        const QString arabic = QString::fromUtf16(u"\u0645\u0631\u062d\u0628\u0627 Nt");
        const QFontMetrics metrics(font());
        const int width = metrics.horizontalAdvance(arabic);
        QVERIFY(width > 0);
        QCOMPARE(width, static_cast<int>((QtPrivate::shapeLine(*m_engine, arabic).width64 + 32) >> 6));

        QImage image(width + 20, 40, QImage::Format_ARGB32);
        image.fill(Qt::white);
        {
            QPainter p(&image);
            p.setFont(font());
            p.setPen(Qt::black);
            p.drawText(QPoint(10, 30), arabic);
        }
        // Ink on both halves: the Arabic word is drawn on the right and "Nt" on the left.
        int left = 0;
        int right = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (qGray(image.pixel(x, y)) < 128)
                    (x < image.width() / 2 ? left : right) += 1;
        QVERIFY(left > 0);
        QVERIFY(right > 0);

        QPainterPath path;
        path.addText(QPointF(0, 30), font(), arabic);
        QVERIFY(!path.isEmpty());
        QVERIFY(path.boundingRect().width() > width / 2);
        QVERIFY(path.boundingRect().right() <= width + 2);
    }

    void pdf() {
        if (!haveFont())
            QSKIP("DejaVu Sans is not installed, or Nt GUI was built without FreeType");
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        {
            QPdfWriter writer(&buffer);
            QPainter p(&writer);
            p.setFont(font());
            p.drawText(QPoint(100, 100), QString::fromUtf16(u"\u05e9\u05dc\u05d5\u05dd \u0633\u0644\u0627\u0645"));
        }
        const QByteArray pdf = buffer.data();
        QVERIFY(pdf.startsWith("%PDF"));
        // Each glyph is a form XObject; the Hebrew word has four and the Arabic one at least three.
        QVERIFY(pdf.count("/Subtype /Form") >= 7);
    }
};

QTEST_MAIN(TestTextShaping)
#include "test_textshaping.moc"
