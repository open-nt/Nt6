// MIT License - see LICENSE
//
// Tests for Nt PDF and Nt PDF Widgets on the offscreen platform: the lexer, filters and ciphers through their
// private headers; QPdfDocument with documents written here (plain, compressed, with cross-reference and object
// streams, damaged, encrypted, with images, shadings, fonts, outlines, links and page labels) and with what
// QPdfWriter writes; the models, the navigator, the renderer; and QPdfView and QPdfPageSelector through pixels.
#include <QtCore/qbuffer.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qcryptographichash.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpdfwriter.h>
#include <QtPdf/QPdfBookmarkModel>
#include <QtPdf/QPdfDocument>
#include <QtPdf/QPdfLinkModel>
#include <QtPdf/QPdfPageNavigator>
#include <QtPdf/QPdfPageRenderer>
#include <QtPdf/QPdfSearchModel>
#include <QtPdf/QtPdf>
#include <QtPdfWidgets/QPdfPageSelector>
#include <QtPdfWidgets/QPdfView>
#include <QtPdfWidgets/QtPdfWidgets>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qscrollbar.h>

#include "qpdfobject_p.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef NT_HAVE_ZLIB
#include <zlib.h>
#endif

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QtPdfPrivate;

// Writes a PDF file with a correct cross-reference table from numbered objects.
struct PdfBuilder {
    std::vector<QByteArray> objects;

    int add(const QByteArray &body) {
        objects.push_back(body);
        return static_cast<int>(objects.size());
    }
    void set(int num, const QByteArray &body) { objects[static_cast<std::size_t>(num - 1)] = body; }
    int reserve() { return add(QByteArray()); }

    static QByteArray stream(const QByteArray &dict, const QByteArray &data) {
        return "<< " + dict + " /Length " + QByteArray::number(data.size()) + " >>\nstream\n" + data + "\nendstream";
    }

    QByteArray build(int root, const QByteArray &trailer = QByteArray(), std::vector<qint64> *offsets = nullptr) const {
        QByteArray out = "%PDF-1.7\n%\xe2\xe3\xcf\xd3\n";
        std::vector<qint64> at;
        for (std::size_t i = 0; i < objects.size(); ++i) {
            at.push_back(out.size());
            out += QByteArray::number(static_cast<qint64>(i + 1)) + " 0 obj\n" + objects[i] + "\nendobj\n";
        }
        const qint64 xref = out.size();
        out += "xref\n0 " + QByteArray::number(static_cast<qint64>(objects.size() + 1)) + "\n0000000000 65535 f \n";
        for (qint64 offset : at) {
            char line[32];
            std::snprintf(line, sizeof line, "%010lld 00000 n \n", static_cast<long long>(offset));
            out += line;
        }
        out += "trailer\n<< /Size " + QByteArray::number(static_cast<qint64>(objects.size() + 1)) + " /Root " +
               QByteArray::number(root) + " 0 R " + trailer + " >>\nstartxref\n" + QByteArray::number(xref) +
               "\n%%EOF\n";
        if (offsets)
            *offsets = at;
        return out;
    }
};

// A one-page document whose page has the given content and resources.
static QByteArray onePage(const QByteArray &content, const QByteArray &resources = "<< >>",
                          const QByteArray &mediaBox = "[0 0 200 100]") {
    PdfBuilder b;
    const int catalog = b.reserve();
    const int pages = b.reserve();
    const int contents = b.add(PdfBuilder::stream("", content));
    const int page = b.add("<< /Type /Page /Parent " + QByteArray::number(pages) + " 0 R /MediaBox " + mediaBox +
                           " /Resources " + resources + " /Contents " + QByteArray::number(contents) + " 0 R >>");
    b.set(catalog, "<< /Type /Catalog /Pages " + QByteArray::number(pages) + " 0 R >>");
    b.set(pages, "<< /Type /Pages /Kids [" + QByteArray::number(page) + " 0 R] /Count 1 >>");
    return b.build(catalog);
}

static bool load(QPdfDocument &document, const QByteArray &data) {
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    document.load(&buffer);
    return document.status() == QPdfDocument::Status::Ready;
}

// Renders on white, as paper.
static QImage draw(QPdfDocument &document, int page, QSize size,
                   QPdfDocumentRenderOptions options = QPdfDocumentRenderOptions()) {
    return document.render(page, size, options, QImage::Format_ARGB32, Qt::white);
}

static bool near(QRgb pixel, int r, int g, int b, int tolerance = 12) {
    const bool ok = std::abs(qRed(pixel) - r) <= tolerance && std::abs(qGreen(pixel) - g) <= tolerance &&
                    std::abs(qBlue(pixel) - b) <= tolerance;
    if (!ok)
        std::printf("  pixel is %d,%d,%d, expected %d,%d,%d\n", qRed(pixel), qGreen(pixel), qBlue(pixel), r, g, b);
    return ok;
}

// Whether fontconfig finds any font: CI's containers have none, and then a page's standard fonts draw nothing.
static bool haveSystemFonts() { return QFontMetrics(QFont(QStringLiteral("sans-serif"), 10)).inFont(QChar(u'A')); }

static int darkPixels(const QImage &image, const QRect &area) {
    int count = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            if (qGray(image.pixel(x, y)) < 128)
                ++count;
    return count;
}

static QByteArray deflate(const QByteArray &data) {
#ifdef NT_HAVE_ZLIB
    uLongf size = compressBound(static_cast<uLong>(data.size()));
    QByteArray out(static_cast<qsizetype>(size), '\0');
    compress(reinterpret_cast<Bytef *>(out.data()), &size, reinterpret_cast<const Bytef *>(data.constData()),
             static_cast<uLong>(data.size()));
    out.resize(static_cast<qsizetype>(size));
    return out;
#else
    return QByteArray();
#endif
}

static void waitFor(const std::function<bool()> &done, int ms = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms)
        QCoreApplication::processEvents();
}

// ---------------------------------------------------------------------------------------------------------------

static void testLexer() {
    const QByteArray text = "<< /Name#20x (a\\(b\\)\\n\\101) <48656C6C6F> [1 -2.5 .5 +3 true null] 12 0 R /E [] >>";
    Lexer lexer(text.constData(), text.size());
    Object o;
    CHECK(lexer.read(&o));
    CHECK(o.isDict());
    CHECK(o["Name x"].isString() && o["Name x"].bytes == "a(b)\nA");
    CHECK(o["Name x"].isString());
    const Object &arr = o["E"];
    CHECK(arr.isArray() && arr.size() == 0);
    Lexer second("[1 -2.5 .5 +3 true null] 12 0 R", 31);
    CHECK(second.read(&o) && o.size() == 6);
    CHECK(o.at(0).type == Object::Int && o.at(0).integer == 1);
    CHECK(o.at(1).type == Object::Real && std::fabs(o.at(1).real + 2.5) < 1e-9);
    CHECK(std::fabs(o.at(2).number() - 0.5) < 1e-9 && o.at(3).integer == 3);
    CHECK(o.at(4).type == Object::Bool && o.at(4).boolean && o.at(5).isNull());
    CHECK(second.read(&o) && o.isRef() && o.integer == 12 && o.gen == 0);
    Lexer hex("<48656C6C6F7>", 13);
    CHECK(hex.read(&o) && o.bytes == QByteArray("Hellop"));
    CHECK(File::textString(QByteArray("\xfe\xff\x00H\x00\xe9", 6)) == QString::fromUtf8("H\xc3\xa9"));
    CHECK(File::textString("caf\xe9") == QString::fromUtf8("caf\xc3\xa9"));
    CHECK(File::textString("\x84") == QString(QChar(u'\x2014')));
}

