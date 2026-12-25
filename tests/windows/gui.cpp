// MIT License - see LICENSE
//
// The windows platform of Nt GUI, driven through the message queue of Windows. Run it on Windows, or under Wine (see
// CMakeLists.txt); it prints PASS and writes what the window showed to window.bmp.
#include <QtWidgets>
#include <QClipboard>
#include <QScreen>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#undef MessageBox
static int bad = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);                                                           \
            ++bad;                                                                                                     \
        }                                                                                                              \
    } while (0)

// Reads back what is on the window itself, as the user would see it.
static QImage windowPixels(HWND h) {
    RECT r;
    GetClientRect(h, &r);
    HDC wdc = GetDC(h), mem = CreateCompatibleDC(wdc);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = r.right;
    bi.bmiHeader.biHeight = -r.bottom;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, r.right, r.bottom, wdc, 0, 0, SRCCOPY);
    GdiFlush();
    QImage img = QImage(static_cast<uchar *>(bits), r.right, r.bottom, r.right * 4, QImage::Format_RGB32).copy();
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(h, wdc);
    return img;
}
static void pump(int ms) {
    QEventLoop l;
    QTimer::singleShot(ms, &l, &QEventLoop::quit);
    l.exec();
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    CHECK(QGuiApplication::platformName() == "windows");
    QScreen *s = QGuiApplication::primaryScreen();
    CHECK(s && s->geometry().width() > 0);
    QWidget w;
    w.setWindowTitle("Nt on Windows \xe2\x80\x94 \xc3\xa9");
    auto *layout = new QVBoxLayout(&w);
    auto *label = new QLabel("Hello from Nt Widgets on Windows");
    auto *edit = new QLineEdit;
    auto *check = new QCheckBox("Check box");
    auto *button = new QPushButton("Press me");
    auto *combo = new QComboBox;
    combo->addItems({"Segoe UI", "Consolas"});
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setValue(40);
    auto *progress = new QProgressBar;
    progress->setValue(65);
    for (QWidget *c : std::initializer_list<QWidget *>{label, edit, check, button, combo, slider, progress})
        layout->addWidget(c);
    int clicks = 0;
    QObject::connect(button, &QPushButton::clicked, [&] { ++clicks; });
    w.resize(360, 300);
    w.show();
    w.activateWindow();
    pump(500);
    HWND h = reinterpret_cast<HWND>(w.winId());
    {
        // The application did not place the window, so Windows did: the title bar is on the screen, not above it,
        // and the widget knows where its client area is.
        RECT fr;
        GetWindowRect(h, &fr);
        MONITORINFO mi{};
        mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        POINT placed{0, 0};
        ClientToScreen(h, &placed);
        std::printf("placed: frame top %ld, work top %ld, client %ld,%ld, widget %d,%d\n", fr.top, mi.rcWork.top,
                    placed.x, placed.y, w.geometry().x(), w.geometry().y());
        CHECK(fr.top >= mi.rcWork.top && placed.y > fr.top);
        CHECK(w.geometry().x() == qRound(placed.x / w.devicePixelRatioF()) &&
              w.geometry().y() == qRound(placed.y / w.devicePixelRatioF()));
    }
    CHECK(IsWindow(h));
    CHECK(IsWindowVisible(h));
    // move() places the frame, before the window is shown and after, and pos() is where the frame is.
    for (const QPoint &to : {QPoint(200, 150), QPoint(0, 0)}) {
        QWidget moved;
        moved.move(to);
        moved.resize(300, 200); // not a move
        moved.show();
        pump(200);
        const auto frameAt = [&](const QPoint &at) {
            RECT fr;
            GetWindowRect(reinterpret_cast<HWND>(moved.winId()), &fr);
            const qreal ratio = moved.devicePixelRatioF();
            std::printf("move %d,%d: frame %ld,%ld, pos %d,%d, client %d,%d\n", at.x(), at.y(), fr.left, fr.top,
                        moved.pos().x(), moved.pos().y(), moved.geometry().x(), moved.geometry().y());
            return std::abs(fr.left - at.x() * ratio) <= 1 && std::abs(fr.top - at.y() * ratio) <= 1 &&
                   moved.pos() == at && moved.frameGeometry().topLeft() == at && moved.geometry().y() > at.y() &&
                   moved.size() == QSize(300, 200);
        };
        CHECK(frameAt(to));
        CHECK(moved.mapToGlobal(QPoint(0, 0)) == moved.geometry().topLeft());
        moved.move(to + QPoint(60, 40));
        pump(100);
        CHECK(frameAt(to + QPoint(60, 40)));
        moved.move(moved.pos()); // stays
        pump(100);
        CHECK(frameAt(to + QPoint(60, 40)));
    }
    // The screen as Windows shows it: the client area of the window is the one that Windows gives back.
    {
        CHECK(s->refreshRate() > 0);
        const QPixmap all = s->grabWindow();
        CHECK(!all.isNull() && all.width() == qRound(s->geometry().width() * all.devicePixelRatio()));
        const QPixmap part = s->grabWindow(w.winId(), 10, 10, 50, 40);
        CHECK(part.width() == qRound(50 * part.devicePixelRatio()) &&
              part.height() == qRound(40 * part.devicePixelRatio()));
    }
    // A dialog goes over the middle of its parent.
    {
        QDialog dialog(&w);
        dialog.resize(120, 80);
        dialog.show();
        pump(200);
        const QPoint off = dialog.geometry().center() - w.geometry().center();
        std::printf("dialog: %d,%d from the middle of its parent\n", off.x(), off.y());
        CHECK(std::abs(off.x()) <= 2 && std::abs(off.y()) <= 2);
        dialog.hide();
        w.activateWindow();
        pump(200);
    }
    wchar_t title[128];
    GetWindowTextW(h, title, 128);
    CHECK(QString::fromUtf16(reinterpret_cast<char16_t *>(title)) == w.windowTitle());
    RECT r;
    GetClientRect(h, &r);
    const qreal dpr = w.devicePixelRatio();
    CHECK(r.right == qRound(w.width() * dpr) && r.bottom == qRound(w.height() * dpr));
    // mouse click through the Windows message queue
    const QPoint at = button->mapTo(&w, button->rect().center()) * dpr;
    PostMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(at.x(), at.y()));
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(at.x(), at.y()));
    PostMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(at.x(), at.y()));
    pump(200);
    CHECK(clicks == 1);
    // typing: key messages become WM_CHAR through TranslateMessage()
    edit->setFocus();
    for (int vk : {'H', 'I'}) {
        PostMessageW(h, WM_KEYDOWN, vk, 1);
        PostMessageW(h, WM_KEYUP, vk, 0xC0000001);
    }
    pump(200);
    PostMessageW(h, WM_CHAR, 0x20AC, 1); // as an input method would send it
    pump(200);
    std::printf("typed: '%s'\n", qPrintable(edit->text()));
    CHECK(edit->text().size() == 3 && edit->text().toLower().startsWith("hi") && edit->text().endsWith(QChar(0x20AC)));
    // resize from Windows' side
    SetWindowPos(h, nullptr, 0, 0, 500, 420, SWP_NOMOVE | SWP_NOZORDER);
    pump(200);
    GetClientRect(h, &r);
    CHECK(w.width() == qRound(r.right / dpr) && w.height() == qRound(r.bottom / dpr));
    // resize and move from the application's side; well inside the screen, as the window manager of a desktop that
    // Wine runs on keeps windows clear of its panels
    w.setGeometry(600, 500, 380, 320);
    pump(200);
    CHECK(w.geometry() == QRect(600, 500, 380, 320));
    POINT origin{0, 0};
    ClientToScreen(h, &origin);
    CHECK(origin.x == qRound(600 * dpr) && origin.y == qRound(500 * dpr));
    // clipboard through Windows
    QGuiApplication::clipboard()->setText("one\ntwo \xe2\x82\xac");
    CHECK(QGuiApplication::clipboard()->text() == QString::fromUtf8("one\ntwo \xe2\x82\xac"));
    CHECK(IsClipboardFormatAvailable(CF_UNICODETEXT));
    // timers keep running inside the modal move/size loop
    int ticks = 0;
    QTimer t;
    QObject::connect(&t, &QTimer::timeout, [&] { ++ticks; });
    t.start(10);
    SendMessageW(h, WM_ENTERSIZEMOVE, 0, 0);
    {
        const DWORD end = GetTickCount() + 200;
        MSG m;
        while (GetTickCount() < end) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
                DispatchMessageW(&m);
            Sleep(2);
        }
    }
    SendMessageW(h, WM_EXITSIZEMOVE, 0, 0);
    t.stop();
    std::printf("ticks in modal loop: %d\n", ticks);
    CHECK(ticks >= 3);
    const QPoint again = button->mapTo(&w, button->rect().center()) * dpr;
    // an event loop that is started from there, as the exec() of a dialog is, gets the messages of its windows
    bool nestedGotMessage = false;
    QTimer::singleShot(10, &app, [&] {
        QEventLoop nested;
        int before = clicks;
        PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(again.x(), again.y()));
        PostMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(again.x(), again.y()));
        QTimer::singleShot(200, &nested, &QEventLoop::quit);
        nested.exec();
        nestedGotMessage = clicks == before + 1;
    });
    SendMessageW(h, WM_ENTERSIZEMOVE, 0, 0);
    {
        const DWORD end = GetTickCount() + 600;
        MSG m;
        while (GetTickCount() < end) {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
                DispatchMessageW(&m);
            Sleep(2);
        }
    }
    SendMessageW(h, WM_EXITSIZEMOVE, 0, 0);
    CHECK(nestedGotMessage);
    pump(200);
    const QImage onScreen = windowPixels(h);
    onScreen.save("window.bmp");
    w.grab().save("grab.bmp");
    std::printf("fonts: %lld families, screen %dx%d dpr %.2f, font %s\n",
                static_cast<long long>(QFontDatabase::families().size()), s->geometry().width(), s->geometry().height(),
                double(dpr), qPrintable(QFontInfo(app.font()).family()));
    // full screen and back
    w.showFullScreen();
    pump(300);
    CHECK(w.width() == s->geometry().width());
    w.showNormal();
    pump(300);
    CHECK(w.width() == 380);
    // closing from Windows quits the application
    PostMessageW(h, WM_CLOSE, 0, 0);
    QTimer::singleShot(3000, [] { QCoreApplication::exit(3); });
    CHECK(app.exec() == 0);
    std::printf("%s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
