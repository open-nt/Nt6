// MIT License - see LICENSE
//
// The Nt GUI functions added for Qt applications that need them: font families, hints and stretch, application
// fonts, fractional metrics, scaled images, text outlines, the image reader, shortcuts and native key codes. Runs on
// the offscreen platform.
#include <QtTest>

#include <QtCore/qbuffer.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qurl.h>
#include <QtCore/qurlquery.h>
#include <QtGui/qevent.h>
#include <QtGui/qfont.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qfontinfo.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qimage.h>
#include <QtGui/qaction.h>
#include <QtGui/qundogroup.h>
#include <QtGui/qundostack.h>
#include <QtGui/qimagereader.h>
#include <QtGui/qimagewriter.h>
#include <QtGui/qmatrix4x4.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpixmap.h>
#include <QtGui/qshortcut.h>
#include <QtGui/qwindow.h>

#include "platforms/offscreen/qoffscreenintegration_p.h"
#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"

#include <cmath>
#include <memory>

namespace {

const char *const kDejaVu = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";

} // namespace

// Appends text to a document; consecutive appends merge, and an append of nothing is obsolete.
class Append : public QUndoCommand {
public:
    Append(QString *document, const QString &text, QUndoCommand *parent = nullptr)
        : QUndoCommand("append " + text + "\nAppend", parent), m_document(document), m_text(text) {
        setObsolete(text.isEmpty());
    }
    void redo() override { m_document->append(m_text); }
    void undo() override { m_document->chop(m_text.size()); }
    int id() const override { return merging ? 1 : -1; }
    bool mergeWith(const QUndoCommand *other) override {
        m_text += static_cast<const Append *>(other)->m_text;
        setText("append " + m_text + "\nAppend");
        return true;
    }
    static inline bool merging = false;

private:
    QString *m_document;
    QString m_text;
};

class TestGuiAdditions : public QObject {
    Q_OBJECT
private slots:
    void strokedRoundedRectStaysInsideItsBounds();
    void windowSizeLimitsAndVisibility();
    void imageIsGrayscale();
    void fontInfoFixedPitchIsTheMatchedFace();
    void windowFlagsScreenStacking();
    void offscreenConfigFile();
    void letterAndWordSpacing();
    void rgba8888Images();
    void overloadOfAndLogging();
    void normalMatrix();
    void fontFamiliesHintsStretch();
    void fontMetricsF();
    void styleHintChoosesGenericFamily();
    void applicationFonts();
    void imageScaled();
    void pixmapScaled();
    void painterPathAddText();
    void urlSetQuery();
    void imageReader();
    void imageWriter();
    void shortcutOnWindow();
    void shortcutContexts();
    void keyEventNativeCodes();
    void undoStack();
    void undoMacrosAndLimit();
    void undoGroup();
};

void TestGuiAdditions::undoStack() {
    QString doc;
    QUndoStack stack;
    QCOMPARE(stack.count(), 0);
    QVERIFY(stack.isClean() && stack.isActive() && !stack.canUndo() && !stack.canRedo());
    QSignalSpy indexes(&stack, &QUndoStack::indexChanged);
    QSignalSpy cleans(&stack, &QUndoStack::cleanChanged);
    QSignalSpy undoTexts(&stack, &QUndoStack::undoTextChanged);

    stack.push(new Append(&doc, "hazel"));
    stack.push(new Append(&doc, "nut"));
    QCOMPARE(doc, QString("hazelnut"));
    QCOMPARE(stack.count(), 2);
    QCOMPARE(stack.index(), 2);
    QCOMPARE(stack.text(1), QString("append nut"));
    QCOMPARE(stack.undoText(), QString("Append"));
    QCOMPARE(stack.command(0)->text(), QString("append hazel"));
    QVERIFY(stack.command(5) == nullptr && stack.text(-1).isEmpty());
    QVERIFY(!stack.isClean() && stack.canUndo() && !stack.canRedo());
    QCOMPARE(indexes.count(), 2);
    QCOMPARE(cleans.count(), 1);

    stack.undo();
    QCOMPARE(doc, QString("hazel"));
    QVERIFY(stack.canRedo() && stack.redoText() == "Append");
    stack.redo();
    QCOMPARE(doc, QString("hazelnut"));
    stack.setIndex(0);
    QVERIFY(doc.isEmpty() && stack.isClean());
    stack.setIndex(99);
    QCOMPARE(doc, QString("hazelnut"));

    // The clean state.
    stack.setClean();
    QVERIFY(stack.isClean() && stack.cleanIndex() == 2);
    stack.undo();
    QVERIFY(!stack.isClean());
    stack.redo();
    QVERIFY(stack.isClean());
    stack.resetClean();
    QVERIFY(!stack.isClean() && stack.cleanIndex() == -1);

    // A push throws away what could be redone.
    stack.undo();
    stack.push(new Append(&doc, "s"));
    QCOMPARE(doc, QString("hazels"));
    QCOMPARE(stack.count(), 2);
    QVERIFY(!stack.canRedo());

    // Merging, and obsolete commands.
    Append::merging = true;
    stack.push(new Append(&doc, "o"));
    stack.push(new Append(&doc, "me"));
    QCOMPARE(doc, QString("hazelsome"));
    QCOMPARE(stack.count(), 2);
    QCOMPARE(stack.text(1), QString("append some"));
    stack.undo();
    QCOMPARE(doc, QString("hazel"));
    stack.setClean();
    stack.redo();
    stack.push(new Append(&doc, "x")); // the top is not where the stack is clean: merges
    QCOMPARE(stack.count(), 2);
    stack.setIndex(1);
    stack.setClean();
    stack.push(new Append(&doc, "y")); // the stack is clean at the top: does not merge
    QCOMPARE(stack.count(), 2);
    QCOMPARE(stack.text(1), QString("append y"));
    Append::merging = false;
    const int before = stack.count();
    stack.push(new Append(&doc, QString()));
    QCOMPARE(stack.count(), before);

    // The actions follow the stack.
    QObject owner;
    QAction *undo = stack.createUndoAction(&owner);
    QAction *redo = stack.createRedoAction(&owner, "Do again");
    QVERIFY(undo->parent() == &owner && undo->isEnabled() && !redo->isEnabled());
    QCOMPARE(undo->text(), QString("Undo Append"));
    QCOMPARE(redo->text(), QString("Do again"));
    QCOMPARE(undo->shortcut(), QKeySequence(QKeySequence::Undo));
    undo->trigger();
    QVERIFY(redo->isEnabled() && redo->text() == "Do again Append");
    QCOMPARE(doc, QString("hazel"));
    redo->trigger();
    QCOMPARE(doc, QString("hazely"));
    QVERIFY(undoTexts.count() > 0);

    stack.clear();
    QVERIFY(stack.count() == 0 && stack.isClean() && !undo->isEnabled() && undo->text() == "Undo");
}