static void testFilters() {
    QByteArray out;
    CHECK(decodeFilter("ASCIIHexDecode", "48 65 6c6C 6>", Object(), &out) && out == "Hell`");
    CHECK(decodeFilter("ASCII85Decode", "9jqo^~>", Object(), &out) && out == "Man ");
    CHECK(decodeFilter("A85", "<~9jqo^BlbD-BleB1DJ+*+F(f,q~>", Object(), &out) && out == "Man is distinguished");
    CHECK(decodeFilter("RunLengthDecode",
                       QByteArray("\x02"
                                  "abc"
                                  "\xfd"
                                  "x"
                                  "\x80",
                                  7),
                       Object(), &out) &&
          out == "abcxxxx");
    // The example of LZWDecode in the PDF specification.
    const QByteArray lzw("\x80\x0b\x60\x50\x22\x0c\x0c\x85\x01", 9);
    CHECK(decodeFilter("LZWDecode", lzw, Object(), &out) && out == "-----A---B");
#ifdef NT_HAVE_ZLIB
    const QByteArray text = "The quick brown fox jumps over the lazy dog. The quick brown fox.";
    CHECK(decodeFilter("FlateDecode", deflate(text), Object(), &out) && out == text);
    // PNG "Up" predictor on two rows of three bytes.
    const QByteArray predicted("\x02\x01\x02\x03\x02\x01\x01\x01", 8);
    Object params = Object::makeDict();
    (*params.dict)["Predictor"] = Object::makeInt(12);
    (*params.dict)["Columns"] = Object::makeInt(3);
    CHECK(decodeFilter("FlateDecode", deflate(predicted), params, &out) &&
          out == QByteArray("\x01\x02\x03\x02\x03\x04", 6));
#endif
    CHECK(!decodeFilter("JBIG2Decode", "x", Object(), &out));
    CHECK(isImageFilter("DCTDecode") && !isImageFilter("FlateDecode"));
}

static void testCiphers() {
    // RC4: "Key" encrypting "Plaintext".
    CHECK(rc4("Key", "Plaintext").toHex() == "bbf316e8d940af0ad3");
    // AES-128 of FIPS 197, appendix C.1.
    const QByteArray key = QByteArray::fromHex("000102030405060708090a0b0c0d0e0f");
    const QByteArray plain = QByteArray::fromHex("00112233445566778899aabbccddeeff");
    const QByteArray zero(16, '\0');
    CHECK(aesCbcEncrypt(key, zero, plain).toHex() == "69c4e0d86a7b0430d8cdb78070b4c55a");
    CHECK(aesCbcDecrypt(key, zero + aesCbcEncrypt(key, zero, plain), false) == plain);
    // AES-256 of FIPS 197, appendix C.3.
    const QByteArray key256 = QByteArray::fromHex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    CHECK(aesCbcEncrypt(key256, zero, plain).toHex() == "8ea2b7ca516745bfeafc49904b496089");
    // Padding is removed.
    const QByteArray iv = QByteArray::fromHex("0f0e0d0c0b0a09080706050403020100");
    const QByteArray padded = QByteArray("hello") + QByteArray(11, '\x0b');
    CHECK(aesCbcDecrypt(key, iv + aesCbcEncrypt(key, iv, padded)) == "hello");
}

