# MIT License - see LICENSE
"""More icons of NtIcons that follow Lucide's strokes (ISC License, see assets/icons/NOTICE.md), drawn with the strokes
and weights of Nt, named after the Font Awesome icon that they match: arrows, people, medicine, travel, design,
weather, games and more. Solid is a bolder stroke; a few simple shapes are filled."""
import math
import shapes
from shapes import *
from lucide import scaled, subpaths
from lucide_data import DATA
from icons9 import width

# The Font Awesome name -> the Lucide icon that the strokes come from.
MAP = {
    "anchor": "anchor",
    "arrow-down-1-9": "arrow-down-1-0",
    "arrow-down-a-z": "arrow-down-a-z",
    "arrow-down-long": "move-down",
    "arrow-down-wide-short": "arrow-down-wide-narrow",
    "arrow-left-long": "move-left",
    "arrow-pointer": "mouse-pointer",
    "arrow-right-long": "move-right",
    "arrow-rotate-left": "rotate-ccw",
    "arrow-rotate-right": "rotate-cw",
    "arrow-turn-down": "corner-right-down",
    "arrow-turn-up": "corner-right-up",
    "arrow-up-1-9": "arrow-up-0-1",
    "arrow-up-a-z": "arrow-up-a-z",
    "arrow-up-from-bracket": "share",
    "arrow-up-long": "move-up",
    "arrow-up-right-from-square": "external-link",
    "arrow-up-wide-short": "arrow-up-narrow-wide",
    "arrows-spin": "refresh-ccw",
    "at": "at-sign",
    "baby": "baby",
    "bandage": "bandage",
    "bezier-curve": "spline",
    "binoculars": "binoculars",
    "biohazard": "biohazard",
    "bolt-lightning": "zap",
    "bomb": "bomb",
    "bone": "bone",
    "brain": "brain",
    "brush": "brush",
    "calendar-check": "calendar-check",
    "calendar-minus": "calendar-minus",
    "calendar-plus": "calendar-plus",
    "calendar-week": "calendar-range",
    "calendar-xmark": "calendar-x",
    "capsules": "pill",
    "chair": "armchair",
    "charging-station": "plug-zap",
    "check-double": "check-check",
    "church": "church",
    "circle-chevron-down": "circle-chevron-down",
    "circle-chevron-left": "circle-chevron-left",
    "circle-chevron-right": "circle-chevron-right",
    "circle-chevron-up": "circle-chevron-up",
    "circle-user": "circle-user",
    "clock-rotate-left": "history",
    "closed-captioning": "captions",
    "cloud-bolt": "cloud-lightning",
    "cloud-moon": "cloud-moon",
    "cloud-showers-heavy": "cloud-rain",
    "cloud-sun-rain": "cloud-sun-rain",
    "comment-slash": "message-square-off",
    "compass-drafting": "drafting-compass",
    "diamond": "diamond",
    "dice-five": "dice-5",
    "dice-four": "dice-4",
    "dice-one": "dice-1",
    "dice-six": "dice-6",
    "dice-three": "dice-3",
    "dice-two": "dice-2",
    "down-left-and-up-right-to-center": "minimize-2",
    "ear-deaf": "ear-off",
    "ear-listen": "ear",
    "earth-americas": "earth",
    "eye-dropper": "pipette",
    "fan": "fan",
    "fill": "paint-bucket",
    "fire-flame-curved": "flame",
    "gavel": "gavel",
    "ghost": "ghost",
    "graduation-cap": "graduation-cap",
    "grip": "grip",
    "hand-holding-dollar": "hand-coins",
    "hand-holding-heart": "hand-heart",
    "hand-pointer": "pointer",
    "handshake": "handshake",
    "heart-circle-plus": "heart-plus",
    "heart-crack": "heart-crack",
    "hexagon": "hexagon",
    "hospital": "hospital",
    "hotel": "hotel",
    "hourglass-start": "hourglass",
    "images": "images",
    "info": "info",
    "kit-medical": "briefcase-medical",
    "language": "languages",
    "left-right": "move-horizontal",
    "lemon": "citrus",
    "life-ring": "life-buoy",
    "link-slash": "link-2-off",
    "map-pin": "map-pin",
    "martini-glass": "martini",
    "microphone-lines": "mic-vocal",
    "microscope": "microscope",
    "mug-saucer": "coffee",
    "newspaper": "newspaper",
    "octagon": "octagon",
    "paint-roller": "paint-roller",
    "paw": "paw-print",
    "pen-fancy": "pen-tool",
    "pen-ruler": "pencil-ruler",
    "pentagon": "pentagon",
    "people-group": "users-round",
    "phone-slash": "phone-off",
    "phone-volume": "phone-call",
    "plane-arrival": "plane-landing",
    "plane-departure": "plane-takeoff",
    "prescription-bottle": "pill-bottle",
    "puzzle-piece": "puzzle",
    "quote-right": "quote",
    "radiation": "radiation",
    "rainbow": "rainbow",
    "recycle": "recycle",
    "reply": "reply",
    "reply-all": "reply-all",
    "retweet": "repeat-2",
    "rocket": "rocket",
    "rotate": "refresh-cw",
    "ruler-combined": "ruler",
    "school": "school",
    "scroll": "scroll",
    "seedling": "sprout",
    "share": "forward",
    "shield": "shield",
    "ship": "ship",
    "shoe-prints": "footprints",
    "skull": "skull",
    "smog": "cloud-fog",
    "sort": "chevrons-up-down",
    "spray-can": "spray-can",
    "stethoscope": "stethoscope",
    "stopwatch": "timer",
    "store": "store",
    "suitcase": "luggage",
    "swatchbook": "swatch-book",
    "syringe": "syringe",
    "temperature-high": "thermometer-sun",
    "temperature-low": "thermometer-snowflake",
    "tent": "tent",
    "ticket": "ticket",
    "tornado": "tornado",
    "train": "train-front",
    "truck-medical": "ambulance",
    "universal-access": "accessibility",
    "up-down": "move-vertical",
    "up-right-and-down-left-from-center": "maximize-2",
    "user-gear": "user-cog",
    "user-lock": "user-lock",
    "user-pen": "user-pen",
    "user-shield": "user-shield",
    "user-slash": "user-round-x",
    "users": "users",
    "vial": "test-tube",
    "video-slash": "video-off",
    "virus": "virus",
    "wand-magic": "wand",
    "warehouse": "warehouse",
    "water": "waves",
}