void TestGuiAdditions::undoMacrosAndLimit() {
    QString doc;
    QUndoStack stack;

    // A macro is one step; nothing can be undone while it is open.
    stack.beginMacro("type");
    stack.push(new Append(&doc, "pe"));
    QVERIFY(!stack.canUndo() && stack.index() == 0);
    stack.beginMacro("inner");
    stack.push(new Append(&doc, "ca"));
    stack.endMacro();
    stack.push(new Append(&doc, "n"));
    stack.endMacro();
    QCOMPARE(doc, QString("pecan"));
    QCOMPARE(stack.count(), 1);
    QCOMPARE(stack.index(), 1);
    QCOMPARE(stack.command(0)->childCount(), 3);
    QCOMPARE(stack.command(0)->child(1)->childCount(), 1);
    QVERIFY(stack.command(0)->child(9) == nullptr);
    stack.undo();
    QVERIFY(doc.isEmpty());
    stack.redo();
    QCOMPARE(doc, QString("pecan"));

    // A command with children does and undoes them.
    auto *parent = new QUndoCommand("both");
    new Append(&doc, "1", parent);
    new Append(&doc, "2", parent);
    stack.push(parent);
    QCOMPARE(doc, QString("pecan12"));
    stack.undo();
    QCOMPARE(doc, QString("pecan"));
    stack.clear();
    doc.clear();

    // The undo limit keeps the newest commands.
    stack.setUndoLimit(2);
    QCOMPARE(stack.undoLimit(), 2);
    stack.setClean();
    for (const char *t : {"a", "b", "c"})
        stack.push(new Append(&doc, t));
    QCOMPARE(stack.count(), 2);
    QCOMPARE(stack.text(0), QString("append b"));
    QCOMPARE(stack.cleanIndex(), -1);
    stack.setIndex(0);
    QCOMPARE(doc, QString("a"));
    QTest::ignoreMessage(QtWarningMsg,
                         "QUndoStack::setUndoLimit(): an undo limit can only be set when the stack is empty");
    stack.setUndoLimit(5); // not while there are commands
    QCOMPARE(stack.undoLimit(), 2);

    // A text with a newline gives two texts.
    QUndoCommand plain("only");
    QCOMPARE(plain.actionText(), QString("only"));
    plain.setText("Move item\nMove");
    QCOMPARE(plain.text(), QString("Move item"));
    QCOMPARE(plain.actionText(), QString("Move"));
    QCOMPARE(plain.id(), -1);
}

void TestGuiAdditions::undoGroup() {
    QString a, b;
    QUndoGroup group;
    QVERIFY(group.activeStack() == nullptr && !group.canUndo() && group.isClean());
    auto *first = new QUndoStack(&group);
    auto *second = new QUndoStack(&group);
    group.addStack(first);
    group.addStack(second);
    group.addStack(first);
    QCOMPARE(group.stacks().size(), 2);
    QVERIFY(!first->isActive());
    QSignalSpy actives(&group, &QUndoGroup::activeStackChanged);
    QSignalSpy canUndos(&group, &QUndoGroup::canUndoChanged);

    QObject owner;
    QAction *undo = group.createUndoAction(&owner);
    QVERIFY(!undo->isEnabled() && undo->text() == "Undo");
    first->push(new Append(&a, "almond"));
    QVERIFY(!undo->isEnabled()); // the stack is not active
    first->setActive();
    QVERIFY(group.activeStack() == first && first->isActive() && undo->isEnabled());
    QCOMPARE(undo->text(), QString("Undo Append"));
    QCOMPARE(actives.count(), 1);
    undo->trigger();
    QVERIFY(a.isEmpty() && group.canRedo() && group.redoText() == "Append");
    group.redo();
    QCOMPARE(a, QString("almond"));

    group.setActiveStack(second);
    QVERIFY(!undo->isEnabled() && !first->isActive());
    second->push(new Append(&b, "brazil"));
    QVERIFY(undo->isEnabled() && group.undoText() == "Append");
    group.undo();
    QVERIFY(b.isEmpty() && a == "almond");
    QVERIFY(canUndos.count() > 0);

    // A stack that leaves, or is deleted, is no longer active.
    group.removeStack(second);
    QVERIFY(group.activeStack() == nullptr && group.stacks() == QList<QUndoStack *>{first});
    QVERIFY(second->isActive()); // in no group
    first->setActive();
    delete first;
    QVERIFY(group.activeStack() == nullptr && group.stacks().isEmpty());
    QUndoGroup other;
    other.addStack(second);
    QUndoGroup third;
    third.addStack(second); // moves from one group to another
    QVERIFY(other.stacks().isEmpty() && third.stacks() == QList<QUndoStack *>{second});
    second->setActive(false);
    QVERIFY(third.activeStack() == nullptr);
}