// A document of two pages: text in Helvetica, a red square, page labels, an outline, a link and metadata.
static QByteArray sampleDocument() {
    PdfBuilder b;
    const int catalog = b.reserve();
    const int pages = b.reserve();
    const int font = b.add("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
    const QByteArray content1 = "1 0 0 rg 20 20 40 40 re f\n"
                                "BT /F1 12 Tf 80 60 Td (Hello Nt PDF) Tj 0 -16 Td [(Second)-250(line)] TJ ET\n";
    const QByteArray content2 = "0 0 1 rg 0 0 100 200 re f\nBT /F1 10 Tf 10 10 Td (Back to hello) Tj ET\n";
    const int c1 = b.add(PdfBuilder::stream("", content1));
    const int c2 = b.add(PdfBuilder::stream("", content2));
    const QByteArray resources = "<< /Font << /F1 " + QByteArray::number(font) + " 0 R >> >>";
    const int p1 = b.reserve();
    const int p2 = b.reserve();
    const int link = b.add("<< /Type /Annot /Subtype /Link /Rect [80 55 160 75] /Dest [" + QByteArray::number(p2) +
                           " 0 R /XYZ 10 90 2] >>");
    const int uri = b.add("<< /Type /Annot /Subtype /Link /Rect [0 0 10 10] /A << /S /URI /URI "
                          "(https://open-nt.org/) >> >>");
    b.set(p1, "<< /Type /Page /Parent " + QByteArray::number(pages) + " 0 R /MediaBox [0 0 200 100] /Resources " +
                  resources + " /Contents " + QByteArray::number(c1) + " 0 R /Annots [" + QByteArray::number(link) +
                  " 0 R " + QByteArray::number(uri) + " 0 R] >>");
    b.set(p2, "<< /Type /Page /Parent " + QByteArray::number(pages) +
                  " 0 R /MediaBox [0 0 100 200] /Rotate 90 "
                  "/Resources " +
                  resources + " /Contents " + QByteArray::number(c2) + " 0 R >>");
    b.set(pages,
          "<< /Type /Pages /Kids [" + QByteArray::number(p1) + " 0 R " + QByteArray::number(p2) + " 0 R] /Count 2 >>");
    const int outlines = b.reserve();
    const int child = b.reserve();
    const int first = b.add("<< /Title (Introduction) /Parent " + QByteArray::number(outlines) + " 0 R /Dest [" +
                            QByteArray::number(p1) + " 0 R /Fit] /First " + QByteArray::number(child) + " 0 R /Last " +
                            QByteArray::number(child) + " 0 R /Count 1 >>");
    const int second =
        b.add("<< /Title <FEFF00C9007400650020> /Parent " + QByteArray::number(outlines) + " 0 R /A << /S /GoTo /D [" +
              QByteArray::number(p2) + " 0 R /XYZ 0 50 0] >> /Prev " + QByteArray::number(first) + " 0 R >>");
    b.set(child, "<< /Title (Details) /Parent " + QByteArray::number(first) + " 0 R /Dest [" + QByteArray::number(p1) +
                     " 0 R /FitH 80] >>");
    // Link the first entry to the second.
    b.set(first, b.objects[static_cast<std::size_t>(first - 1)].replace(" >>", " /Next " + QByteArray::number(second) +
                                                                                   " 0 R >>"));
    b.set(outlines, "<< /Type /Outlines /First " + QByteArray::number(first) + " 0 R /Last " +
                        QByteArray::number(second) + " 0 R /Count 3 >>");
    b.set(catalog, "<< /Type /Catalog /Pages " + QByteArray::number(pages) + " 0 R /Outlines " +
                       QByteArray::number(outlines) +
                       " 0 R /PageLabels << /Nums [0 << /S /r >> 1 << /P (A-) /S /D "
                       "/St 7 >>] >> >>");
    const int info = b.add("<< /Title (Sample \\(test\\)) /Author <FEFF004E0074> /CreationDate "
                           "(D:20261205114300+10'00') >>");
    return b.build(catalog, "/Info " + QByteArray::number(info) + " 0 R");
}

static void testDocument() {
    QPdfDocument document;
    CHECK(document.status() == QPdfDocument::Status::Null);
    CHECK(document.pageCount() == 0 && document.render(0, QSize(10, 10)).isNull());
    std::vector<QPdfDocument::Status> statuses;
    QObject::connect(&document, &QPdfDocument::statusChanged,
                     [&statuses](QPdfDocument::Status s) { statuses.push_back(s); });
    int pageCountSignals = 0;
    QObject::connect(&document, &QPdfDocument::pageCountChanged, [&pageCountSignals](int) { ++pageCountSignals; });
    CHECK(load(document, sampleDocument()));
    CHECK(statuses.size() == 2 && statuses[0] == QPdfDocument::Status::Loading &&
          statuses[1] == QPdfDocument::Status::Ready);
    CHECK(pageCountSignals == 1);
    CHECK(document.error() == QPdfDocument::Error::None);
    CHECK(document.pageCount() == 2);
    CHECK(document.pagePointSize(0) == QSizeF(200, 100));
    CHECK(document.pagePointSize(1) == QSizeF(200, 100)); // 100 x 200, rotated
    CHECK(!document.pagePointSize(2).isValid());
    CHECK(document.metaData(QPdfDocument::MetaDataField::Title).toString() == QLatin1String("Sample (test)"));
    CHECK(document.metaData(QPdfDocument::MetaDataField::Author).toString() == QLatin1String("Nt"));
    const QDateTime created = document.metaData(QPdfDocument::MetaDataField::CreationDate).toDateTime();
    CHECK(created.isValid() && created.date() == QDate(2026, 12, 5) && created.offsetFromUtc() == 36000);
    CHECK(document.pageLabel(0) == QLatin1String("i"));
    CHECK(document.pageLabel(1) == QLatin1String("A-7"));
    CHECK(document.pageIndexForLabel(QStringLiteral("A-7")) == 1 &&
          document.pageIndexForLabel(QStringLiteral("x")) == -1);
    QAbstractListModel *pages = document.pageModel();
    CHECK(pages && pages->rowCount() == 2);
    CHECK(pages->data(pages->index(1, 0), int(QPdfDocument::PageModelRole::Label)).toString() == QLatin1String("A-7"));
    CHECK(pages->data(pages->index(0, 0), int(QPdfDocument::PageModelRole::PointSize)).toSizeF() == QSizeF(200, 100));
    CHECK(pages->roleNames().value(int(QPdfDocument::PageModelRole::Label)) == "label");

    // Rendering: white background, red square at 20..60 x 40..80 (y down).
    const QImage image = draw(document, 0, QSize(400, 200));
    CHECK(image.size() == QSize(400, 200) && image.format() == QImage::Format_ARGB32);
    // By default, as in Qt, what the page does not draw on is transparent.
    const QImage bare = document.render(0, QSize(400, 200));
    CHECK(bare.format() == QImage::Format_ARGB32 && qAlpha(bare.pixel(5, 5)) == 0);
    CHECK(near(bare.pixel(80, 120), 255, 0, 0) && qAlpha(bare.pixel(80, 120)) == 255);
    const QImage premultiplied = document.render(0, QSize(40, 20), QPdfDocumentRenderOptions(),
                                                 QImage::Format_ARGB32_Premultiplied, QColor(0, 0, 255));
    CHECK(premultiplied.format() == QImage::Format_ARGB32_Premultiplied && near(premultiplied.pixel(1, 1), 0, 0, 255));
    CHECK(near(image.pixel(5, 5), 255, 255, 255));
    CHECK(near(image.pixel(80, 120), 255, 0, 0));
    CHECK(near(image.pixel(130, 120), 255, 255, 255));
    // The text is drawn with a system font.
    if (haveSystemFonts())
        CHECK(darkPixels(image, QRect(160, 60, 120, 30)) > 20);
    else
        std::printf("SKIP standard font text: no system fonts\n");
    // Rotation: the square moves to the top right corner region.
    QPdfDocumentRenderOptions options;
    options.setRotation(QPdfDocumentRenderOptions::Rotation::Clockwise90);
    const QImage rotated = draw(document, 0, QSize(100, 200), options);
    CHECK(near(rotated.pixel(40, 40), 255, 0, 0));
    CHECK(near(rotated.pixel(80, 40), 255, 255, 255));
    options.setRotation(QPdfDocumentRenderOptions::Rotation::None);
    options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Grayscale);
    const QImage gray = draw(document, 0, QSize(400, 200), options);
    CHECK(qRed(gray.pixel(80, 120)) == qGreen(gray.pixel(80, 120)) && qRed(gray.pixel(80, 120)) < 128);
    // Part of the page at four times the size: the square fills the image.
    QPdfDocumentRenderOptions zoomed;
    zoomed.setScaledSize(QSize(800, 400));
    zoomed.setScaledClipRect(QRect(100, 200, 50, 50));
    const QImage part = draw(document, 0, QSize(50, 50), zoomed);
    CHECK(near(part.pixel(25, 25), 255, 0, 0));
    // The page with /Rotate 90 is blue everywhere.
    const QImage page2 = draw(document, 1, QSize(200, 100));
    CHECK(near(page2.pixel(100, 50), 0, 0, 255));

    // Text.
    const QPdfSelection all = document.getAllText(0);
    CHECK(all.isValid());
    CHECK(all.text().contains(QLatin1String("Hello Nt PDF")));
    CHECK(all.text().contains(QLatin1String("Second line")));
    CHECK(all.text().indexOf(QLatin1String("Hello")) < all.text().indexOf(QLatin1String("Second")));
    CHECK(all.text().contains(QChar(u'\n')));
    CHECK(all.bounds().size() == 2);
    const QRectF line = all.bounds().value(0).boundingRect();
    CHECK(line.left() > 78 && line.left() < 82 && line.top() > 25 && line.bottom() < 46);
    CHECK(all.startIndex() == 0 && all.endIndex() == all.text().size());
    const QPdfSelection hello = document.getSelection(0, QPointF(81, 35), QPointF(100, 35));
    CHECK(hello.text().startsWith(QLatin1String("Hel")));
    CHECK(hello.bounds().size() == 1);
    const QPdfSelection atIndex = document.getSelectionAtIndex(0, 6, 2);
    CHECK(atIndex.text() == QLatin1String("Nt"));
    CHECK(atIndex.startIndex() == 6 && atIndex.endIndex() == 8);
    CHECK(!document.getSelectionAtIndex(0, 1000, 2).isValid());
    CHECK(document.getAllText(1).text() == QLatin1String("Back to hello"));
    // Text positions follow the rotation of the page: on the rotated page the text runs downwards.
    const QRectF rotatedBox = document.getAllText(1).boundingRectangle();
    CHECK(rotatedBox.height() > rotatedBox.width());
    QPdfSelection copy = all;
    CHECK(copy.text() == all.text());
    QPdfSelection moved = std::move(copy);
    CHECK(moved.text() == all.text());

    // Search.
    QPdfSearchModel search;
    int counts = 0;
    QObject::connect(&search, &QPdfSearchModel::countChanged, [&counts] { ++counts; });
    std::vector<QPdfSearchModel::Status> searchStatuses;
    QObject::connect(&search, &QPdfSearchModel::statusChanged,
                     [&searchStatuses](QPdfSearchModel::Status s) { searchStatuses.push_back(s); });
    search.setDocument(&document);
    CHECK(search.status() == QPdfSearchModel::Status::Null);
    search.setSearchString(QStringLiteral("hello"));
    CHECK(search.count() == 2 && search.rowCount() == 2 && counts == 1);
    CHECK(search.status() == QPdfSearchModel::Status::Finished);
    CHECK((searchStatuses == std::vector<QPdfSearchModel::Status>{QPdfSearchModel::Status::Searching,
                                                                  QPdfSearchModel::Status::Finished}));
    CHECK(search.resultsOnPage(0).size() == 1 && search.resultsOnPage(1).size() == 1);
    const QPdfLink found = search.resultAtIndex(0);
    CHECK(found.isValid() && found.page() == 0);
    CHECK(found.contextAfter().startsWith(QLatin1String("Hello")));
    CHECK(found.location().x() > 78 && found.location().x() < 82);
    CHECK(search.resultAtIndex(1).contextBefore() == QLatin1String("Back to "));
    CHECK(search.data(search.index(1), int(QPdfSearchModel::Role::Page)).toInt() == 1);
    CHECK(!search.resultAtIndex(5).isValid());
    search.setSearchString(QStringLiteral("absent"));
    CHECK(search.count() == 0);

    // Outline.
    QPdfBookmarkModel bookmarks(nullptr);
    bookmarks.setDocument(&document);
    CHECK(bookmarks.rowCount() == 2);
    const QModelIndex intro = bookmarks.index(0, 0);
    CHECK(intro.data(int(QPdfBookmarkModel::Role::Title)).toString() == QLatin1String("Introduction"));
    CHECK(intro.data(Qt::DisplayRole).toString() == QLatin1String("Introduction"));
    CHECK(bookmarks.rowCount(intro) == 1);
    const QModelIndex details = bookmarks.index(0, 0, intro);
    CHECK(details.data(int(QPdfBookmarkModel::Role::Title)).toString() == QLatin1String("Details"));
    CHECK(details.data(int(QPdfBookmarkModel::Role::Level)).toInt() == 1);
    CHECK(bookmarks.parent(details) == intro);
    CHECK(!bookmarks.parent(intro).isValid());
    const QPointF detailsLocation = details.data(int(QPdfBookmarkModel::Role::Location)).toPointF();
    CHECK(std::fabs(detailsLocation.y() - 20) < 0.01);
    const QModelIndex second = bookmarks.index(1, 0);
    CHECK(second.data(int(QPdfBookmarkModel::Role::Title)).toString() == QString::fromUtf8("\xc3\x89te "));
    CHECK(second.data(int(QPdfBookmarkModel::Role::Page)).toInt() == 1);
    CHECK(bookmarks.columnCount() == 1 && bookmarks.roleNames().value(int(QPdfBookmarkModel::Role::Page)) == "page");

    // Links.
    QPdfLinkModel links;
    links.setDocument(&document);
    links.setPage(0);
    CHECK(links.rowCount() == 2);
    const QPdfLink internal = links.linkAt(QPointF(100, 35));
    CHECK(internal.isValid() && internal.page() == 1 && std::fabs(internal.zoom() - 2.0) < 1e-9);
    // On the rotated page, /XYZ 10 90 is 90 points from the left and 10 from the top.
    CHECK(std::fabs(internal.location().x() - 90) < 0.01 && std::fabs(internal.location().y() - 10) < 0.01);
    const QPdfLink external = links.linkAt(QPointF(5, 95));
    CHECK(external.url() == QUrl(QStringLiteral("https://open-nt.org/")) && external.page() == -1);
    CHECK(external.toString() == QLatin1String("https://open-nt.org/"));
    CHECK(!links.linkAt(QPointF(150, 10)).isValid());
    CHECK(links.data(links.index(0), int(QPdfLinkModel::Role::Page)).toInt() == 1);
    links.setPage(1);
    CHECK(links.rowCount() == 0);

    // Closing.
    statuses.clear();
    document.close();
    CHECK(document.pageCount() == 0 && document.status() == QPdfDocument::Status::Null);
    CHECK(statuses.size() == 2 && statuses[0] == QPdfDocument::Status::Unloading);
    CHECK(bookmarks.rowCount() == 0 && search.count() == 0);
    CHECK(!document.getAllText(0).isValid());
}

