#!/usr/bin/env python3
"""Builds "New in Nt 6.2", a series of eight LinkedIn posts (1080 x 1350, 4:5), into the directory given as argv[1].

Each post shows one thing that arrived since the "Nt Explained" series, with its own folder like the other posts.
It reuses the helpers of make_linkedin.py (everything above its first post), so the series look alike.
Needs Pillow, rsvg-convert and the Titillium Web fonts (see tilelib.py). The pictures come from doc/images.
"""
import sys

_src = open(__import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "make_linkedin.py")).read()
exec(compile(_src.split("# 1 ----")[0], "make_linkedin.py", "exec"))  # noqa: S102

TOTAL = 8
SERIES = "NEW IN NT 6.2"
IMAGES = f"{tilelib.REPO}/doc/images"
CPP_TYPES |= {"QMaterialStyle", "QApplication", "QGeoMapWidget", "QGeoCoordinate", "QIconFont", "Qt"}
CALLS |= {"add_subdirectory", "add_executable", "qt_add_executable", "setColorScheme", "setStyle", "setIcon", "icon",
          "setOfflineDirectory", "setCenter", "setZoomLevel", "addMarker"}
KEYWORDS |= {"new", "COMPONENTS"}


def post(n, title_lines):
    return lesson(n, title_lines, label=f"{SERIES}  ·  {n:02d} / {TOTAL:02d}")


def relabel(t, n):  # lesson() writes "LESSON nn" above the title; this series says what is new instead
    t.d.rectangle((PAD * S, 200 * S, (W - PAD) * S, 250 * S), fill=t.img.getpixel((PAD * S, 252 * S)))
    t.text(PAD, 214, "WHAT'S NEW", FONT("SemiBold", 26), NEON)


def pictures(t, top, files, caption, crop=None):
    """Pictures side by side under a caption, with rounded corners and a thin frame. Returns the y below them."""
    gap = 22
    w = (W - 2 * PAD - gap * (len(files) - 1)) // len(files)
    t.text(PAD, top - 34, caption, FONT("Regular", 26), MUTED, "lm")
    bottom = top
    for i, name in enumerate(files):
        im = Image.open(f"{IMAGES}/{name}").convert("RGBA")
        if crop:
            im = im.crop(crop)
        white = Image.new("RGBA", im.size, (255, 255, 255, 255))  # the icon sheets are transparent
        im = Image.alpha_composite(white, im)
        im = im.resize((w * S, int(im.height * w / im.width * S)), Image.LANCZOS)
        mask = Image.new("L", im.size, 0)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, im.width, im.height), 18 * S, fill=255)
        im.putalpha(mask)
        x = PAD + i * (w + gap)
        h = im.height / S
        t.rrect((x - 3, top - 3, x + w + 3, top + h + 3), 21, fill=LINE)
        t.paste(im, x, top)
        bottom = max(bottom, top + h)
    return bottom


def bullets(t, y, items, size=30, gap=14):
    for it in items:
        y = bullet(t, PAD, y, it, size) + gap
    return y


def save(t, name):
    t.save(f"{name}/{name}.png")


# 1 ---------------------------------------------------------------
def n1():
    t, y = post(1, ["Nine modules", "became 48."])
    relabel(t, 1)
    y = t.wrap(PAD, 500, "Nt started with nine modules of the Qt 6 API. Version 6.2 has 48, and 18 of them are ones that Qt does not have.",
               FONT("SemiBold", 40), W - 2 * PAD, WHITE, 1.25)
    y = pills(t, PAD, y + 34, ["Charts", "Multimedia", "Sql", "Qml", "Mqtt", "Protobuf", "Sensors", "Serial Bus", "Positioning", "Location",
                               "Print Support", "Text To Speech", "Wayland Compositor"], size=23)
    y = pills(t, PAD, y + 12, ["glTF", "GPIO", "Barcode", "Cast", "Twin", "Icons"], size=23, solid=True)
    gap = 20
    cw = (W - 2 * PAD - 2 * gap) / 3
    top = y + 30
    for i, (big, small) in enumerate((("48", "modules"), ("18", "Nt only"), ("5", "platforms"))):
        x = PAD + i * (cw + gap)
        t.rrect((x, top, x + cw, top + 132), 20, fill=PINE_DEEP, outline=LINE, width=2)
        t.text(x + cw / 2, top + 54, big, FONT("Bold", 56), NEON, "mm")
        t.text(x + cw / 2, top + 104, small, FONT("Regular", 24), MUTED, "mm")
    takeaway(t, "Still MIT, still clean-room, now 48 modules.")
    save(t, "nt-new-1-48-modules")


# 2 ---------------------------------------------------------------
def n2():
    t, y = post(2, ["Qt code,", "in the browser."])
    relabel(t, 2)
    y = code_panel(t, 510, [
        "add_subdirectory(Nt nt)",
        "add_executable(hello main.cpp)",
        "target_link_libraries(hello PRIVATE Qt6::Gui)",
    ], size=27, tag="emcmake cmake")
    y = bullets(t, y + 36, ["Nt Core and Nt GUI build to WebAssembly with Emscripten.",
                            "Your main() stays: app.exec() yields to the browser.",
                            "One HTML canvas is the screen, sharp on any display.",
                            "A first stage: Widgets and Network come later."], size=34, gap=24)
    takeaway(t, "The same main(), drawn into a canvas.")
    save(t, "nt-new-2-webassembly")