void TestGuiAdditions::fontFamiliesHintsStretch() {
    QFont font(QString::fromLatin1("Noto Sans"), 12);
    QCOMPARE(font.families(), QStringList{QString::fromLatin1("Noto Sans")});
    QCOMPARE(font.styleHint(), QFont::AnyStyle);
    QCOMPARE(font.styleStrategy(), QFont::PreferDefault);
    QCOMPARE(font.stretch(), int(QFont::AnyStretch));

    font.setFamilies({QString::fromLatin1("Nasalization"), QString::fromLatin1("DejaVu Sans")});
    QCOMPARE(font.family(), QString::fromLatin1("Nasalization"));
    QCOMPARE(font.families().size(), 2);
    font.setFamily(QString::fromLatin1("DejaVu Serif"));
    QCOMPARE(font.families(), QStringList{QString::fromLatin1("DejaVu Serif")});

    font.setStyleHint(QFont::Monospace, QFont::PreferQuality);
    QCOMPARE(font.styleHint(), QFont::Monospace);
    QCOMPARE(font.styleStrategy(), QFont::PreferQuality);
    QCOMPARE(QFont::TypeWriter, QFont::Courier);
    font.setStretch(QFont::Condensed);
    QCOMPARE(font.stretch(), 75);
    font.setStretch(5000); // out of range: ignored
    QCOMPARE(font.stretch(), 75);

    QFont other = font;
    QVERIFY(other == font);
    other.setStretch(QFont::Expanded);
    QVERIFY(other != font);
}

void TestGuiAdditions::fontMetricsF() {
    QFont font(QString::fromLatin1("DejaVu Sans"));
    font.setPixelSize(20);
    const QFontMetrics fm(font);
    const QFontMetricsF fmf(font);
    QCOMPARE(fmf.ascent(), qreal(fm.ascent()));
    QCOMPARE(fmf.height(), qreal(fm.height()));
    QCOMPARE(fmf.lineSpacing(), qreal(fm.lineSpacing()));
    const QString text = QString::fromLatin1("Hello, Nt");
    QVERIFY(std::abs(fmf.horizontalAdvance(text) - fm.horizontalAdvance(text)) <= 1.0);
    QVERIFY(fmf.horizontalAdvance(QChar(u'W')) > fmf.horizontalAdvance(QChar(u'i')) ||
            !fmf.inFont(QChar(u'W')));
    QCOMPARE(fmf.horizontalAdvance(text, 0), qreal(0));
    QCOMPARE(QFontMetricsF(fm).ascent(), fmf.ascent());
    QFontMetricsF assigned(QFont(QString::fromLatin1("DejaVu Serif")));
    assigned = fm;
    QCOMPARE(assigned.height(), fmf.height());
    QCOMPARE(fmf.size(0, text).height(), qreal(fm.size(0, text).height()));
    QVERIFY(fmf.elidedText(text, Qt::ElideRight, 1000) == text);
}

void TestGuiAdditions::styleHintChoosesGenericFamily() {
    // A family that does not exist, with the Monospace hint: the fallback is the monospace generic family, so all
    // characters are as wide.
    QFont font(QString::fromLatin1("No Such Family Here"));
    font.setPixelSize(16);
    font.setStyleHint(QFont::Monospace);
    const QFontMetricsF fm(font);
    if (fm.horizontalAdvance(QString::fromLatin1("M")) == 0 || !fm.inFont(QChar(u'M')))
        QSKIP("no fonts available");
    QFont generic(QString::fromLatin1("monospace"));
    generic.setPixelSize(16);
    const QFontMetricsF gm(generic);
    if (gm.horizontalAdvance(QString::fromLatin1("iiii")) != gm.horizontalAdvance(QString::fromLatin1("MMMM")))
        QSKIP("no monospace font is installed");
    QCOMPARE(fm.horizontalAdvance(QString::fromLatin1("iiii")), fm.horizontalAdvance(QString::fromLatin1("MMMM")));
}

void TestGuiAdditions::applicationFonts() {
    if (!QFile::exists(QString::fromLatin1(kDejaVu)))
        QSKIP("DejaVu Sans is not installed");
    QCOMPARE(QFontDatabase::addApplicationFont(QString::fromLatin1("/no/such/font.ttf")), -1);
    QCOMPARE(QFontDatabase::addApplicationFontFromData(QByteArray("not a font")), -1);
    const int id = QFontDatabase::addApplicationFont(QString::fromLatin1(kDejaVu));
    if (id < 0)
        QSKIP("Nt GUI was built without FreeType");
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    QCOMPARE(families, QStringList{QString::fromLatin1("DejaVu Sans")});
    QVERIFY(QFontDatabase::families().contains(QString::fromLatin1("DejaVu Sans")));
    QVERIFY(QFontDatabase::hasFamily(QString::fromLatin1("dejavu sans")));
    QFont font(families.first());
    font.setPixelSize(18);
    QVERIFY(QFontMetricsF(font).horizontalAdvance(QString::fromLatin1("Nt")) > 0);
    QVERIFY(QFontDatabase::removeApplicationFont(id));
    QVERIFY(!QFontDatabase::removeApplicationFont(id));
    QVERIFY(QFontDatabase::applicationFontFamilies(id).isEmpty());
    QVERIFY(!QFontDatabase::removeAllApplicationFonts());
    QVERIFY(QFontDatabase::isFixedPitch(QString::fromLatin1("DejaVu Sans Mono")) ||
            !QFontDatabase::hasFamily(QString::fromLatin1("DejaVu Sans Mono")));
    QCOMPARE(QFontDatabase::systemFont(QFontDatabase::FixedFont).family(), QString::fromLatin1("monospace"));
}