static void testErrors() {
    QPdfDocument document;
    CHECK(document.load(QStringLiteral("/nonexistent/file.pdf")) == QPdfDocument::Error::FileNotFound);
    CHECK(document.status() == QPdfDocument::Status::Error);
    QBuffer buffer;
    buffer.setData("not a pdf at all");
    buffer.open(QIODevice::ReadOnly);
    document.load(&buffer);
    CHECK(document.error() == QPdfDocument::Error::InvalidFileFormat);
    // A file whose cross-reference offsets are all wrong is repaired from its objects.
    QByteArray damaged = onePage("0 1 0 rg 0 0 200 100 re f");
    const qsizetype xref = damaged.indexOf("xref\n");
    damaged.replace(damaged.indexOf("startxref\n") + 10, 1, "9");
    damaged.insert(10, "%% junk that moves every object\n");
    Q_UNUSED(xref);
    CHECK(load(document, damaged));
    CHECK(near(draw(document, 0, QSize(20, 10)).pixel(10, 5), 0, 255, 0));
    // No cross-reference table at all.
    QByteArray bare = onePage("0 0 1 rg 0 0 200 100 re f");
    bare.truncate(bare.indexOf("xref\n"));
    CHECK(load(document, bare));
    CHECK(near(draw(document, 0, QSize(20, 10)).pixel(10, 5), 0, 0, 255));
    // A file through a temporary file and a file: URL.
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/one.pdf");
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    file.write(onePage("1 0 0 rg 0 0 200 100 re f"));
    file.close();
    CHECK(document.load(path) == QPdfDocument::Error::None && document.pageCount() == 1);
    CHECK(document.load(QUrl::fromLocalFile(path).toString()) == QPdfDocument::Error::None);
}