# Icons whose Solid fills the biggest closed shape; the other closed shapes and the dots become holes in it.
FILL = {"hexagon", "octagon", "pentagon", "diamond", "shield", "map-pin", "dice-one", "dice-two", "dice-three",
        "dice-four", "dice-five", "dice-six", "ticket", "puzzle-piece", "ghost", "bomb"}


def area_of(pts):
    return abs(shapes.area(pts))


def draw(lucide_name, solid, fill):
    w = width(solid)
    subs = []
    for d in DATA[lucide_name]:
        subs += [(scaled(pts), closed) for pts, closed in subpaths(d)]
    out = []
    if solid and fill:
        shaped = [(area_of(p), i) for i, (p, c) in enumerate(subs) if len(p) > 2]
        main = max(shaped)[1] if shaped else None
        for i, (pts, c) in enumerate(subs):
            length = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:]))
            if i == main:
                out += polygon(pts) + line(pts, 0.8, close=True)
            elif c and len(pts) > 2:
                out += polygon(pts, hole=True)
            elif length < 0.3:
                out += circle(pts[0][0], pts[0][1], 0.75, hole=True)
            else:
                out += line(pts, w)
        return out
    for pts, c in subs:
        out += line(pts, w, close=c)
    return out


def make(lucide_name, fa):
    return lambda solid: draw(lucide_name, solid, fa in FILL)


ICONS = {fa: make(lucide, fa) for fa, lucide in MAP.items()}