void TestGuiAdditions::imageScaled() {
    QImage image(40, 20, QImage::Format_ARGB32_Premultiplied);
    image.fill(qRgb(200, 50, 10));
    QCOMPARE(image.scaled(10, 10).size(), QSize(10, 10));
    QCOMPARE(image.scaled(10, 10, Qt::KeepAspectRatio).size(), QSize(10, 5));
    QCOMPARE(image.scaled(10, 10, Qt::KeepAspectRatioByExpanding).size(), QSize(20, 10));
    QCOMPARE(image.scaledToWidth(80).size(), QSize(80, 40));
    QCOMPARE(image.scaledToHeight(5).size(), QSize(10, 5));
    QVERIFY(image.scaled(0, 10).isNull());
    QVERIFY(QImage().scaled(10, 10).isNull());
    const QImage smooth = image.scaled(QSize(100, 50), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QCOMPARE(smooth.size(), QSize(100, 50));
    QCOMPARE(smooth.pixel(50, 25), qRgb(200, 50, 10));
    QCOMPARE(smooth.pixel(0, 0), qRgb(200, 50, 10));

    // A two-colour image keeps its halves, nearest or smooth, away from the seam.
    QImage halves(4, 2, QImage::Format_RGB32);
    halves.fill(Qt::black);
    for (int y = 0; y < 2; ++y)
        for (int x = 2; x < 4; ++x)
            halves.setPixel(x, y, qRgb(255, 255, 255));
    const QImage big = halves.scaled(40, 20);
    QCOMPARE(big.format(), QImage::Format_RGB32);
    QCOMPARE(big.pixel(5, 10), qRgb(0, 0, 0));
    QCOMPARE(big.pixel(35, 10), qRgb(255, 255, 255));

    // At a device pixel ratio of 2 the whole image is scaled, not a doubled corner of it, and the ratio is kept.
    QImage hiDpi = halves;
    hiDpi.setDevicePixelRatio(2.0);
    const QImage down = hiDpi.scaled(QSize(2, 1));
    QCOMPARE(down.devicePixelRatio(), 2.0);
    QCOMPARE(down.pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(down.pixel(1, 0), qRgb(255, 255, 255));
    const QImage up = hiDpi.scaled(40, 20);
    QCOMPARE(up.pixel(5, 10), qRgb(0, 0, 0));
    QCOMPARE(up.pixel(35, 10), qRgb(255, 255, 255));
}

void TestGuiAdditions::pixmapScaled() {
    QPixmap pixmap(30, 10);
    pixmap.fill(Qt::red);
    QCOMPARE(pixmap.scaled(QSize(15, 15), Qt::KeepAspectRatio, Qt::SmoothTransformation).size(), QSize(15, 5));
    QCOMPARE(pixmap.scaledToWidth(60).size(), QSize(60, 20));
    QCOMPARE(pixmap.scaledToHeight(5).size(), QSize(15, 5));
    QCOMPARE(pixmap.scaled(6, 2).toImage().pixel(3, 1), qRgb(255, 0, 0));
}

void TestGuiAdditions::painterPathAddText() {
    QFont font(QString::fromLatin1("DejaVu Sans"));
    font.setPixelSize(40);
    QPainterPath path;
    path.addText(QPointF(10, 60), font, QString::fromLatin1("Nt"));
    if (path.isEmpty())
        QSKIP("Nt GUI was built without FreeType");
    const QRectF bounds = path.boundingRect();
    QVERIFY(bounds.left() >= 10.0 && bounds.left() < 20.0);
    QVERIFY(bounds.bottom() <= 61.0 && bounds.bottom() > 50.0); // sits on the baseline
    QVERIFY(bounds.top() < 40.0);                               // rises above it
    QVERIFY(bounds.width() > 30.0);
    QVERIFY(path.contains(QPointF(bounds.left() + 3, bounds.center().y()))); // the stem of the N

    // Filled with a painter, the outline paints pixels where the text is.
    QImage image(120, 80, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.fillPath(path, Qt::black);
    painter.end();
    QCOMPARE(image.pixel(bounds.toAlignedRect().left() + 3, qRound(bounds.center().y())), qRgb(0, 0, 0));

    QPainterPath empty;
    empty.addText(0, 0, font, QString());
    QVERIFY(empty.isEmpty());
}

void TestGuiAdditions::urlSetQuery() {
    QUrl url(QString::fromLatin1("https://tiles.example.org/map"));
    QUrlQuery query;
    query.addQueryItem(QString::fromLatin1("z"), QString::fromLatin1("12"));
    query.addQueryItem(QString::fromLatin1("name"), QString::fromLatin1("a b&c"));
    url.setQuery(query);
    QVERIFY(url.hasQuery());
    QCOMPARE(QUrlQuery(url).queryItemValue(QString::fromLatin1("name")), QString::fromLatin1("a b&c"));
    QCOMPARE(QUrlQuery(url).queryItemValue(QString::fromLatin1("z")), QString::fromLatin1("12"));
    url.setQuery(QUrlQuery());
    QVERIFY(!url.hasQuery());
}

void TestGuiAdditions::imageReader() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QImage image(32, 16, QImage::Format_ARGB32);
    image.fill(qRgba(10, 20, 30, 255));
    const QString path = dir.filePath(QString::fromLatin1("picture.png"));
    QVERIFY(image.save(path));

    QImageReader reader(path);
    QVERIFY(reader.canRead());
    QCOMPARE(reader.format(), QByteArray("png"));
    QCOMPARE(reader.size(), QSize(32, 16));
    reader.setScaledSize(QSize(8, 4));
    const QImage read = reader.read();
    QCOMPARE(read.size(), QSize(8, 4));
    QCOMPARE(read.pixel(4, 2), qRgb(10, 20, 30));
    QCOMPARE(reader.error(), QImageReader::UnknownError);
    QCOMPARE(QImageReader::imageFormat(path), QByteArray("png"));
    QVERIFY(QImageReader::supportedImageFormats().contains(QByteArray("png")));

    QImageReader missing(dir.filePath(QString::fromLatin1("missing.png")));
    QVERIFY(missing.read().isNull());
    QCOMPARE(missing.error(), QImageReader::FileNotFoundError);
    QVERIFY(!missing.errorString().isEmpty());

    QFile junk(dir.filePath(QString::fromLatin1("junk.png")));
    QVERIFY(junk.open(QIODevice::WriteOnly));
    junk.write("this is not an image");
    junk.close();
    QImageReader bad(junk.fileName());
    QVERIFY(!bad.canRead());
    QCOMPARE(bad.error(), QImageReader::UnsupportedFormatError);
}

void TestGuiAdditions::imageWriter() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QImage image(24, 12, QImage::Format_ARGB32);
    image.fill(qRgba(200, 100, 50, 128));
    const QList<QByteArray> formats = QImageWriter::supportedImageFormats();
    QVERIFY(formats.contains(QByteArray("bmp")));
    QVERIFY(QImageWriter::supportedMimeTypes().contains(QByteArray("image/bmp")));

    // Each format by file suffix, read back with the reader. ICNS writes the standard icon sizes, and the formats
    // without alpha or colour change the pixel.
    for (const QByteArray &format : formats) {
        if (format == "icns")
            continue;
        const QString path = dir.filePath(QString::fromLatin1("out.") + QString::fromLatin1(format));
        QImageWriter writer(path);
        QVERIFY(writer.canWrite());
        QVERIFY2(writer.write(image), format.constData());
        QCOMPARE(writer.error(), QImageWriter::UnknownError);
        QImageReader reader(path);
        const QImage read = reader.read();
        QCOMPARE(read.size(), image.size());
        const QByteArray canonical = format == "jpg"   ? QByteArray("jpeg")
                                     : format == "dib" ? QByteArray("bmp")
                                     : format == "tif" ? QByteArray("tiff")
                                     : format == "pnm" ? QByteArray("ppm")
                                                       : format;
        QCOMPARE(reader.format(), canonical);
        if (canonical == "jpeg")
            QVERIFY(!read.hasAlphaChannel());
        else if (canonical == "bmp" || canonical == "png" || canonical == "tiff" || canonical == "ico")
            QCOMPARE(read.pixel(5, 5), image.pixel(5, 5));
    }

    // A device with an explicit format, in any case.
    QBuffer buffer;
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QImageWriter toDevice(&buffer, QByteArray("BMP"));
    QCOMPARE(toDevice.format(), QByteArray("bmp"));
    QCOMPARE(toDevice.device(), &buffer);
    QVERIFY(toDevice.write(image));
    QVERIFY(buffer.data().startsWith("BM"));
    QCOMPARE(QImage::fromData(buffer.data()).pixel(3, 3), image.pixel(3, 3));

    if (formats.contains(QByteArray("jpeg"))) {
        QBuffer low;
        QBuffer high;
        QVERIFY(low.open(QIODevice::WriteOnly));
        QVERIFY(high.open(QIODevice::WriteOnly));
        QImage noisy(64, 64, QImage::Format_RGB32);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                noisy.setPixel(x, y, qRgb((x * 37) & 255, (y * 91) & 255, (x * y) & 255));
        QImageWriter lowWriter(&low, QByteArray("jpg"));
        lowWriter.setQuality(10);
        QCOMPARE(lowWriter.quality(), 10);
        QVERIFY(lowWriter.write(noisy));
        QImageWriter highWriter(&high, QByteArray("jpg"));
        highWriter.setQuality(95);
        QVERIFY(highWriter.write(noisy));
        QVERIFY(low.data().size() < high.data().size());
    }

    if (formats.contains(QByteArray("png"))) {
        QBuffer stored;
        QBuffer packed;
        QVERIFY(stored.open(QIODevice::WriteOnly));
        QVERIFY(packed.open(QIODevice::WriteOnly));
        QImage flat(128, 128, QImage::Format_RGB32);
        flat.fill(qRgb(1, 2, 3));
        QImageWriter storedWriter(&stored, QByteArray("png"));
        storedWriter.setCompression(0);
        QCOMPARE(storedWriter.compression(), 0);
        QVERIFY(storedWriter.write(flat));
        QImageWriter packedWriter(&packed, QByteArray("png"));
        packedWriter.setCompression(9);
        QVERIFY(packedWriter.write(flat));
        QVERIFY(packed.data().size() < stored.data().size());
        QCOMPARE(QImage::fromData(packed.data()).pixel(7, 7), qRgb(1, 2, 3));
    }

    // Failures: null image, unknown format, missing format on a device, unwritable device, unopenable file.
    QImageWriter nullImage(dir.filePath(QString::fromLatin1("null.bmp")));
    QVERIFY(!nullImage.write(QImage()));
    QCOMPARE(nullImage.error(), QImageWriter::InvalidImageError);
    QVERIFY(!QFile::exists(dir.filePath(QString::fromLatin1("null.bmp"))));

    const QString existing = dir.filePath(QString::fromLatin1("keep.xyz"));
    QFile keep(existing);
    QVERIFY(keep.open(QIODevice::WriteOnly));
    keep.write("keep");
    keep.close();
    QImageWriter unknown(existing);
    QVERIFY(!unknown.canWrite());
    QCOMPARE(unknown.error(), QImageWriter::UnsupportedFormatError);
    QVERIFY(!unknown.write(image));
    QCOMPARE(unknown.error(), QImageWriter::UnsupportedFormatError);
    QVERIFY(!unknown.errorString().isEmpty());
    QVERIFY(keep.open(QIODevice::ReadOnly));
    QCOMPARE(keep.readAll(), QByteArray("keep"));
    keep.close();

    QBuffer noFormat;
    QVERIFY(noFormat.open(QIODevice::WriteOnly));
    QImageWriter formatless;
    formatless.setDevice(&noFormat);
    QVERIFY(!formatless.write(image));
    QCOMPARE(formatless.error(), QImageWriter::UnsupportedFormatError);

    QBuffer readOnly;
    QVERIFY(readOnly.open(QIODevice::ReadOnly));
    QImageWriter unwritable(&readOnly, QByteArray("bmp"));
    QVERIFY(!unwritable.canWrite());
    QCOMPARE(unwritable.error(), QImageWriter::DeviceError);

    QImageWriter badPath(dir.filePath(QString::fromLatin1("no/such/dir/out.bmp")));
    QVERIFY(badPath.canWrite());
    QVERIFY(!badPath.write(image));
    QCOMPARE(badPath.error(), QImageWriter::DeviceError);
    QCOMPARE(badPath.fileName(), dir.filePath(QString::fromLatin1("no/such/dir/out.bmp")));
    QCOMPARE(badPath.device(), nullptr);
}

void TestGuiAdditions::shortcutOnWindow() {
    QWindow window;
    window.resize(100, 100);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QShortcut help(QKeySequence(Qt::Key_F1), &window);
    QSignalSpy activated(&help, &QShortcut::activated);
    QTest::keyClick(&window, Qt::Key_F1);
    QCOMPARE(activated.size(), 1);

    // A letter shortcut matches without regard to case of the event's key.
    QShortcut save(QKeySequence(QString::fromLatin1("Ctrl+S")), &window);
    QSignalSpy saved(&save, &QShortcut::activated);
    QTest::keyClick(&window, Qt::Key_S, Qt::ControlModifier);
    QCOMPARE(saved.size(), 1);
    QTest::keyClick(&window, Qt::Key_S); // without Ctrl
    QCOMPARE(saved.size(), 1);

    help.setEnabled(false);
    QTest::keyClick(&window, Qt::Key_F1);
    QCOMPARE(activated.size(), 1);
    help.setEnabled(true);

    // Auto-repeat can be turned off.
    help.setAutoRepeat(false);
    QWindowSystemInterface::handleKeyEvent(&window, QEvent::KeyPress, Qt::Key_F1, Qt::NoModifier, QString(), true);
    QCOMPARE(activated.size(), 1);

    // Two shortcuts with the same key: ambiguous.
    QShortcut second(QKeySequence(Qt::Key_F1), &window);
    QSignalSpy ambiguous(&help, &QShortcut::activatedAmbiguously);
    QTest::keyClick(&window, Qt::Key_F1);
    QCOMPARE(ambiguous.size(), 1);
    QCOMPARE(activated.size(), 1);

    // The functor constructor.
    int called = 0;
    QShortcut functor(QKeySequence(Qt::Key_F5), &window, [&called] { ++called; });
    QTest::keyClick(&window, Qt::Key_F5);
    QCOMPARE(called, 1);
    QCOMPARE(functor.key(), QKeySequence(Qt::Key_F5));
    QCOMPARE(functor.context(), Qt::WindowShortcut);
}

void TestGuiAdditions::shortcutContexts() {
    QWindow first;
    first.resize(50, 50);
    first.show();
    QWindow second;
    second.resize(50, 50);
    second.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QTest::qWaitForWindowExposed(&second));

    QShortcut local(QKeySequence(Qt::Key_F7), &first);
    QShortcut global(QKeySequence(Qt::Key_F8), &first);
    global.setContext(Qt::ApplicationShortcut);
    QSignalSpy localSpy(&local, &QShortcut::activated);
    QSignalSpy globalSpy(&global, &QShortcut::activated);

    QTest::keyClick(&second, Qt::Key_F7); // the other window: not active there
    QCOMPARE(localSpy.size(), 0);
    QTest::keyClick(&second, Qt::Key_F8); // application-wide
    QCOMPARE(globalSpy.size(), 1);
    QTest::keyClick(&first, Qt::Key_F7);
    QCOMPARE(localSpy.size(), 1);

    QShortcut standard(QKeySequence::Copy, &first);
    QVERIFY(!standard.keys().isEmpty());
    standard.setKeys({QKeySequence(Qt::Key_F9), QKeySequence(Qt::Key_F10)});
    QSignalSpy standardSpy(&standard, &QShortcut::activated);
    QTest::keyClick(&first, Qt::Key_F10);
    QCOMPARE(standardSpy.size(), 1);
}