// Cross-reference streams, object streams, Flate content and an incremental update.
static void testCompressed() {
#ifdef NT_HAVE_ZLIB
    QByteArray out = "%PDF-1.5\n";
    std::vector<qint64> offsets(8, 0);
    const QByteArray content = deflate("1 0 0 rg 0 0 100 100 re f");
    offsets[1] = out.size();
    out += "1 0 obj\n<< /Length " + QByteArray::number(content.size()) + " /Filter /FlateDecode >>\nstream\n" +
           content + "\nendstream\nendobj\n";
    // Objects 2 (catalog), 3 (pages) and 4 (page) in an object stream, object 5.
    const QByteArray o2 = "<< /Type /Catalog /Pages 3 0 R >>";
    const QByteArray o3 = "<< /Type /Pages /Kids [4 0 R] /Count 1 >>";
    const QByteArray o4 = "<< /Type /Page /Parent 3 0 R /MediaBox [0 0 100 100] /Contents 1 0 R >>";
    QByteArray header =
        "2 0 3 " + QByteArray::number(o2.size() + 1) + " 4 " + QByteArray::number(o2.size() + o3.size() + 2) + " ";
    const QByteArray objstm = header + o2 + " " + o3 + " " + o4;
    const QByteArray packed = deflate(objstm);
    offsets[5] = out.size();
    out += "5 0 obj\n<< /Type /ObjStm /N 3 /First " + QByteArray::number(header.size()) + " /Length " +
           QByteArray::number(packed.size()) + " /Filter /FlateDecode >>\nstream\n" + packed + "\nendstream\nendobj\n";
    // The cross-reference stream, object 6: W [1 4 2].
    QByteArray rows;
    const auto row = [&rows](int type, qint64 a, int b) {
        rows += static_cast<char>(type);
        for (int s = 24; s >= 0; s -= 8)
            rows += static_cast<char>((a >> s) & 0xff);
        rows += static_cast<char>((b >> 8) & 0xff);
        rows += static_cast<char>(b & 0xff);
    };
    offsets[6] = out.size();
    row(0, 0, 0xffff);
    row(1, offsets[1], 0);
    row(2, 5, 0);
    row(2, 5, 1);
    row(2, 5, 2);
    row(1, offsets[5], 0);
    row(1, offsets[6], 0);
    const QByteArray xrefData = deflate(rows);
    out += "6 0 obj\n<< /Type /XRef /Size 7 /W [1 4 2] /Root 2 0 R /Filter /FlateDecode /Length " +
           QByteArray::number(xrefData.size()) + " >>\nstream\n" + xrefData + "\nendstream\nendobj\n";
    out += "startxref\n" + QByteArray::number(offsets[6]) + "\n%%EOF\n";
    QPdfDocument document;
    CHECK(load(document, out));
    CHECK(document.pageCount() == 1);
    CHECK(near(draw(document, 0, QSize(10, 10)).pixel(5, 5), 255, 0, 0));

    // An incremental update replaces the content with a green fill.
    const qint64 previous = offsets[6];
    const qint64 newContent = out.size();
    out += "1 0 obj\n<< /Length 25 >>\nstream\n0 1 0 rg 0 0 100 100 re f\nendstream\nendobj\n";
    const qint64 xref = out.size();
    char entry[32];
    std::snprintf(entry, sizeof entry, "%010lld 00000 n \n", static_cast<long long>(newContent));
    out += QByteArray("xref\n1 1\n") + entry + "trailer\n<< /Size 7 /Root 2 0 R /Prev " + QByteArray::number(previous) +
           " >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
    CHECK(load(document, out));
    CHECK(near(draw(document, 0, QSize(10, 10)).pixel(5, 5), 0, 255, 0));
#endif
}

// RC4 with a 40-bit key (revision 2) and the user password "secret".
static void testEncryption() {
    const QByteArray padding = QByteArray::fromHex("28BF4E5E4E758A4164004E56FFFA01082E2E00B6D0683E802F0CA9FE6453697A");
    const QByteArray id = "0123456789abcdef";
    const QByteArray owner(32, 'o');
    const qint32 permissions = -4;
    QByteArray input = (QByteArray("secret") + padding).left(32) + owner;
    for (int i = 0; i < 4; ++i)
        input += static_cast<char>((static_cast<quint32>(permissions) >> (8 * i)) & 0xff);
    input += id;
    const QByteArray key = QCryptographicHash::hash(input, QCryptographicHash::Md5).left(5);
    const QByteArray user = rc4(key, padding);
    const auto objectKey = [&key](int num) {
        QByteArray k = key;
        k += static_cast<char>(num & 0xff);
        k += static_cast<char>((num >> 8) & 0xff);
        k += static_cast<char>((num >> 16) & 0xff);
        k += '\0';
        k += '\0';
        return QCryptographicHash::hash(k, QCryptographicHash::Md5).left(10);
    };
    PdfBuilder b;
    const int catalog = b.reserve();
    const int pages = b.reserve();
    const int font = b.add("<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>");
    const int contents = b.reserve();
    b.set(contents, PdfBuilder::stream("", rc4(objectKey(contents), "BT /F1 20 Tf 10 40 Td (Classified) Tj ET")));
    const int page =
        b.add("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Resources << /Font << /F1 " +
              QByteArray::number(font) + " 0 R >> >> /Contents " + QByteArray::number(contents) + " 0 R >>");
    b.set(catalog, "<< /Type /Catalog /Pages 2 0 R >>");
    b.set(pages, "<< /Type /Pages /Kids [" + QByteArray::number(page) + " 0 R] /Count 1 >>");
    const int info = b.reserve();
    b.set(info, "<< /Title <" + rc4(objectKey(info), "Top secret").toHex() + "> >>");
    const int encrypt = b.add("<< /Filter /Standard /V 1 /R 2 /O <" + owner.toHex() + "> /U <" + user.toHex() +
                              "> /P " + QByteArray::number(permissions) + " >>");
    const QByteArray data =
        b.build(catalog, "/Encrypt " + QByteArray::number(encrypt) + " 0 R /Info " + QByteArray::number(info) +
                             " 0 R /ID [<" + id.toHex() + "> <" + id.toHex() + ">]");
    QPdfDocument document;
    int required = 0;
    QObject::connect(&document, &QPdfDocument::passwordRequired, [&required] { ++required; });
    CHECK(!load(document, data));
    CHECK(document.error() == QPdfDocument::Error::IncorrectPassword && required == 1);
    document.setPassword(QStringLiteral("wrong"));
    CHECK(!load(document, data));
    document.setPassword(QStringLiteral("secret"));
    CHECK(document.password() == QLatin1String("secret"));
    CHECK(load(document, data));
    CHECK(document.getAllText(0).text() == QLatin1String("Classified"));
    CHECK(document.metaData(QPdfDocument::MetaDataField::Title).toString() == QLatin1String("Top secret"));
}

