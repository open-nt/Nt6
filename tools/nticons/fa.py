# MIT License - see LICENSE
"""Font Awesome names, for the aliases of the fonts of Nt (so that Font Awesome names and code points work).

The mapping needs only names and code points, not a single drawing: they are read from third_party/fontawesome-free/
names.json. Without that file the aliases are the names written in this file only, and no code points are added.
"""
import json
import os
import re

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "third_party", "fontawesome-free")

# Our icon -> the Font Awesome icon that is the same thing.
ICONS = {
    "list-add": "plus", "list-remove": "minus", "window-close": "xmark", "object-select": "check",
    "go-previous": "arrow-left", "go-next": "arrow-right", "go-up": "arrow-up", "go-down": "arrow-down",
    "pan-start": "chevron-left", "pan-end": "chevron-right", "pan-up": "chevron-up", "pan-down": "chevron-down",
    "open-menu": "bars", "view-more": "ellipsis", "edit-find": "magnifying-glass", "folder": "folder",
    "text-x-generic": "file", "document-save": "floppy-disk", "user-trash": "trash-can", "emblem-system": "gear",
    "avatar-default": "user", "user-home": "house", "starred": "star", "emblem-favorite": "heart",
    "dialog-information": "circle-info", "dialog-warning": "triangle-exclamation", "dialog-error": "circle-xmark",
    "media-playback-start": "play", "media-playback-pause": "pause", "media-playback-stop": "stop",
    "view-refresh": "rotate-right", "network-wireless": "wifi", "system-shutdown": "power-off",
    "preferences-system-time": "clock", "mail-unread": "envelope",
    "credit-card": "credit-card",
    "view-more-vertical": "ellipsis-vertical",
    "view-dual": "table-columns",
    "process-working": "spinner",
    "emblem-synchronizing": "arrows-rotate",
    "zoom-fit-best": "maximize",
    "user-busy": "circle-minus",
    "network-cellular-signal-good": "signal",
    "audio-volume-low": "volume-low",
    "microphone-sensitivity-muted": "microphone-slash",
    "camera-video": "video",
    "video-x-generic": "film",
    "audio-x-generic": "music",
    "media-playlist-repeat": "repeat",
    "media-playlist-shuffle": "shuffle",
    "call-start": "phone",
    "package-x-generic": "box",
    "emblem-money": "money-bill",
    "alarm": "alarm-clock",
    "emblem-pinned": "thumbtack",
    "media-optical": "compact-disc",
    "checkbox": "square",
    "checkbox-checked": "square-check",
    "checkbox-mixed": "square-minus",
    "radio-checked": "circle-dot",
    "switch-on": "toggle-on",
    "switch-off": "toggle-off",
    "format-text-bold": "bold",
    "format-text-italic": "italic",
    "format-text-underline": "underline",
    "edit-undo": "rotate-left",
    "edit-clear": "delete-left",
    "folder-open": "folder-open",
    "folder-new": "folder-plus",
    "view-fullscreen": "expand",
    "view-restore": "compress",
    "view-sort-ascending": "arrow-down-short-wide",
    "view-sort-descending": "arrow-up-short-wide",
    "go-first": "backward-step",
    "go-last": "forward-step",
    "media-seek-forward": "forward",
    "media-seek-backward": "backward",
    "media-eject": "eject",
    "audio-headphones": "headphones",
    "video-display": "display",
    "computer-laptop": "laptop",
    "input-keyboard": "keyboard",
    "input-mouse": "computer-mouse",
    "input-gaming": "gamepad",
    "drive-harddisk": "hard-drive",
    "drive-removable-media": "usb",
    "network-wired": "ethernet",
    "network-server": "server",
    "weather-overcast": "cloud",
    "weather-showers": "cloud-rain",
    "weather-snow": "snowflake",
    "emblem-shopping-cart": "cart-shopping",
    "tag": "tag",
    "system-users": "user-group",
    "contact-new": "user-plus",
    "help-about": "circle-question",
    "emblem-important": "circle-exclamation",
    "security-high": "shield-halved",
    "format-justify-left": "align-left",
    "format-justify-center": "align-center",
    "format-justify-right": "align-right",
    "edit-select-all": "object-group",
    "edit-copy": "copy",
    "edit-paste": "paste",
    "edit-cut": "scissors",
    "document-save-as": "download",
    "document-send": "upload",
    "document-print": "print",
    "smartphone": "mobile-screen-button",
    "comment": "comment",
    "bell": "bell",
    "emblem-shared": "share-nodes",
    "insert-link": "link",
    "system-lock-screen": "lock",
    "unlock": "unlock",
    "key": "key",
    "view-reveal": "eye",
    "view-conceal": "eye-slash",
    "bookmark-new": "bookmark",
    "flag": "flag",
    "x-office-calendar": "calendar",
    "mark-location": "location-dot",
    "globe": "globe",
    "camera-photo": "camera",
    "audio-input-microphone": "microphone",
    "audio-volume-high": "volume-high",
    "audio-volume-muted": "volume-xmark",
    "image-x-generic": "image",
    "document-edit": "pencil",
    "view-filter": "filter",
    "preferences-other": "sliders",
    "weather-clear": "sun",
    "weather-clear-night": "moon",
    "battery": "battery-full",
    "emblem-ok": "circle-check",
    "weather-storm": "bolt",
    "code": "code",
    "utilities-terminal": "terminal",
    "mail-send": "paper-plane",
    "bug": "bug",
    "zoom-in": "magnifying-glass-plus",
    "zoom-out": "magnifying-glass-minus",
    "view-list": "list",
    "view-grid": "table-cells-large",
    "window-maximize": "window-maximize",
    "window-minimize": "window-minimize",
    "media-record": "circle",
    "document-new": "file-circle-plus",
}

# Our brand logo (a Simple Icons slug) -> Font Awesome's name where it is not the same word.
BRANDS = {
    "x": "x-twitter", "googlechrome": "chrome", "signal": "signal-messenger", "wechat": "weixin",
    "kalilinux": "linux", "linuxmint": "linux", "archlinux": "linux", "debian": "debian", "popos": "pop-os",
}
BRANDS = {k: v for k, v in BRANDS.items() if k not in ("kalilinux", "linuxmint", "archlinux")}


def load():
    path = os.path.join(ROOT, "names.json")
    return json.load(open(path)) if os.path.exists(path) else {}


def norm(name):
    return re.sub(r"[^a-z0-9]", "", name.lower())


def alias_names(fa, name):
    """The names that stand for the Font Awesome icon `name`: itself and its names of older versions."""
    names = [name]
    names += fa.get(name, {}).get("a", [])
    return names


def code_of(fa, name):
    e = fa.get(name)
    return int(e["u"], 16) if e else None


# Names that Font Awesome Pro uses for concepts that the Free download lacks. They are public names; the drawings are ours.
# Only names, no code points: those belong to the Pro download. Our icon -> Pro names.
PRO = {
    "battery-charging": ["battery-bolt"],
    "sidebar-show": ["sidebar"],
    "list-drag-handle": ["grip-dots-vertical", "grip-vertical"],
    "object-flip-horizontal": ["reflect-horizontal"],
    "object-flip-vertical": ["reflect-vertical"],
    "user-available": ["circle-user-check"],
    "view-more-vertical": ["ellipsis-stroke-vertical"],
}