# 3 ---------------------------------------------------------------
def n3():
    t, y = post(3, ["Windows 11,", "with Fluent."])
    relabel(t, 3)
    y = pictures(t, 560, ["windows11/window-dark.png", "windows11/window-light.png"], "The Fluent style of Nt Widgets, dark and light")
    y = bullets(t, y + 34, ["Rounded controls, your accent colour and Segoe UI.",
                            "Cross built from Linux with MinGW-w64, linked statically: no DLLs.",
                            "A first stage: run under Wine so far, not yet on Windows itself."])
    takeaway(t, "A Windows 11 look for Qt Widgets code.")
    save(t, "nt-new-3-windows-fluent")


# 4 ---------------------------------------------------------------
def n4():
    t, y = post(4, ["An APK from", "your CMake."])
    relabel(t, 4)
    y = code_panel(t, 510, [
        "find_package(Qt6 REQUIRED COMPONENTS Widgets)",
        "qt_add_executable(app main.cpp)",
        "target_link_libraries(app PRIVATE Qt6::Widgets)",
    ], size=26, tag="unchanged")
    y = bullets(t, y + 36, ["A Qt 6 project builds for Android against Nt with the NDK.",
                            "It draws into a NativeActivity, so no Java is involved.",
                            "Widgets, OpenGL ES and Vulkan run on a real phone.",
                            "Early days: no TLS on Android yet, and no audio devices."], size=34, gap=24)
    takeaway(t, "Your CMakeLists.txt, an APK, adb install.")
    save(t, "nt-new-4-android")


# 5 ---------------------------------------------------------------
def n5():
    t, y = post(5, ["At home", "on GNOME."])
    relabel(t, 5)
    y = pictures(t, 560, ["ntadwaita/window-dark.png", "ntadwaita/window-light.png"], "NtAdwaita, the default style on GNOME since 6.2.0")
    y = bullets(t, y + 34, ["Flat, rounded controls with calm motion, in the manner of Adwaita.",
                            "Follows the desktop: light or dark, accent colour, font, icons.",
                            "Want the classic look? Run with -style Fusion."])
    takeaway(t, "Qt Widgets code that looks native on GNOME.")
    save(t, "nt-new-5-ntadwaita")


# 6 ---------------------------------------------------------------
def n6():
    t, y = post(6, ["Material 3", "Expressive."])
    relabel(t, 6)
    y = pictures(t, 556, ["material3/scheme-violet-light.png", "material3/scheme-green-dark.png", "material3/scheme-orange-light.png"],
                 "One seed colour makes the whole scheme")
    y = code_panel(t, y + 24, [
        "auto *style = new QMaterialStyle(seed);",
        "QApplication::setStyle(style);",
    ], size=26, tag="Nt only")
    y = bullets(t, y + 26, ["On Android 12 and later the seed is the colour of the system's theme."], size=29)
    takeaway(t, "Made for Android, works on every platform.")
    save(t, "nt-new-6-material3")


# 7 ---------------------------------------------------------------
def n7():
    t, y = post(7, ["550 icons,", "four weights."])
    relabel(t, 7)
    y = pictures(t, 540, ["icons/nticons-regular-1.png"], "Nt Icons: regular, light, thin and solid", crop=(0, 0, 624, 176))
    y = code_panel(t, y + 24, [
        'button->setIcon(QIconFont::icon("edit-find", color));',
    ], size=24, tag="Nt::Icons")
    y = bullets(t, y + 22, ["Drawn for Nt, MIT licensed, in the look of GNOME's symbolic icons.",
                            "Answers to freedesktop and Font Awesome names."], size=28, gap=10)
    takeaway(t, "An icon font that comes with the framework.")
    save(t, "nt-new-7-icons")


# 8 ---------------------------------------------------------------
def n8():
    t, y = post(8, ["Maps,", "in a widget."])
    relabel(t, 8)
    y = code_panel(t, 510, [
        "auto *map = new QGeoMapWidget;",
        'map->setOfflineDirectory("/opt/maps/brisbane");',
        "map->setCenter(QGeoCoordinate(-27.47, 153.02));",
        "map->setZoomLevel(13);",
        'map->addMarker(here, Qt::red, "Callsign 1");',
    ], size=26, tag="Nt::LocationWidgets", step=1.45)
    y = bullets(t, y + 30, ["Nt Location: the Qt Location C++ API, with OpenStreetMap built in.",
                            "Geocoding, routing and turn instructions.",
                            "Offline tiles first, so it works without a network."], size=33, gap=20)
    takeaway(t, "Qt Location draws maps in QML. Nt has a widget.")
    save(t, "nt-new-8-location")


for fn in (n1, n2, n3, n4, n5, n6, n7, n8):
    fn()

# a contact sheet to look at the whole series
names = sorted(n for n in os.listdir(OUT) if n.startswith("nt-new-"))
cell_w, cell_h = 405, 506
sheet = Image.new("RGB", (4 * cell_w + 5 * 20, 2 * cell_h + 3 * 20), (20, 24, 24))
for i, n in enumerate(names[:8]):
    im = Image.open(os.path.join(OUT, n, n + ".png")).convert("RGB").resize((cell_w, cell_h), Image.LANCZOS)
    sheet.paste(im, (20 + (i % 4) * (cell_w + 20), 20 + (i // 4) * (cell_h + 20)))
sheet.save(os.path.join(OUT, "contact-sheet-new.png"))