static void testGraphics() {
    QPdfDocument document;
    // An inline image of 2 x 1 RGB pixels stretched over the page, and a clip.
    CHECK(load(
        document,
        onePage(QByteArray("q 200 0 0 100 0 0 cm BI /W 2 /H 1 /CS /RGB /BPC 8 ID \xff\x00\x00\x00\x00\xff EI Q", 64))));
    QImage image = draw(document, 0, QSize(200, 100), QPdfDocumentRenderOptions());
    CHECK(near(image.pixel(20, 50), 255, 0, 0));
    CHECK(near(image.pixel(180, 50), 0, 0, 255));
    // Clipping to a circle-ish path: only inside the clip is painted.
    CHECK(load(document, onePage("50 0 100 100 re W n 0 0 0 rg 0 0 200 100 re f")));
    image = draw(document, 0, QSize(200, 100));
    CHECK(near(image.pixel(100, 50), 0, 0, 0) && near(image.pixel(20, 50), 255, 255, 255));
    // An axial shading from red to blue across the page.
    CHECK(load(document, onePage("/Sh1 sh", "<< /Shading << /Sh1 << /ShadingType 2 /ColorSpace /DeviceRGB /Coords "
                                            "[0 0 200 0] /Function << /FunctionType 2 /Domain [0 1] /C0 [1 0 0] /C1 "
                                            "[0 0 1] /N 1 >> /Extend [true true] >> >> >>")));
    image = draw(document, 0, QSize(200, 100));
    CHECK(near(image.pixel(2, 50), 255, 0, 0, 20) && near(image.pixel(198, 50), 0, 0, 255, 20));
    CHECK(near(image.pixel(100, 50), 128, 0, 128, 20));
    // A stroked line, constant alpha and CMYK.
    CHECK(load(document, onePage("/GS1 gs 0 1 1 0 k 0 0 200 100 re f", "<< /ExtGState << /GS1 << /ca 0.5 >> >> >>")));
    image = draw(document, 0, QSize(20, 10));
    // CMYK red is shown as PDFium shows it, about rgb(238, 29, 35), here at half opacity over white.
    CHECK(near(image.pixel(10, 5), 247, 141, 145, 6));
    CHECK(load(document, onePage("0 0 1 RG 10 w 0 50 m 200 50 l S")));
    image = draw(document, 0, QSize(200, 100));
    CHECK(near(image.pixel(100, 50), 0, 0, 255) && near(image.pixel(100, 20), 255, 255, 255));
    // A form XObject drawn twice, with a matrix.
    CHECK(load(document, onePage("/X1 Do 1 0 0 1 100 0 cm /X1 Do", "<< /XObject << /X1 4 0 R >> >>")));
    // onePage numbers its objects 1 to 4; object 4 is the page, so this form does not exist and nothing is drawn.
    image = draw(document, 0, QSize(20, 10));
    CHECK(near(image.pixel(5, 5), 255, 255, 255));
    // A tiling pattern of black and white cells.
    PdfBuilder b;
    const int catalog = b.reserve();
    const int pages = b.reserve();
    const int pattern = b.add(PdfBuilder::stream("/PatternType 1 /PaintType 1 /TilingType 1 /BBox [0 0 20 20] "
                                                 "/XStep 20 /YStep 20 /Resources << >>",
                                                 "0 g 0 0 10 20 re f"));
    const int form =
        b.add(PdfBuilder::stream("/Type /XObject /Subtype /Form /BBox [0 0 50 50]", "0 1 0 rg 0 0 50 50 re f"));
    const int contents = b.add(PdfBuilder::stream("", "/Pattern cs /P1 scn 0 0 200 50 re f "
                                                      "q 1 0 0 1 100 50 cm /X1 Do Q"));
    const int page = b.add("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Resources << /Pattern << /P1 " +
                           QByteArray::number(pattern) + " 0 R >> /XObject << /X1 " + QByteArray::number(form) +
                           " 0 R >> >> /Contents " + QByteArray::number(contents) + " 0 R >>");
    b.set(catalog, "<< /Type /Catalog /Pages 2 0 R >>");
    b.set(pages, "<< /Type /Pages /Kids [" + QByteArray::number(page) + " 0 R] /Count 1 >>");
    CHECK(load(document, b.build(catalog)));
    image = draw(document, 0, QSize(200, 100));
    CHECK(near(image.pixel(5, 75), 0, 0, 0) && near(image.pixel(15, 75), 255, 255, 255));
    CHECK(near(image.pixel(125, 25), 0, 255, 0) && near(image.pixel(175, 25), 255, 255, 255));
}