void TestGuiAdditions::keyEventNativeCodes() {
    const QKeyEvent plain(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QString::fromLatin1("a"));
    QCOMPARE(plain.nativeScanCode(), 0u);
    QCOMPARE(plain.nativeVirtualKey(), 0u);
    QCOMPARE(plain.nativeModifiers(), 0u);
    const QKeyEvent native(QEvent::KeyPress, Qt::Key_Control, Qt::ControlModifier, 105, 0xffe4, 4);
    QCOMPARE(native.nativeScanCode(), 105u);
    QCOMPARE(native.nativeVirtualKey(), 0xffe4u);
    QCOMPARE(native.nativeModifiers(), 4u);
    QCOMPARE(native.key(), int(Qt::Key_Control));
    std::unique_ptr<QKeyEvent> copy(native.clone());
    QCOMPARE(copy->nativeVirtualKey(), 0xffe4u);
}

void TestGuiAdditions::normalMatrix() {
    QMatrix3x3 identity;
    QVERIFY(identity.isIdentity());
    const float values[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    QMatrix3x3 m(values);
    QCOMPARE(m(0, 1), 2.0f);
    QCOMPARE(m.constData()[1], 4.0f); // column by column
    QCOMPARE(m.transposed()(0, 1), 4.0f);

    // Rotation and translation: the normal matrix is the rotation itself.
    QMatrix4x4 rigid;
    rigid.translate(5, 6, 7);
    rigid.rotate(90, 0, 0, 1);
    QMatrix3x3 n = rigid.normalMatrix();
    QVERIFY(std::abs(n(0, 1) + 1.0f) < 1e-5f && std::abs(n(1, 0) - 1.0f) < 1e-5f);
    // Non-uniform scale: the normal matrix scales by the inverse.
    QMatrix4x4 scale;
    scale.scale(2, 4, 1);
    n = scale.normalMatrix();
    QCOMPARE(n(0, 0), 0.5f);
    QCOMPARE(n(1, 1), 0.25f);
    QCOMPARE(n(2, 2), 1.0f);
    // A singular matrix gives the identity.
    QMatrix4x4 flat;
    flat.scale(1, 1, 0);
    QVERIFY(flat.normalMatrix().isIdentity());
}

void TestGuiAdditions::letterAndWordSpacing() {
    QFont font(QStringLiteral("DejaVu Sans"));
    font.setPixelSize(20);
    QCOMPARE(font.letterSpacingType(), QFont::PercentageSpacing);
    QCOMPARE(font.letterSpacing(), 100.0);
    QCOMPARE(font.wordSpacing(), 0.0);
    const qreal plain = QFontMetricsF(font).horizontalAdvance(QStringLiteral("abcd"));
    const qreal plainSpace = QFontMetricsF(font).horizontalAdvance(QStringLiteral(" "));

    QFont spaced = font;
    spaced.setLetterSpacing(QFont::AbsoluteSpacing, 3);
    QVERIFY(spaced != font);
    QCOMPARE(spaced.letterSpacingType(), QFont::AbsoluteSpacing);
    QCOMPARE(QFontMetricsF(spaced).horizontalAdvance(QStringLiteral("abcd")), plain + 12);

    QFont wide = font;
    wide.setLetterSpacing(QFont::PercentageSpacing, 200);
    QVERIFY(std::abs(QFontMetricsF(wide).horizontalAdvance(QStringLiteral("abcd")) - 2 * plain) < 0.1);

    QFont words = font;
    words.setWordSpacing(5);
    QCOMPARE(QFontMetricsF(words).horizontalAdvance(QStringLiteral(" ")), plainSpace + 5);
    QCOMPARE(QFontMetricsF(words).horizontalAdvance(QStringLiteral("abcd")), plain);
}

void TestGuiAdditions::rgba8888Images() {
    QImage argb(2, 1, QImage::Format_ARGB32);
    argb.setPixel(0, 0, qRgba(10, 20, 30, 255));
    argb.setPixel(1, 0, qRgba(200, 100, 50, 128));
    const QImage rgba = argb.convertToFormat(QImage::Format_RGBA8888);
    QCOMPARE(rgba.format(), QImage::Format_RGBA8888);
    QVERIFY(rgba.hasAlphaChannel());
    // The bytes are R, G, B, A in memory, whatever the byte order of the machine.
    const uchar *bytes = rgba.constBits();
    QCOMPARE(int(bytes[0]), 10);
    QCOMPARE(int(bytes[1]), 20);
    QCOMPARE(int(bytes[2]), 30);
    QCOMPARE(int(bytes[3]), 255);
    QCOMPARE(int(bytes[7]), 128);
    QCOMPARE(rgba.pixel(1, 0), qRgba(200, 100, 50, 128));
    QCOMPARE(rgba.convertToFormat(QImage::Format_ARGB32), argb);

    // RGB888 data is copied into a 32-bit image.
    const uchar rgb[] = {1, 2, 3, 4, 5, 6, 0, 0, 7, 8, 9, 10, 11, 12, 0, 0};
    const QImage fromRgb(rgb, 2, 2, 8, QImage::Format_RGB888);
    QCOMPARE(fromRgb.format(), QImage::Format_RGB32);
    QCOMPARE(fromRgb.pixel(1, 0), qRgb(4, 5, 6));
    QCOMPARE(fromRgb.pixel(0, 1), qRgb(7, 8, 9));
    QCOMPARE(QImage(3, 3, QImage::Format_RGB888).format(), QImage::Format_RGB32);
    QCOMPARE(argb.convertToFormat(QImage::Format_RGB888).pixel(0, 0), qRgb(10, 20, 30));

    QImage rgbx(1, 1, QImage::Format_RGBX8888);
    QVERIFY(!rgbx.hasAlphaChannel());
    rgbx.fill(QColor(1, 2, 3, 40));
    QCOMPARE(rgbx.pixel(0, 0), qRgb(1, 2, 3));
    QCOMPARE(int(rgbx.constBits()[3]), 255);

    QImage premultiplied = argb.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    QCOMPARE(int(premultiplied.constBits()[4]), 100); // 200 * 128 / 255
    QCOMPARE(qAlpha(premultiplied.pixel(1, 0)), 128);

    // Painting into and from the byte-ordered formats.
    QImage canvas(4, 4, QImage::Format_RGBA8888);
    canvas.fill(Qt::transparent);
    {
        QPainter painter(&canvas);
        painter.fillRect(QRect(0, 0, 2, 4), QColor(0, 0, 255));
        painter.drawImage(QPoint(2, 0), rgba);
    }
    QCOMPARE(canvas.pixel(1, 1), qRgb(0, 0, 255));
    QCOMPARE(canvas.constBits()[2], uchar(255));
    QCOMPARE(canvas.pixel(2, 0), qRgb(10, 20, 30));
    QCOMPARE(canvas.pixel(3, 3), 0u);
    QCOMPARE(canvas.scaled(8, 8).format(), QImage::Format_RGBA8888);
    QCOMPARE(canvas.scaled(8, 8).pixel(1, 1), qRgb(0, 0, 255));

    // Saving converts to a format the writers know.
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(canvas.save(&buffer, "PNG"));
    QImage back;
    QVERIFY(back.loadFromData(png));
    QCOMPARE(back.pixel(2, 0), qRgb(10, 20, 30));
    QCOMPARE(back.devicePixelRatio(), 1.0);
    QCOMPARE(canvas.devicePixelRatioF(), canvas.devicePixelRatio());
}

namespace {
class Overloaded : public QObject {
public:
    void value(int v) { last = v; }
    void value(const QString &) { last = -1; }
    int read() const { return last; }
    int read(int) const { return 0; }
    int last = 0;
};
} // namespace

void TestGuiAdditions::overloadOfAndLogging() {
    Overloaded o;
    (o.*QOverload<int>::of(&Overloaded::value))(7);
    QCOMPARE(o.last, 7);
    (o.*QOverload<const QString &>::of(&Overloaded::value))(QString());
    QCOMPARE(o.last, -1);
    QCOMPARE((o.*QOverload<>::of(&Overloaded::read))(), -1);
    // QObject brings qWarning() and QDebug with it, as in Qt.
    QTest::ignoreMessage(QtWarningMsg, "logged 3");
    qWarning() << "logged" << 3;
}

void TestGuiAdditions::windowFlagsScreenStacking() {
    QWindow window;
    QCOMPARE(window.flags(), Qt::WindowFlags(Qt::Window));
    QCOMPARE(window.type(), Qt::Window);
    window.setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    QCOMPARE(window.flags(), Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint); // type added
    window.setFlag(Qt::WindowDoesNotAcceptFocus);
    window.setFlag(Qt::WindowStaysOnTopHint, false);
    QCOMPARE(window.flags(), Qt::Window | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);

    // The flags reach the platform window when it is made, and after.
    window.resize(50, 50);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *platform = dynamic_cast<QOffscreenWindow *>(QtPrivate::GuiAccess::platformWindow(&window));
    QVERIFY(platform);
    QCOMPARE(platform->flags(), window.flags());
    window.setFlags(Qt::Tool | Qt::WindowStaysOnBottomHint);
    QCOMPARE(window.type(), Qt::Tool);
    QCOMPARE(platform->flags(), Qt::Tool | Qt::WindowStaysOnBottomHint);
    QVERIFY(window.winId() != 0);

    window.lower();
    QCOMPARE(platform->stacking(), -1);
    window.raise();
    QCOMPARE(platform->stacking(), 1);

    QSignalSpy screens(&window, &QWindow::screenChanged);
    window.setScreen(nullptr); // the primary screen, which it is on already
    QCOMPARE(screens.size(), 0);
    QCOMPARE(window.screen(), QGuiApplication::primaryScreen());
}

// "offscreen:configfile=<file>" sizes the offscreen screen from the first entry of the file's "screens", as Qt's
// offscreen platform does; without it, or with a file it cannot use, the screen stays 800x600.
void TestGuiAdditions::offscreenConfigFile() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("screens.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(R"({"screens":[{"name":"a","x":10,"y":20,"width":1920,"height":1080},{"width":640,"height":480}]})");
    file.close();

    QCOMPARE(QOffscreenIntegration::screenGeometryFromOptions(QStringLiteral("configfile=") + path),
             QRect(10, 20, 1920, 1080));
    QCOMPARE(QOffscreenIntegration::screenGeometryFromOptions(QString()), QRect(0, 0, 800, 600));
    QCOMPARE(QOffscreenIntegration::screenGeometryFromOptions(QStringLiteral("configfile=") + dir.filePath(QStringLiteral("none.json"))),
             QRect(0, 0, 800, 600));

    QFile bad(dir.filePath(QStringLiteral("bad.json")));
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write(R"({"screens":[{"width":0,"height":1080}]})");
    bad.close();
    QCOMPARE(QOffscreenIntegration::screenGeometryFromOptions(QStringLiteral("configfile=") + bad.fileName()),
             QRect(0, 0, 800, 600));

    QCOMPARE(QOffscreenScreen(QRect(0, 0, 1920, 1080)).geometry(), QRect(0, 0, 1920, 1080));
}

void TestGuiAdditions::imageIsGrayscale() {
    QVERIFY(!QImage().isGrayscale());
    QImage gray8(3, 2, QImage::Format_Grayscale8);
    gray8.fill(Qt::red);
    QVERIFY(gray8.isGrayscale());

    QImage rgb(4, 4, QImage::Format_RGB32);
    rgb.fill(QColor(10, 10, 10));
    QVERIFY(rgb.isGrayscale());
    rgb.setPixelColor(3, 3, QColor(10, 10, 11));
    QVERIFY(!rgb.isGrayscale());

    QImage argb(2, 2, QImage::Format_ARGB32);
    argb.fill(QColor(200, 200, 200, 40));
    QVERIFY(argb.isGrayscale());
    argb.fill(Qt::red);
    QVERIFY(!argb.isGrayscale());
    QVERIFY(!argb.convertToFormat(QImage::Format_RGBA8888).isGrayscale());
    QVERIFY(argb.convertToFormat(QImage::Format_Grayscale8).isGrayscale());
}

void TestGuiAdditions::fontInfoFixedPitchIsTheMatchedFace() {
    QString mono;
    QString proportional;
    const QStringList families = QFontDatabase::families();
    for (const QString &family : families) {
        const QFontInfo info{QFont(family)};
        if (info.family() != family)
            continue;
        if (mono.isEmpty() && QFontDatabase::isFixedPitch(family))
            mono = family;
        if (proportional.isEmpty() && !QFontDatabase::isFixedPitch(family))
            proportional = family;
    }
    if (mono.isEmpty() || proportional.isEmpty())
        QSKIP("needs a fixed pitch and a proportional font family");
    // The QFont asks for nothing about the pitch: the matched face decides.
    QFont monoFont(mono);
    QVERIFY(!monoFont.fixedPitch());
    QVERIFY(QFontInfo(monoFont).fixedPitch());
    QVERIFY(!QFontInfo(QFont(proportional)).fixedPitch());
}

// A rounded rectangle is a closed shape: its stroke, with the default square cap, must not reach past the outer edge
// of the pen, whatever the radius, the pen width and the scale.
void TestGuiAdditions::strokedRoundedRectStaysInsideItsBounds() {
    const int margin = 12;
    for (const int scale : {1, 2, 3, 4}) {
        for (const qreal width : {1.0, 2.0, 3.0}) {
            for (const qreal radius : {2.0, 6.0, 10.0}) {
                QImage image((100 + 2 * margin) * scale, (50 + 2 * margin) * scale,
                             QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                {
                    QPainter painter(&image);
                    painter.setRenderHint(QPainter::Antialiasing);
                    painter.scale(scale, scale);
                    painter.translate(margin, margin);
                    painter.setPen(QPen(QColor(20, 100, 20), width));
                    painter.setBrush(QColor(6, 32, 6));
                    painter.drawRoundedRect(
                        QRectF(0, 0, 100, 50).adjusted(width / 2, width / 2, -width / 2, -width / 2), radius, radius);
                }
                const QRect bounds(margin * scale, margin * scale, 100 * scale, 50 * scale);
                int stray = 0;
                for (int y = 0; y < image.height(); ++y)
                    for (int x = 0; x < image.width(); ++x)
                        if (!bounds.contains(x, y) && qAlpha(image.pixel(x, y)) != 0)
                            ++stray;
                QVERIFY2(stray == 0, qPrintable(QStringLiteral("scale %1 width %2 radius %3: %4 stray pixels")
                                                    .arg(scale)
                                                    .arg(width)
                                                    .arg(radius)
                                                    .arg(stray)));
            }
        }
    }
}

void TestGuiAdditions::windowSizeLimitsAndVisibility() {
    QWindow window;
    QCOMPARE(window.minimumSize(), QSize(0, 0));
    QCOMPARE(window.maximumSize(), QSize(16777215, 16777215));
    window.setMinimumSize(QSize(800, 600));
    window.setMaximumSize(QSize(1600, 1200));
    QCOMPARE(window.minimumSize(), QSize(800, 600));
    QCOMPARE(window.maximumSize(), QSize(1600, 1200));
    window.setMinimumSize(QSize(-5, 10));
    QCOMPARE(window.minimumSize(), QSize(0, 10));

    QCOMPARE(window.visibility(), QWindow::Hidden);
    window.show();
    QCOMPARE(window.visibility(), QWindow::Windowed);
    window.showMaximized();
    QCOMPARE(window.visibility(), QWindow::Maximized);
    window.showFullScreen();
    QCOMPARE(window.visibility(), QWindow::FullScreen);
    window.showMinimized();
    QCOMPARE(window.visibility(), QWindow::Minimized);
    window.hide();
    QCOMPARE(window.visibility(), QWindow::Hidden);
}

QTEST_MAIN(TestGuiAdditions)
#include "test_gui_additions.moc"