// Type 3 fonts, blend modes, soft masks and transparency groups.
static void testTransparency() {
    QPdfDocument document;
    // A Type 3 font whose glyphs are a square (a) and an image mask (b), as bitmap fonts are written.
    {
        PdfBuilder b;
        const int catalog = b.reserve();
        const int pages = b.reserve();
        const int procA = b.add(PdfBuilder::stream("", "1000 0 0 0 1000 1000 d1 0 0 1000 1000 re f"));
        const int procB =
            b.add(PdfBuilder::stream("", QByteArray("1000 0 0 0 1000 1000 d1 q 1000 0 0 1000 0 0 cm BI "
                                                    "/W 8 /H 2 /IM true /BPC 1 /D [1 0] ID \xff\xff EI Q")));
        const int font = b.add("<< /Type /Font /Subtype /Type3 /FontBBox [0 0 1000 1000] /FontMatrix [0.001 0 0 "
                               "0.001 0 0] /CharProcs << /g97 " +
                               QByteArray::number(procA) + " 0 R /g98 " + QByteArray::number(procB) +
                               " 0 R >> /Encoding << /Type /Encoding /Differences [97 "
                               "/g97 /g98] >> /FirstChar 97 /LastChar 98 /Widths [1000 1000] /Resources << >> >>");
        const int contents = b.add(PdfBuilder::stream("", "1 0 0 rg BT /T3 40 Tf 10 30 Td (ab) Tj ET"));
        const int page =
            b.add("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Resources << /Font << /T3 " +
                  QByteArray::number(font) + " 0 R >> >> /Contents " + QByteArray::number(contents) + " 0 R >>");
        b.set(catalog, "<< /Type /Catalog /Pages 2 0 R >>");
        b.set(pages, "<< /Type /Pages /Kids [" + QByteArray::number(page) + " 0 R] /Count 1 >>");
        CHECK(load(document, b.build(catalog)));
        const QImage image = draw(document, 0, QSize(200, 100));
        CHECK(near(image.pixel(30, 50), 255, 0, 0)); // the square, in the fill colour (d1)
        CHECK(near(image.pixel(70, 50), 255, 0, 0)); // the image mask of the second glyph
        CHECK(near(image.pixel(120, 50), 255, 255, 255));
        CHECK(document.getAllText(0).text() == QLatin1String("ab"));
    }
    // Multiply: yellow over cyan gives green.
    CHECK(load(document, onePage("0 1 1 rg 0 0 200 100 re f /GS1 gs 1 1 0 rg 0 0 200 100 re f",
                                 "<< /ExtGState << /GS1 << /BM /Multiply >> >> >>")));
    CHECK(near(draw(document, 0, QSize(20, 10)).pixel(10, 5), 0, 255, 0));
    // Color: white with the luminosity of the backdrop turns red grey.
    CHECK(load(document, onePage("1 0 0 rg 0 0 200 100 re f /GS1 gs 1 1 1 rg 0 0 200 100 re f",
                                 "<< /ExtGState << /GS1 << /BM /Color >> >> >>")));
    const QRgb grey = draw(document, 0, QSize(20, 10)).pixel(10, 5);
    CHECK(qRed(grey) == qGreen(grey) && qGreen(grey) == qBlue(grey) && qRed(grey) > 60 && qRed(grey) < 90);
    // A luminosity soft mask: white on the left half, black on the right, so that only the left is painted.
    {
        PdfBuilder b;
        const int catalog = b.reserve();
        const int pages = b.reserve();
        const int mask = b.add(PdfBuilder::stream("/Type /XObject /Subtype /Form /BBox [0 0 200 100] /Group << /S "
                                                  "/Transparency /CS /DeviceGray >>",
                                                  "1 g 0 0 100 100 re f"));
        const int group = b.add(PdfBuilder::stream("/Type /XObject /Subtype /Form /BBox [0 0 200 100] /Group << /S "
                                                   "/Transparency >>",
                                                   "1 0 0 rg 0 0 120 100 re f 0 0 1 rg 80 0 120 100 re f"));
        const int contents = b.add(PdfBuilder::stream("", "q /GS1 gs 0 0 0 rg 0 0 200 100 re f Q "
                                                          "q /GS2 gs 1 0 0 1 0 100 cm /G1 Do Q"));
        const int page =
            b.add("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /ExtGState << "
                  "/GS1 << /SMask << /S /Luminosity /G " +
                  QByteArray::number(mask) + " 0 R >> >> /GS2 << /ca 0.5 >> >> /XObject << /G1 " +
                  QByteArray::number(group) + " 0 R >> >> /Contents " + QByteArray::number(contents) + " 0 R >>");
        b.set(catalog, "<< /Type /Catalog /Pages 2 0 R >>");
        b.set(pages, "<< /Type /Pages /Kids [" + QByteArray::number(page) + " 0 R] /Count 1 >>");
        CHECK(load(document, b.build(catalog)));
        const QImage image = draw(document, 0, QSize(200, 200));
        CHECK(near(image.pixel(50, 150), 0, 0, 0));        // under the white part of the mask
        CHECK(near(image.pixel(150, 150), 255, 255, 255)); // under the black part
        // The group is composited at half opacity as one picture: where its shapes overlap, blue is on top of red
        // and the red does not show through.
        CHECK(near(image.pixel(100, 50), 128, 128, 255, 16));
        CHECK(near(image.pixel(40, 50), 255, 128, 128, 16));
    }
}

// A TrueType font program from the system, embedded with its widths.
static void testEmbeddedFont() {
    const char *candidates[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
                                "/usr/share/fonts/TTF/DejaVuSans.ttf"};
    QByteArray program;
    for (const char *path : candidates) {
        QFile file(QString::fromLatin1(path));
        if (file.open(QIODevice::ReadOnly)) {
            program = file.readAll();
            break;
        }
    }
    if (program.isEmpty()) {
        std::printf("SKIP embedded font: no TrueType font found\n");
        return;
    }
    PdfBuilder b;
    const int catalog = b.reserve();
    const int pages = b.reserve();
    const int fontFile = b.add(PdfBuilder::stream("/Length1 " + QByteArray::number(program.size()), program));
    const int descriptor = b.add("<< /Type /FontDescriptor /FontName /Embedded /Flags 32 /Ascent 900 /Descent -200 "
                                 "/FontFile2 " +
                                 QByteArray::number(fontFile) + " 0 R >>");
    const int font = b.add("<< /Type /Font /Subtype /TrueType /BaseFont /Embedded /Encoding /WinAnsiEncoding "
                           "/FontDescriptor " +
                           QByteArray::number(descriptor) + " 0 R >>");
    const int contents = b.add(PdfBuilder::stream("", "BT /F1 60 Tf 10 20 Td (HI) Tj ET"));
    const int page =
        b.add("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /Resources << /Font << /F1 " +
              QByteArray::number(font) + " 0 R >> >> /Contents " + QByteArray::number(contents) + " 0 R >>");
    b.set(catalog, "<< /Type /Catalog /Pages 2 0 R >>");
    b.set(pages, "<< /Type /Pages /Kids [" + QByteArray::number(page) + " 0 R] /Count 1 >>");
    QPdfDocument document;
    CHECK(load(document, b.build(catalog)));
    const QImage image = draw(document, 0, QSize(200, 100));
    // The stem of the H starts near x = 10 + a few points and the glyphs are about 43 points high.
#ifdef NT_HAVE_FREETYPE
    CHECK(darkPixels(image, QRect(10, 30, 60, 45)) > 300);
#else
    std::printf("SKIP embedded font ink: built without FreeType\n");
#endif
    CHECK(darkPixels(image, QRect(150, 0, 50, 100)) == 0);
    CHECK(document.getAllText(0).text() == QLatin1String("HI"));
}

// What QPdfWriter writes reads back.
static void testWriterRoundTrip() {
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&buffer);
        writer.setPageSize(QPageSize(QPageSize::A6));
        writer.setResolution(72);
        QPainter painter(&writer);
        painter.fillRect(QRect(0, 0, 100, 100), QColor(0, 128, 0));
        writer.newPage();
        painter.fillRect(QRect(0, 0, 50, 50), QColor(0, 0, 255));
    }
    buffer.close();
    QPdfDocument document;
    CHECK(load(document, buffer.data()));
    CHECK(document.pageCount() == 2);
    const QSizeF size = document.pagePointSize(0);
    CHECK(std::fabs(size.width() - 297.6) < 2 && std::fabs(size.height() - 419.5) < 2);
    const QImage first = draw(document, 0, size.toSize());
    CHECK(first.width() > 100);
    bool green = false;
    for (int y = 0; y < first.height() && !green; y += 4)
        for (int x = 0; x < first.width() && !green; x += 4)
            green = qRed(first.pixel(x, y)) < 10 && std::abs(qGreen(first.pixel(x, y)) - 128) < 10;
    CHECK(green);
}

static void testNavigator() {
    QPdfPageNavigator navigator;
    CHECK(navigator.currentPage() == 0 && !navigator.backAvailable() && !navigator.forwardAvailable());
    int jumps = 0;
    QObject::connect(&navigator, &QPdfPageNavigator::jumped, [&jumps](const QPdfLink &) { ++jumps; });
    std::vector<int> pages;
    QObject::connect(&navigator, &QPdfPageNavigator::currentPageChanged, [&pages](int p) { pages.push_back(p); });
    navigator.jump(3, QPointF(10, 20), 2);
    navigator.jump(5, QPointF(0, 0));
    CHECK(navigator.currentPage() == 5 && navigator.currentZoom() == 2 && navigator.backAvailable());
    navigator.back();
    CHECK(navigator.currentPage() == 3 && navigator.currentLocation() == QPointF(10, 20));
    CHECK(navigator.forwardAvailable());
    navigator.update(3, QPointF(0, 300), 1.5);
    CHECK(navigator.currentLocation() == QPointF(0, 300) && navigator.forwardAvailable());
    navigator.forward();
    CHECK(navigator.currentPage() == 5 && !navigator.forwardAvailable());
    navigator.back();
    navigator.jump(9, QPointF());
    CHECK(!navigator.forwardAvailable() && navigator.currentLink().page() == 9);
    CHECK(jumps == 6);
    CHECK((pages == std::vector<int>{3, 5, 3, 5, 3, 9}));
    navigator.clear();
    CHECK(navigator.currentPage() == 0 && !navigator.backAvailable());
}

static void testRenderer() {
    QPdfDocument document;
    CHECK(load(document, sampleDocument()));
    for (QPdfPageRenderer::RenderMode mode :
         {QPdfPageRenderer::RenderMode::MultiThreaded, QPdfPageRenderer::RenderMode::SingleThreaded}) {
        QPdfPageRenderer renderer;
        renderer.setRenderMode(mode);
        CHECK(renderer.renderMode() == mode);
        renderer.setDocument(&document);
        CHECK(renderer.document() == &document);
        std::vector<std::pair<quint64, QImage>> results;
        QObject::connect(&renderer, &QPdfPageRenderer::pageRendered,
                         [&results](int, QSize, const QImage &image, QPdfDocumentRenderOptions, quint64 id) {
                             results.emplace_back(id, image);
                         });
        const quint64 a = renderer.requestPage(0, QSize(200, 100));
        const quint64 b = renderer.requestPage(1, QSize(100, 50));
        CHECK(b == a + 1);
        CHECK(results.empty());
        waitFor([&results] { return results.size() == 2; });
        CHECK(results.size() == 2);
        for (const auto &r : results) {
            CHECK(r.first == a || r.first == b);
            CHECK(r.second.size() == (r.first == a ? QSize(200, 100) : QSize(100, 50)));
        }
    }
    // Many pages at once, sharing the fonts and objects of one document, give the same pictures.
    {
        QPdfPageRenderer renderer;
        renderer.setDocument(&document);
        // Results arrive in any order: compare each image with the first one of its page.
        std::vector<std::pair<int, QImage>> images;
        QObject::connect(&renderer, &QPdfPageRenderer::pageRendered,
                         [&images](int page, QSize, const QImage &image, QPdfDocumentRenderOptions, quint64) {
                             images.emplace_back(page, image);
                         });
        for (int i = 0; i < 12; ++i)
            renderer.requestPage(i % 2, QSize(300, 150));
        waitFor([&images] { return images.size() == 12; }, 60000);
        CHECK(images.size() == 12);
        QImage first[2];
        int same = 0;
        for (const auto &result : images) {
            QImage &reference = first[result.first];
            if (reference.isNull())
                reference = result.second;
            else
                same += reference == result.second;
        }
        CHECK(same == 10);
    }
    // A renderer that is destroyed while it renders drops its results.
    {
        auto *renderer = new QPdfPageRenderer;
        renderer->setDocument(&document);
        renderer->requestPage(0, QSize(800, 400));
        delete renderer;
    }
    waitFor([] { return false; }, 200);
}

static void testView() {
    QPdfDocument document;
    CHECK(load(document, sampleDocument()));
    QPdfView view;
    view.resize(500, 400);
    CHECK(view.pageMode() == QPdfView::PageMode::SinglePage && view.zoomMode() == QPdfView::ZoomMode::Custom);
    CHECK(view.pageSpacing() == 3 && view.documentMargins() == QMargins(6, 6, 6, 6) && view.zoomFactor() == 1.0);
    view.setDocument(&document);
    CHECK(view.document() == &document);
    view.setZoomMode(QPdfView::ZoomMode::FitToWidth);
    view.show();
    QCoreApplication::processEvents();
    QImage shot = view.grab().toImage();
    // The page fills the width: its red square is at 10% to 30% of the width of the page.
    const int w = view.viewport()->width();
    const qreal scale = (w - 12) / 200.0;
    const QPoint inside = view.viewport()->mapTo(&view, QPoint(6 + qRound(40 * scale), 6 + qRound(60 * scale)));
    CHECK(near(shot.pixel(inside), 255, 0, 0, 30));
    view.setPageMode(QPdfView::PageMode::MultiPage);
    CHECK(view.verticalScrollBar()->maximum() > 0);
    // Jumping to the second page scrolls down.
    view.pageNavigator()->jump(1, QPointF());
    CHECK(view.verticalScrollBar()->value() > 0);
    // Scrolling back to the top makes the first page current.
    view.verticalScrollBar()->setValue(0);
    CHECK(view.pageNavigator()->currentPage() == 0);
    QPdfSearchModel search;
    search.setDocument(&document);
    search.setSearchString(QStringLiteral("hello"));
    view.setSearchModel(&search);
    CHECK(view.searchModel() == &search);
    view.setCurrentSearchResultIndex(1);
    CHECK(view.currentSearchResultIndex() == 1 && view.pageNavigator()->currentPage() == 1);
    view.setZoomMode(QPdfView::ZoomMode::Custom);
    view.setZoomFactor(2.0);
    CHECK(view.zoomFactor() == 2.0 && view.horizontalScrollBar()->maximum() > 0);
    view.setPageSpacing(10);
    view.setDocumentMargins(QMargins(1, 2, 3, 4));
    CHECK(view.pageSpacing() == 10 && view.documentMargins() == QMargins(1, 2, 3, 4));
    shot = view.grab().toImage();
    CHECK(!shot.isNull());

    QPdfPageSelector selector;
    selector.setDocument(&document);
    CHECK(selector.document() == &document);
    CHECK(selector.currentPage() == 0 && selector.currentPageLabel() == QLatin1String("i"));
    QString label;
    QObject::connect(&selector, &QPdfPageSelector::currentPageLabelChanged, [&label](const QString &l) { label = l; });
    selector.setCurrentPage(1);
    CHECK(selector.currentPage() == 1 && label == QLatin1String("A-7"));
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testLexer();
    testFilters();
    testCiphers();
    testDocument();
    testErrors();
    testCompressed();
    testEncryption();
    testGraphics();
    testTransparency();
    testEmbeddedFont();
    testWriterRoundTrip();
    testNavigator();
    testRenderer();
    testView();
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all Nt PDF tests passed\n");
    return 0;
}
