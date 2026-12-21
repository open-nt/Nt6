// MIT License - see LICENSE
//
// ntqmltocpp compiles QML documents to C++ for Nt Quick Ultralite, as qmltocpp does for Qt Quick Ultralite. Each
// document becomes a class whose members are its objects; the constructor parents them and sets up their bindings,
// handlers, animations and states. The fonts and images the documents use are baked into the program as arrays.
//
// The compiler types every expression. A property is a Qul::Property<T>, so reading one in a binding makes the
// binding depend on it; numbers, strings, booleans and colors are C++ values, and an object is a pointer.

#include "qfontengine_p.h"
#include "qjsparser_p.h"

#include <qul/private/generated.h>

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtGui/qfont.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qimage.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace QtJSPrivate;

namespace {

std::string str(const QString &s) { return s.toStdString(); }

// Errors and warnings.

struct CompileError {
    std::string file;
    int line;
    std::string message;
};

std::string g_file;

[[noreturn]] void fail(int line, const std::string &message) { throw CompileError{g_file, line, message}; }

void warn(int line, const std::string &message) {
    std::fprintf(stderr, "%s:%d: warning: %s\n", g_file.c_str(), line, message.c_str());
}

const std::string NS = "Qul::Private::Items::";

// Types.

enum class K { Void, Bool, Int, Real, String, Color, Object, Struct, Null };

struct TypeInfo;
struct Cls;
struct Obj;

struct Type {
    K k = K::Void;
    const TypeInfo *info = nullptr;
};

Type mk(K k, const TypeInfo *info = nullptr) {
    Type t;
    t.k = k;
    t.info = info;
    return t;
}

bool same(Type a, Type b) { return a.k == b.k && ((a.k != K::Object && a.k != K::Struct) || a.info == b.info); }

bool numeric(Type t) { return t.k == K::Int || t.k == K::Real || t.k == K::Bool; }

struct ParamInfo {
    std::string name;
    Type type;
};

struct PropInfo {
    Type type;
    std::string cpp;
    bool readonly = false;
    bool plain = false;              // a plain field, not a Qul::Property
    bool objectAlias = false;        // a reference to an object
    const TypeInfo *group = nullptr; // a grouped property: font, border, easing
};

struct SignalInfo {
    std::string cpp;
    std::vector<ParamInfo> params;
};

struct MethodInfo {
    std::string cpp;
    std::vector<ParamInfo> params;
    Type ret;
    bool retKnown = true;
    // A function declared in QML, compiled as a member function of the class that owns the object.
    FunctionNode *function = nullptr;
    Obj *scope = nullptr;
    Cls *owner = nullptr;
    bool inferring = false;
};

enum class Role {
    Plain,
    QtObject,
    Item,
    Group,
    Struct,
    Animation,
    PropertyAnimation,
    AnimationGroup,
    ScriptAction,
    Behavior,
    State,
    PropertyChanges,
    Transition,
    Connections,
    ListModel,
    ListElement,
    Component,
    Repeater
};

struct TypeInfo {
    std::string name;
    std::string cpp;
    const TypeInfo *base = nullptr;
    Role role = Role::Plain;
    std::map<std::string, PropInfo> props;
    std::map<std::string, SignalInfo> sigs;
    std::map<std::string, MethodInfo> methods;
    std::map<std::string, std::string> enums; // name -> C++ constant
    K animType = K::Void;                     // what a property animation animates; Void for any
    const TypeInfo *modelData = nullptr;      // the item type of a list model
    bool singleton = false;
    bool component = false; // a document's class, at global scope
    bool abstract = false;
    std::string header; // the header that declares it
    Cls *cls = nullptr;

    bool isA(const TypeInfo *other) const {
        for (const TypeInfo *t = this; t; t = t->base) {
            if (t == other)
                return true;
        }
        return false;
    }
    Role effectiveRole() const {
        for (const TypeInfo *t = this; t; t = t->base) {
            if (t->role != Role::Plain)
                return t->role;
        }
        return Role::Plain;
    }
    const PropInfo *prop(const std::string &n) const {
        for (const TypeInfo *t = this; t; t = t->base) {
            auto it = t->props.find(n);
            if (it != t->props.end())
                return &it->second;
        }
        return nullptr;
    }
    const SignalInfo *sig(const std::string &n) const {
        for (const TypeInfo *t = this; t; t = t->base) {
            auto it = t->sigs.find(n);
            if (it != t->sigs.end())
                return &it->second;
        }
        return nullptr;
    }
    MethodInfo *method(const std::string &n) const {
        for (const TypeInfo *t = this; t; t = t->base) {
            auto it = t->methods.find(n);
            if (it != t->methods.end())
                return const_cast<MethodInfo *>(&it->second);
        }
        return nullptr;
    }
    const std::string *enumValue(const std::string &n) const {
        for (const TypeInfo *t = this; t; t = t->base) {
            auto it = t->enums.find(n);
            if (it != t->enums.end())
                return &it->second;
        }
        return nullptr;
    }
    // How a declaration names the type; a document's class may share its name with a function, main.
    std::string decl() const { return component ? "struct " + cpp : cpp; }
};

std::deque<TypeInfo> g_store;
std::map<std::string, TypeInfo *> g_types;
const TypeInfo *g_item = nullptr;
const TypeInfo *g_object = nullptr;

TypeInfo *newType(const std::string &name, const std::string &cpp, const TypeInfo *base, Role role,
                  bool global = true) {
    g_store.emplace_back();
    TypeInfo *t = &g_store.back();
    t->name = name;
    t->cpp = cpp;
    t->base = base;
    t->role = role;
    if (global)
        g_types[name] = t;
    return t;
}

std::string typeName(Type t) {
    switch (t.k) {
    case K::Void:
        return "void";
    case K::Bool:
        return "bool";
    case K::Int:
        return "int";
    case K::Real:
        return "real";
    case K::String:
        return "string";
    case K::Color:
        return "color";
    case K::Null:
        return "null";
    case K::Object:
    case K::Struct:
        return t.info ? t.info->name : "object";
    }
    return "?";
}

std::string cppOf(Type t) {
    switch (t.k) {
    case K::Void:
        return "void";
    case K::Bool:
        return "bool";
    case K::Int:
        return "int";
    case K::Real:
        return "qreal";
    case K::String:
        return "std::string";
    case K::Color:
        return "Qul::PlatformInterface::Rgba32";
    case K::Null:
        return "std::nullptr_t";
    case K::Object:
        return t.info->decl() + " *";
    case K::Struct:
        return t.info->decl();
    }
    return "void";
}

void prop(TypeInfo *t, const std::string &name, K k, bool readonly = false, const TypeInfo *info = nullptr) {
    PropInfo p;
    p.type = mk(k, info);
    p.cpp = name;
    p.readonly = readonly;
    t->props[name] = p;
}

void field(TypeInfo *t, const std::string &name, K k, const TypeInfo *info = nullptr) {
    PropInfo p;
    p.type = mk(k, info);
    p.cpp = name;
    p.plain = true;
    t->props[name] = p;
}

void group(TypeInfo *t, const std::string &name, const TypeInfo *g) {
    PropInfo p;
    p.cpp = name;
    p.group = g;
    t->props[name] = p;
}

void sig(TypeInfo *t, const std::string &name, const std::string &cpp, std::vector<ParamInfo> params = {}) {
    SignalInfo s;
    s.cpp = cpp;
    s.params = std::move(params);
    t->sigs[name] = s;
}

void method(TypeInfo *t, const std::string &name, Type ret = Type(), std::vector<ParamInfo> params = {}) {
    MethodInfo m;
    m.cpp = name;
    m.ret = ret;
    m.params = std::move(params);
    t->methods[name] = m;
}

void enums(TypeInfo *t, const std::string &scope, const std::vector<std::string> &names) {
    for (const std::string &n : names)
        t->enums[n] = scope + "::" + n;
}

void registerBuiltins() {
    TypeInfo *qtObject = newType("QtObject", "Qul::Object", nullptr, Role::QtObject);
    g_object = qtObject;

    TypeInfo *item = newType("Item", NS + "Item", qtObject, Role::Item);
    g_item = item;
    for (const char *n :
         {"x", "y", "z", "width", "height", "implicitWidth", "implicitHeight", "opacity", "rotation", "scale"})
        prop(item, n, K::Real);
    prop(item, "transformOrigin", K::Int);
    prop(item, "visible", K::Bool);
    prop(item, "enabled", K::Bool);
    prop(item, "clip", K::Bool);
    prop(item, "state", K::String);
    enums(item, NS + "Item",
          {"TopLeft", "Top", "TopRight", "Left", "Center", "Right", "BottomLeft", "Bottom", "BottomRight"});

    TypeInfo *border = newType("Border", NS + "Border", nullptr, Role::Group, false);
    prop(border, "width", K::Real);
    prop(border, "color", K::Color);
    TypeInfo *rectangle = newType("Rectangle", NS + "Rectangle", item, Role::Plain);
    prop(rectangle, "color", K::Color);
    prop(rectangle, "radius", K::Real);
    group(rectangle, "border", border);

    TypeInfo *font = newType("Font", NS + "Font", nullptr, Role::Group, false);
    prop(font, "family", K::String);
    prop(font, "pixelSize", K::Int);
    prop(font, "pointSize", K::Real);
    prop(font, "bold", K::Bool);
    prop(font, "italic", K::Bool);
    TypeInfo *text = newType("Text", NS + "Text", item, Role::Plain);
    prop(text, "text", K::String);
    prop(text, "color", K::Color);
    for (const char *n : {"horizontalAlignment", "verticalAlignment", "wrapMode", "elide"})
        prop(text, n, K::Int);
    group(text, "font", font);
    enums(text, NS + "Text",
          {"AlignLeft", "AlignRight", "AlignHCenter", "AlignJustify", "AlignTop", "AlignBottom", "AlignVCenter",
           "NoWrap", "WordWrap", "WrapAnywhere", "Wrap", "ElideLeft", "ElideRight", "ElideMiddle", "ElideNone"});
    g_types["StaticText"] = text;

    TypeInfo *image = newType("Image", NS + "Image", item, Role::Plain);
    prop(image, "source", K::String);
    for (const char *n : {"fillMode", "horizontalAlignment", "verticalAlignment"})
        prop(image, n, K::Int);
    prop(image, "smooth", K::Bool);
    enums(image, NS + "Image",
          {"Stretch", "PreserveAspectFit", "PreserveAspectCrop", "Tile", "TileVertically", "TileHorizontally", "Pad",
           "AlignLeft", "AlignRight", "AlignHCenter", "AlignTop", "AlignBottom", "AlignVCenter"});
    TypeInfo *colorized = newType("ColorizedImage", NS + "ColorizedImage", image, Role::Plain);
    prop(colorized, "color", K::Color);

    TypeInfo *mouseEvent = newType("MouseEvent", NS + "MouseEvent", nullptr, Role::Struct, false);
    field(mouseEvent, "x", K::Real);
    field(mouseEvent, "y", K::Real);
    field(mouseEvent, "accepted", K::Bool);
    field(mouseEvent, "wasHeld", K::Bool);
    field(mouseEvent, "button", K::Int);
    field(mouseEvent, "buttons", K::Int);
    TypeInfo *mouseArea = newType("MouseArea", NS + "MouseArea", item, Role::Plain);
    prop(mouseArea, "pressed", K::Bool, true);
    prop(mouseArea, "containsMouse", K::Bool, true);
    prop(mouseArea, "mouseX", K::Real, true);
    prop(mouseArea, "mouseY", K::Real, true);
    prop(mouseArea, "preventStealing", K::Bool);
    prop(mouseArea, "propagateComposedEvents", K::Bool);
    const std::vector<ParamInfo> mouse = {{"mouse", mk(K::Struct, mouseEvent)}};
    sig(mouseArea, "pressed", "sigPressed", mouse);
    sig(mouseArea, "released", "sigReleased", mouse);
    sig(mouseArea, "clicked", "sigClicked", mouse);
    sig(mouseArea, "positionChanged", "sigPositionChanged", mouse);
    sig(mouseArea, "canceled", "sigCanceled");

    TypeInfo *positioner = newType("Positioner", NS + "Positioner", item, Role::Plain, false);
    positioner->abstract = true;
    prop(positioner, "spacing", K::Real);
    prop(positioner, "padding", K::Real);
    newType("Row", NS + "Row", positioner, Role::Plain);
    newType("Column", NS + "Column", positioner, Role::Plain);

    TypeInfo *repeater = newType("Repeater", NS + "Repeater", item, Role::Repeater);
    prop(repeater, "model", K::Int);
    prop(repeater, "count", K::Int, true);
    sig(repeater, "itemAdded", "sigItemAdded", {{"index", mk(K::Int)}, {"item", mk(K::Object, item)}});
    sig(repeater, "itemRemoved", "sigItemRemoved", {{"index", mk(K::Int)}, {"item", mk(K::Object, item)}});
    method(repeater, "itemAt", mk(K::Object, item), {{"index", mk(K::Int)}});

    TypeInfo *timer = newType("Timer", NS + "Timer", qtObject, Role::Plain);
    prop(timer, "interval", K::Int);
    prop(timer, "running", K::Bool);
    prop(timer, "repeat", K::Bool);
    prop(timer, "triggeredOnStart", K::Bool);
    sig(timer, "triggered", "sigTriggered");
    for (const char *n : {"start", "stop", "restart"})
        method(timer, n);

    TypeInfo *animation = newType("Animation", NS + "Animation", qtObject, Role::Animation);
    animation->abstract = true;
    prop(animation, "running", K::Bool);
    prop(animation, "paused", K::Bool);
    prop(animation, "alwaysRunToEnd", K::Bool);
    prop(animation, "loops", K::Int);
    sig(animation, "started", "sigStarted");
    sig(animation, "stopped", "sigStopped");
    sig(animation, "finished", "sigFinished");
    for (const char *n : {"start", "stop", "restart", "pause", "resume", "complete"})
        method(animation, n);
    animation->enums["Infinite"] = NS + "Animation::Infinite";

    TypeInfo *easing = newType("Easing", NS + "Easing", nullptr, Role::Group);
    prop(easing, "type", K::Int);
    prop(easing, "amplitude", K::Real);
    prop(easing, "overshoot", K::Real);
    prop(easing, "period", K::Real);
    const char *const curves[] = {"Quad", "Cubic", "Quart",   "Quint", "Sine",
                                  "Expo", "Circ",  "Elastic", "Back",  "Bounce"};
    easing->enums["Linear"] = NS + "Easing::Linear";
    for (const char *c : curves) {
        for (const char *p : {"In", "Out", "InOut", "OutIn"}) {
            const std::string n = std::string(p) + c;
            easing->enums[n] = NS + "Easing::" + n;
        }
    }

    TypeInfo *propertyAnimation = newType("PropertyAnimation", "", animation, Role::PropertyAnimation);
    prop(propertyAnimation, "duration", K::Int);
    group(propertyAnimation, "easing", easing);
    TypeInfo *numberAnimation = newType("NumberAnimation", "", propertyAnimation, Role::Plain);
    numberAnimation->animType = K::Real;
    TypeInfo *colorAnimation = newType("ColorAnimation", "", propertyAnimation, Role::Plain);
    colorAnimation->animType = K::Color;
    TypeInfo *pause = newType("PauseAnimation", NS + "PauseAnimation", animation, Role::Plain);
    prop(pause, "duration", K::Int);
    newType("ScriptAction", NS + "ScriptAction", animation, Role::ScriptAction);
    newType("SequentialAnimation", NS + "SequentialAnimation", animation, Role::AnimationGroup);
    newType("ParallelAnimation", NS + "ParallelAnimation", animation, Role::AnimationGroup);
    newType("Behavior", "", qtObject, Role::Behavior);
    newType("State", NS + "State", qtObject, Role::State);
    newType("PropertyChanges", "", qtObject, Role::PropertyChanges);
    newType("Transition", "", qtObject, Role::Transition);
    newType("Connections", "", qtObject, Role::Connections);
    newType("ListModel", "", qtObject, Role::ListModel);
    newType("ListElement", "", qtObject, Role::ListElement);
    newType("Component", "", qtObject, Role::Component);
}

// The generated classes and the objects in them.

struct Obj {
    QmlObjectNode *node = nullptr;
    const TypeInfo *type = nullptr;
    TypeInfo *ext = nullptr; // the object's own declarations, as a struct derived from its type
    std::string member;      // the member that holds it; empty for the root
    std::string id;
    Obj *parent = nullptr;
    Cls *cls = nullptr;
    bool isRoot = false;
    std::vector<Obj *> children;                          // the default property, in order
    std::vector<std::pair<std::string, Obj *>> valueObjs; // objects assigned to properties
    Obj *onTarget = nullptr;                              // `NumberAnimation on x`: the object and the property
    std::string onProp;
    std::vector<Obj *> states;
    Cls *delegate = nullptr;             // a Repeater's delegate
    Type animT;                          // the type a property animation or behavior animates
    std::string animTarget;              // the property it writes, as code in its class
    std::string cppType;                 // the type of the member
    const TypeInfo *modelData = nullptr; // a Repeater with a list model: the type of its items
    bool listModel = false;
    std::string repeaterType;
    std::vector<std::pair<std::string, Type>> roles; // a ListModel's roles
    bool noMember = false;
};

struct Cls {
    std::string name;  // Q_Delegate3, or the document's name
    std::string qname; // ::main::Q_Delegate3
    Cls *outer = nullptr;
    Obj *root = nullptr;
    TypeInfo *info = nullptr;
    std::vector<std::unique_ptr<Obj>> objs;
    std::map<std::string, Obj *> ids;
    std::vector<std::unique_ptr<Cls>> nested;
    bool isDelegate = false;
    Obj *repeater = nullptr;
    const TypeInfo *modelData = nullptr;
    std::vector<std::string> types, members, late, aliases, methodDecls, defs;
    std::vector<std::string> ctor, observes, after, completed;
    std::set<std::string> includes;
    int counter = 0;
    std::string file;
    std::string dir;
};

const TypeInfo *infoOf(const Obj *o) {
    if (o->isRoot)
        return o->cls->info;
    if (o->ext)
        return o->ext;
    return o->type;
}

// The qualified name without the leading ::, for out-of-line definitions.
std::string defName(const Cls *c) { return c->qname.substr(2); }

// The object, as an lvalue in the code of class from: "(*this)", "this->box", "(*this->q_outer)".
std::string lvIn(const Obj *o, const Cls *from, int line) {
    std::string ptr = "this";
    const Cls *c = from;
    while (c && c != o->cls) {
        ptr += "->q_outer";
        c = c->outer;
    }
    if (!c)
        fail(line, "'" + (o->id.empty() ? o->type->name : o->id) + "' is out of scope here");
    if (o->isRoot)
        return "(*" + ptr + ")";
    return ptr + "->" + o->member;
}

bool wrapped(const std::string &lv) { return lv.size() > 3 && lv.compare(0, 2, "(*") == 0 && lv.back() == ')'; }

std::string memberOf(const std::string &lv, const std::string &f) {
    if (wrapped(lv))
        return lv.substr(2, lv.size() - 3) + "->" + f;
    return lv + "." + f;
}

std::string addrOf(const std::string &lv) {
    if (wrapped(lv))
        return lv.substr(2, lv.size() - 3);
    return "&" + lv;
}

std::string derefPtr(const std::string &ptr) {
    if (ptr.size() > 1 && ptr[0] == '&')
        return ptr.substr(1);
    return "(*" + ptr + ")";
}

// Literals.

std::string cString(const std::string &s) {
    std::string out = "\"";
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        switch (ch) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20 || c >= 0x7f) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\%03o", c);
                out += buf;
            } else {
                out += ch;
            }
        }
    }
    return out + "\"";
}

std::string stringCode(const std::string &s) { return s.empty() ? "std::string()" : "std::string(" + cString(s) + ")"; }

bool isInt(double v) { return std::floor(v) == v && std::fabs(v) < 2147483647.0; }

std::string realCode(double v) {
    if (std::isnan(v))
        return "std::numeric_limits<qreal>::quiet_NaN()";
    if (std::isinf(v))
        return v > 0 ? "std::numeric_limits<qreal>::infinity()" : "-std::numeric_limits<qreal>::infinity()";
    // The shortest form that reads back as the same number.
    char buf[64];
    for (int precision = 15; precision <= 17; ++precision) {
        std::snprintf(buf, sizeof buf, "%.*g", precision, v);
        if (std::strtod(buf, nullptr) == v)
            break;
    }
    std::string s = buf;
    if (s.find_first_of(".e") == std::string::npos)
        s += ".0";
    return s;
}

std::set<char32_t> g_codePoints;
std::set<std::string> g_imageNames;

void noteString(const std::string &s) {
    const QString q = QString::fromStdString(s);
    for (int i = 0; i < q.size(); ++i) {
        char32_t cp = q.at(i).unicode();
        if (q.at(i).isHighSurrogate() && i + 1 < q.size()) {
            cp = QChar::surrogateToUcs4(q.at(i), q.at(i + 1));
            ++i;
        }
        if (cp >= 32)
            g_codePoints.insert(cp);
    }
    static const char *const extensions[] = {".png", ".jpg", ".jpeg", ".bmp", ".PNG", ".JPG"};
    for (const char *e : extensions) {
        const std::string ext = e;
        if (s.size() > ext.size() && s.compare(s.size() - ext.size(), ext.size(), ext) == 0)
            g_imageNames.insert(s);
    }
}

// A color name or #rgb, #rrggbb or #aarrggbb, as the runtime reads it; false if it is none.
bool parseColor(const std::string &name, Qul::PlatformInterface::Rgba32 &out) {
    out = Qul::Private::colorFromString(name);
    if (out.value() != 0)
        return true;
    const std::string lower = Qul::Private::toLowerCase(name);
    return lower == "transparent" || lower == "#0000" || lower == "#00000000";
}

std::string colorCode(const std::string &name, int line) {
    Qul::PlatformInterface::Rgba32 c;
    if (!parseColor(name, c))
        fail(line, "'" + name + "' is not a color");
    return "Qul::PlatformInterface::Rgba32(" + std::to_string(c.red()) + ", " + std::to_string(c.green()) + ", " +
           std::to_string(c.blue()) + ", " + std::to_string(c.alpha()) + ")";
}

// Expressions.

enum class EK { Value, Obj, Prop, Group, TypeRef, Global, Method, Signal, Func };

struct Ex {
    EK kind = EK::Value;
    std::string c;
    Type t;
    const TypeInfo *info = nullptr;
    Obj *obj = nullptr;
    bool readonly = false;
    bool plain = false;
    bool objectAlias = false;
    std::string name; // Global and Func
    std::string self; // Method, Signal and Func: the object or value it belongs to
    const SignalInfo *sig = nullptr;
    MethodInfo *method = nullptr;
    bool isNum = false;
    double num = 0;
    bool isStr = false;
    std::string strValue;
    std::string colorAlt; // a choice between two color names, as a color, for a color property
};

Ex value(const std::string &code, Type t) {
    Ex e;
    e.c = code;
    e.t = t;
    return e;
}

struct Local {
    std::string cpp;
    Type type;
    bool isConst = false;
};

struct Ctx {
    Cls *cls = nullptr;
    Obj *scope = nullptr;
    std::vector<std::map<std::string, Local>> locals;
    bool reads = false; // the expression read a property or called a function: not a constant
    Type ret;
    bool inferring = false;
    bool retSet = false;
    int tmp = 0;
};

const std::set<std::string> g_keywords = {
    "alignas",   "alignof",   "and",      "asm",      "auto",  "bitand",   "bitor",     "bool",     "break",
    "case",      "catch",     "char",     "class",    "compl", "const",    "constexpr", "continue", "decltype",
    "default",   "delete",    "do",       "double",   "else",  "enum",     "explicit",  "export",   "extern",
    "false",     "float",     "for",      "friend",   "goto",  "if",       "inline",    "int",      "long",
    "mutable",   "namespace", "new",      "noexcept", "not",   "nullptr",  "operator",  "or",       "private",
    "protected", "public",    "register", "return",   "short", "signed",   "sizeof",    "static",   "struct",
    "switch",    "template",  "this",     "throw",    "true",  "try",      "typedef",   "typeid",   "typename",
    "union",     "unsigned",  "using",    "virtual",  "void",  "volatile", "while",     "xor",      "main"};

std::string localName(const std::string &n) { return "l_" + n; }

Type typeFromName(const std::string &n, int line, bool allowVoid = false) {
    if (n == "int")
        return mk(K::Int);
    if (n == "real" || n == "double" || n == "number")
        return mk(K::Real);
    if (n == "bool")
        return mk(K::Bool);
    if (n == "string")
        return mk(K::String);
    if (n == "color")
        return mk(K::Color);
    if (n == "void" && allowVoid)
        return mk(K::Void);
    if (n == "var" || n == "variant")
        fail(line, "the type var is not supported; use a specific type");
    auto it = g_types.find(n);
    if (it != g_types.end()) {
        Role r = it->second->effectiveRole();
        if (r == Role::Struct)
            return mk(K::Struct, it->second);
        return mk(K::Object, it->second);
    }
    fail(line, "unknown type '" + n + "'");
}

const TypeInfo *resolveType(const std::string &name, int line);

Ex expr(Node *n, Ctx &ctx);
Ex rv(const Ex &e, Ctx &ctx, int line);
std::string conv(const Ex &v, Type to, int line);
void ensureTyped(MethodInfo *m, int line);

Ex objEx(Obj *o, Ctx &ctx, int line) {
    Ex e;
    e.kind = EK::Obj;
    e.c = lvIn(o, ctx.cls, line);
    e.info = infoOf(o);
    e.obj = o;
    e.t = mk(K::Object, e.info);
    return e;
}

// Looks name up as a member of an object: a property, group, signal or method.
bool memberOfInfo(const std::string &lv, const TypeInfo *info, Obj *obj, const std::string &name, Ctx &ctx, int line,
                  Ex &out) {
    if (name == "parent" && info->isA(g_item)) {
        if (obj && obj->parent && infoOf(obj->parent)->isA(g_item)) {
            out = objEx(obj->parent, ctx, line);
            return true;
        }
        out = value(memberOf(lv, "parentItem()"), mk(K::Object, g_item));
        ctx.reads = true;
        return true;
    }
    if (info->effectiveRole() == Role::ListModel && name == "count") {
        out = value(memberOf(lv, "count()"), mk(K::Int));
        ctx.reads = true;
        return true;
    }
    if (const PropInfo *p = info->prop(name)) {
        out = Ex();
        if (p->group) {
            out.kind = EK::Group;
            out.c = memberOf(lv, p->cpp);
            out.info = p->group;
            return true;
        }
        if (p->objectAlias) {
            out.kind = EK::Obj;
            out.c = memberOf(lv, p->cpp);
            out.info = p->type.info;
            out.t = p->type;
            return true;
        }
        out.kind = EK::Prop;
        out.c = memberOf(lv, p->cpp);
        out.t = p->type;
        out.readonly = p->readonly;
        out.plain = p->plain;
        return true;
    }
    if (const SignalInfo *s = info->sig(name)) {
        out = Ex();
        out.kind = EK::Signal;
        out.self = lv;
        out.sig = s;
        return true;
    }
    if (MethodInfo *m = info->method(name)) {
        out = Ex();
        out.kind = EK::Method;
        out.self = m->owner ? lvIn(m->owner->root, ctx.cls, line) : lv;
        out.method = m;
        return true;
    }
    return false;
}

Ex ident(const std::string &name, Ctx &ctx, int line) {
    for (auto it = ctx.locals.rbegin(); it != ctx.locals.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) {
            Ex e = value(f->second.cpp, f->second.type);
            ctx.reads = true;
            return e;
        }
    }
    Ex out;
    if (ctx.cls->isDelegate) {
        if (name == "index" || (name == "modelData" && !ctx.cls->modelData) ||
            (name == "model" && !ctx.cls->modelData)) {
            out.kind = EK::Prop;
            out.c = "this->q_index";
            out.t = mk(K::Int);
            out.readonly = true;
            return out;
        }
        if (name == "model") {
            out.kind = EK::Prop;
            out.c = "this->q_model";
            out.t = mk(K::Struct, ctx.cls->modelData);
            out.readonly = true;
            return out;
        }
        if (ctx.cls->modelData) {
            if (const PropInfo *p = ctx.cls->modelData->prop(name)) {
                ctx.reads = true;
                return value("this->q_model.value()." + p->cpp, p->type);
            }
        }
    }
    {
        auto it = ctx.cls->ids.find(name);
        if (it != ctx.cls->ids.end())
            return objEx(it->second, ctx, line);
    }
    if (ctx.scope && memberOfInfo(lvIn(ctx.scope, ctx.cls, line), infoOf(ctx.scope), ctx.scope, name, ctx, line, out))
        return out;
    for (Cls *c = ctx.cls; c; c = c->outer) {
        if (c != ctx.cls) {
            auto it = c->ids.find(name);
            if (it != c->ids.end())
                return objEx(it->second, ctx, line);
        }
        if (c->root != ctx.scope &&
            memberOfInfo(lvIn(c->root, ctx.cls, line), infoOf(c->root), c->root, name, ctx, line, out))
            return out;
    }
    if (name == "Math" || name == "Qt" || name == "console") {
        out.kind = EK::Global;
        out.name = name;
        return out;
    }
    if (name == "parseInt" || name == "parseFloat" || name == "Number" || name == "String" || name == "Boolean" ||
        name == "isNaN" || name == "isFinite" || name == "qsTr") {
        out.kind = EK::Func;
        out.name = name;
        return out;
    }
    if (name == "NaN")
        return value(realCode(std::numeric_limits<double>::quiet_NaN()), mk(K::Real));
    if (name == "Infinity")
        return value(realCode(std::numeric_limits<double>::infinity()), mk(K::Real));
    if (name == "undefined")
        return value("nullptr", mk(K::Null));
    if (g_types.count(name) || QFileInfo::exists(QString::fromStdString(ctx.cls->dir + "/" + name + ".qml"))) {
        const TypeInfo *t = resolveType(name, line);
        out.kind = EK::TypeRef;
        out.info = t;
        return out;
    }
    fail(line, "'" + name + "' is not defined");
}

Ex member(Node *n, Ctx &ctx) {
    const int line = n->line;
    if (n->b)
        fail(line, "computed member access, a[b], is not supported");
    const std::string name = str(n->str);
    Ex base = expr(n->a, ctx);
    Ex out;
    switch (base.kind) {
    case EK::Obj:
        if (memberOfInfo(base.c, base.info, base.obj, name, ctx, line, out))
            return out;
        fail(line, "'" + name + "' is not a member of " + base.info->name);
    case EK::Group:
        if (const PropInfo *p = base.info->prop(name)) {
            out.kind = EK::Prop;
            out.c = base.c + "." + p->cpp;
            out.t = p->type;
            out.readonly = p->readonly;
            return out;
        }
        fail(line, "'" + name + "' is not a member of " + base.info->name);
    case EK::TypeRef: {
        if (const std::string *e = base.info->enumValue(name)) {
            Ex v = value("int(" + *e + ")", mk(K::Int));
            return v;
        }
        if (base.info->singleton &&
            memberOfInfo("(*(&" + base.info->cpp + "::instance()))", base.info, nullptr, name, ctx, line, out))
            return out;
        fail(line, "'" + name + "' is not a member of " + base.info->name);
    }
    case EK::Global:
        if (base.name == "Math") {
            if (name == "PI")
                return value("3.14159265358979323846", mk(K::Real));
            if (name == "E")
                return value("2.71828182845904523536", mk(K::Real));
            if (name == "SQRT2")
                return value("1.41421356237309504880", mk(K::Real));
            if (name == "LN2")
                return value("0.69314718055994530942", mk(K::Real));
            if (name == "LN10")
                return value("2.30258509299404568402", mk(K::Real));
        }
        if (base.name == "Qt") {
            static const std::map<std::string, int> qtEnums = {
                {"AlignLeft", 1},  {"AlignRight", 2},   {"AlignHCenter", 4},   {"AlignJustify", 8},
                {"AlignTop", 32},  {"AlignBottom", 64}, {"AlignVCenter", 128}, {"AlignCenter", 132},
                {"NoButton", 0},   {"LeftButton", 1},   {"RightButton", 2},    {"MiddleButton", 4},
                {"Horizontal", 1}, {"Vertical", 2}};
            auto it = qtEnums.find(name);
            if (it != qtEnums.end()) {
                Ex v = value(std::to_string(it->second), mk(K::Int));
                v.isNum = true;
                v.num = it->second;
                return v;
            }
        }
        out.kind = EK::Func;
        out.name = base.name + "." + name;
        return out;
    case EK::Prop:
    case EK::Value: {
        Ex v = rv(base, ctx, line);
        switch (v.t.k) {
        case K::Object:
            if (memberOfInfo(derefPtr(v.c), v.t.info, nullptr, name, ctx, line, out))
                return out;
            fail(line, "'" + name + "' is not a member of " + v.t.info->name);
        case K::Struct:
            if (const PropInfo *p = v.t.info->prop(name)) {
                if (base.kind == EK::Value) {
                    out.kind = EK::Prop;
                    out.plain = true;
                    out.c = v.c + "." + p->cpp;
                    out.t = p->type;
                    return out;
                }
                return value(v.c + "." + p->cpp, p->type);
            }
            fail(line, "'" + name + "' is not a member of " + v.t.info->name);
        case K::String:
            if (name == "length")
                return value("Qul::Private::length(" + v.c + ")", mk(K::Int));
            out.kind = EK::Func;
            out.name = "string." + name;
            out.self = v.c;
            out.t = v.t;
            return out;
        case K::Int:
        case K::Real:
        case K::Bool:
        case K::Color:
            out.kind = EK::Func;
            out.name = "value." + name;
            out.self = v.c;
            out.t = v.t;
            return out;
        default:
            break;
        }
        fail(line, "a " + typeName(v.t) + " has no member '" + name + "'");
    }
    default:
        break;
    }
    fail(line, "'" + name + "' cannot be read here");
}

Ex rv(const Ex &e, Ctx &ctx, int line) {
    switch (e.kind) {
    case EK::Value:
        return e;
    case EK::Prop: {
        Ex v = value(e.plain ? e.c : e.c + ".value()", e.t);
        ctx.reads = true;
        return v;
    }
    case EK::Obj: {
        Ex v = value(addrOf(e.c), mk(K::Object, e.info));
        v.obj = e.obj;
        return v;
    }
    case EK::TypeRef:
        if (e.info->singleton)
            return value("(&" + e.info->cpp + "::instance())", mk(K::Object, e.info));
        fail(line, "the type " + e.info->name + " is not a value");
    case EK::Group:
        fail(line, "a grouped property is not a value; use one of its members");
    default:
        break;
    }
    fail(line, "a function is not a value; call it");
}

Type common(Type a, Type b, int line) {
    if (same(a, b))
        return a;
    if (numeric(a) && numeric(b))
        return (a.k == K::Real || b.k == K::Real) ? mk(K::Real) : mk(K::Int);
    if ((a.k == K::String && b.k == K::Color) || (a.k == K::Color && b.k == K::String))
        return mk(K::Color);
    if (a.k == K::Null && b.k == K::Object)
        return b;
    if (b.k == K::Null && a.k == K::Object)
        return a;
    if (a.k == K::Object && b.k == K::Object) {
        if (a.info->isA(b.info))
            return b;
        if (b.info->isA(a.info))
            return a;
        if (a.info->isA(g_item) && b.info->isA(g_item))
            return mk(K::Object, g_item);
        return mk(K::Object, g_object);
    }
    if (a.k == K::String || b.k == K::String)
        return mk(K::String);
    fail(line, "a " + typeName(a) + " and a " + typeName(b) + " have no common type");
}

std::string conv(const Ex &v, Type to, int line) {
    if (same(v.t, to) || to.k == K::Void)
        return v.c;
    switch (to.k) {
    case K::Real:
        if (v.t.k == K::Int)
            return v.isNum ? v.c : "static_cast<qreal>(" + v.c + ")";
        if (v.t.k == K::Bool)
            return "(" + v.c + " ? 1.0 : 0.0)";
        if (v.t.k == K::String)
            return "Qul::Private::toNumber(" + v.c + ")";
        break;
    case K::Int:
        if (v.t.k == K::Real) {
            if (v.isNum && std::isfinite(v.num))
                return std::to_string(static_cast<long long>(v.num));
            return "Qul::Private::toInt(" + v.c + ")";
        }
        if (v.t.k == K::Bool)
            return "(" + v.c + " ? 1 : 0)";
        if (v.t.k == K::String)
            return "Qul::Private::toInt(Qul::Private::toNumber(" + v.c + "))";
        break;
    case K::Bool:
        if (v.t.k == K::Int)
            return "(" + v.c + " != 0)";
        if (v.t.k == K::Real || v.t.k == K::String)
            return "Qul::Private::truthy(" + v.c + ")";
        if (v.t.k == K::Object)
            return "(" + v.c + " != nullptr)";
        if (v.t.k == K::Null)
            return "false";
        if (v.t.k == K::Color)
            return "true";
        break;
    case K::String:
        if (v.isNum)
            return stringCode(v.t.k == K::Int ? std::to_string(static_cast<long long>(v.num)) : v.c);
        if (v.t.k == K::Int || v.t.k == K::Real || v.t.k == K::Bool || v.t.k == K::Color)
            return "Qul::Private::toString(" + v.c + ")";
        break;
    case K::Color:
        if (v.t.k == K::String) {
            if (!v.colorAlt.empty())
                return v.colorAlt;
            if (v.isStr)
                return colorCode(v.strValue, line);
            return "Qul::Private::colorFromString(" + v.c + ")";
        }
        break;
    case K::Object:
        if (v.t.k == K::Null)
            return "nullptr";
        if (v.t.k == K::Object) {
            if (v.t.info->isA(to.info))
                return v.c;
            if (to.info->isA(v.t.info))
                return "static_cast<" + cppOf(to) + ">(" + v.c + ")";
        }
        break;
    default:
        break;
    }
    fail(line, "cannot use a " + typeName(v.t) + " as a " + typeName(to));
}

std::string args(const std::vector<std::string> &list) {
    std::string out;
    for (size_t i = 0; i < list.size(); ++i) {
        if (i)
            out += ", ";
        out += list[i];
    }
    return out;
}

std::vector<Ex> evalArgs(Node *n, Ctx &ctx) {
    std::vector<Ex> out;
    for (Node *a : n->list) {
        if (a->kind == Node::Kind::Spread)
            fail(n->line, "spread arguments are not supported");
        out.push_back(rv(expr(a, ctx), ctx, a->line));
    }
    return out;
}

Ex builtinCall(const Ex &callee, Node *n, Ctx &ctx) {
    const int line = n->line;
    const std::string &f = callee.name;
    std::vector<Ex> a = evalArgs(n, ctx);
    auto need = [&](size_t lo, size_t hi) {
        if (a.size() < lo || a.size() > hi)
            fail(line,
                 f + "() takes " + std::to_string(lo) + (hi != lo ? " to " + std::to_string(hi) : "") + " arguments");
    };
    auto real = [&](size_t i) { return conv(a[i], mk(K::Real), line); };
    auto allInt = [&]() {
        for (const Ex &e : a) {
            if (e.t.k != K::Int)
                return false;
        }
        return true;
    };
    static const std::map<std::string, std::string> unary = {{"Math.floor", "std::floor"},
                                                             {"Math.ceil", "std::ceil"},
                                                             {"Math.sqrt", "std::sqrt"},
                                                             {"Math.sin", "std::sin"},
                                                             {"Math.cos", "std::cos"},
                                                             {"Math.tan", "std::tan"},
                                                             {"Math.asin", "std::asin"},
                                                             {"Math.acos", "std::acos"},
                                                             {"Math.atan", "std::atan"},
                                                             {"Math.exp", "std::exp"},
                                                             {"Math.log", "std::log"},
                                                             {"Math.trunc", "std::trunc"},
                                                             {"Math.round", "Qul::Private::jsRound"},
                                                             {"Math.sign", "Qul::Private::jsSign"}};
    auto u = unary.find(f);
    if (u != unary.end()) {
        need(1, 1);
        return value(u->second + "(" + real(0) + ")", mk(K::Real));
    }
    if (f == "Math.abs") {
        need(1, 1);
        if (a[0].t.k == K::Int)
            return value("std::abs(" + a[0].c + ")", mk(K::Int));
        return value("std::fabs(" + real(0) + ")", mk(K::Real));
    }
    if (f == "Math.min" || f == "Math.max") {
        if (a.empty())
            fail(line, f + "() needs an argument");
        const bool ints = allInt();
        const Type t = mk(ints ? K::Int : K::Real);
        std::string code = conv(a[0], t, line);
        for (size_t i = 1; i < a.size(); ++i)
            code = std::string(f == "Math.min" ? "std::min" : "std::max") + "<" + cppOf(t) + ">(" + code + ", " +
                   conv(a[i], t, line) + ")";
        return value(code, t);
    }
    if (f == "Math.pow" || f == "Math.atan2") {
        need(2, 2);
        return value(std::string(f == "Math.pow" ? "std::pow" : "std::atan2") + "(" + real(0) + ", " + real(1) + ")",
                     mk(K::Real));
    }
    if (f == "Math.random") {
        need(0, 0);
        ctx.reads = true;
        return value("Qul::Private::random()", mk(K::Real));
    }
    if (f == "Qt.rgba" || f == "Qt.hsla") {
        need(3, 4);
        std::vector<std::string> parts = {real(0), real(1), real(2)};
        if (a.size() == 4)
            parts.push_back(real(3));
        return value("Qul::Private::" + std::string(f == "Qt.rgba" ? "rgba" : "hsla") + "(" + args(parts) + ")",
                     mk(K::Color));
    }
    if (f == "Qt.lighter" || f == "Qt.darker") {
        need(1, 2);
        std::vector<std::string> parts = {conv(a[0], mk(K::Color), line)};
        if (a.size() == 2)
            parts.push_back(real(1));
        return value("Qul::Private::" + std::string(f == "Qt.lighter" ? "lighter" : "darker") + "(" + args(parts) + ")",
                     mk(K::Color));
    }
    if (f == "console.log" || f == "console.info" || f == "console.debug" || f == "console.warn" ||
        f == "console.error") {
        std::vector<std::string> parts;
        for (const Ex &e : a)
            parts.push_back(conv(e, mk(K::String), line));
        return value("Qul::Private::consoleLog({" + args(parts) + "})", mk(K::Void));
    }
    if (f == "parseInt") {
        need(1, 2);
        std::string code = "Qul::Private::parseInt(" + conv(a[0], mk(K::String), line);
        if (a.size() == 2)
            code += ", " + conv(a[1], mk(K::Int), line);
        return value(code + ")", mk(K::Real));
    }
    if (f == "parseFloat") {
        need(1, 1);
        return value("Qul::Private::parseFloat(" + conv(a[0], mk(K::String), line) + ")", mk(K::Real));
    }
    if (f == "Number") {
        need(1, 1);
        return value(conv(a[0], mk(K::Real), line), mk(K::Real));
    }
    if (f == "String" || f == "qsTr") {
        need(1, 1);
        Ex v = value(conv(a[0], mk(K::String), line), mk(K::String));
        v.isStr = a[0].isStr;
        v.strValue = a[0].strValue;
        return v;
    }
    if (f == "Boolean") {
        need(1, 1);
        return value(conv(a[0], mk(K::Bool), line), mk(K::Bool));
    }
    if (f == "isNaN" || f == "isFinite") {
        need(1, 1);
        return value(std::string(f == "isNaN" ? "std::isnan" : "std::isfinite") + "(" + real(0) + ")", mk(K::Bool));
    }
    const std::string &s = callee.self;
    if (f == "string.toUpperCase" || f == "string.toLowerCase" || f == "string.trim") {
        need(0, 0);
        return value("Qul::Private::" + f.substr(7) + "(" + s + ")", mk(K::String));
    }
    if (f == "string.substring" || f == "string.slice") {
        need(1, 2);
        std::string end = a.size() == 2 ? conv(a[1], mk(K::Int), line) : "Qul::Private::length(" + s + ")";
        return value("Qul::Private::substring(" + s + ", " + conv(a[0], mk(K::Int), line) + ", " + end + ")",
                     mk(K::String));
    }
    if (f == "string.charAt") {
        need(1, 1);
        return value("Qul::Private::charAt(" + s + ", " + conv(a[0], mk(K::Int), line) + ")", mk(K::String));
    }
    if (f == "string.indexOf") {
        need(1, 1);
        return value("Qul::Private::indexOf(" + s + ", " + conv(a[0], mk(K::String), line) + ")", mk(K::Int));
    }
    if (f == "string.toString") {
        need(0, 0);
        return value(s, mk(K::String));
    }
    if (f == "value.toFixed") {
        need(0, 1);
        Ex self = value(s, callee.t);
        return value("Qul::Private::toFixed(" + conv(self, mk(K::Real), line) + ", " +
                         (a.empty() ? std::string("0") : conv(a[0], mk(K::Int), line)) + ")",
                     mk(K::String));
    }
    if (f == "value.toString") {
        need(0, 0);
        return value("Qul::Private::toString(" + s + ")", mk(K::String));
    }
    fail(line, f + "() is not supported");
}

Ex call(Node *n, Ctx &ctx) {
    const int line = n->line;
    Ex callee = expr(n->a, ctx);
    if (callee.kind == EK::Func)
        return builtinCall(callee, n, ctx);
    if (callee.kind == EK::Method) {
        MethodInfo *m = callee.method;
        ensureTyped(m, line);
        std::vector<Ex> a = evalArgs(n, ctx);
        if (a.size() != m->params.size())
            fail(line, m->cpp + "() takes " + std::to_string(m->params.size()) + " arguments");
        std::vector<std::string> codes;
        for (size_t i = 0; i < a.size(); ++i)
            codes.push_back(conv(a[i], m->params[i].type, line));
        ctx.reads = true;
        return value(memberOf(callee.self, m->cpp) + "(" + args(codes) + ")", m->ret);
    }
    if (callee.kind == EK::Signal) {
        const SignalInfo *s = callee.sig;
        std::vector<Ex> a = evalArgs(n, ctx);
        if (a.size() != s->params.size())
            fail(line, "the signal takes " + std::to_string(s->params.size()) + " arguments");
        std::vector<std::string> codes;
        for (size_t i = 0; i < a.size(); ++i)
            codes.push_back(conv(a[i], s->params[i].type, line));
        ctx.reads = true;
        return value(memberOf(callee.self, s->cpp) + "(" + args(codes) + ")", mk(K::Void));
    }
    fail(line, "this is not a function");
}

// Assigns code to a property or variable; returns the statement, without the semicolon.
std::string assignTo(const Ex &target, const std::string &code, int line) {
    if (target.kind == EK::Prop) {
        if (target.readonly)
            fail(line, "the property is read-only");
        if (target.plain)
            return target.c + " = " + code;
        return target.c + ".setValue(" + code + ")";
    }
    if (target.kind == EK::Value && !target.c.empty() && target.c.compare(0, 2, "l_") == 0)
        return target.c + " = " + code;
    fail(line, "cannot assign to this");
}

Ex binary(Op op, const Ex &a, const Ex &b, int line);

Ex numberEx(double v) {
    Ex e;
    e.isNum = true;
    e.num = v;
    if (isInt(v)) {
        e.t = mk(K::Int);
        e.c = std::to_string(static_cast<long long>(v));
        if (v < 0)
            e.c = "(" + e.c + ")";
    } else {
        e.t = mk(K::Real);
        e.c = realCode(v);
        if (v < 0)
            e.c = "(" + e.c + ")";
    }
    return e;
}

Ex binary(Op op, const Ex &a, const Ex &b, int line) {
    // Constant numbers fold, so that a literal stays a literal.
    if (a.isNum && b.isNum) {
        double r = 0;
        bool folded = true;
        switch (op) {
        case Op::Add:
            r = a.num + b.num;
            break;
        case Op::Sub:
            r = a.num - b.num;
            break;
        case Op::Mul:
            r = a.num * b.num;
            break;
        case Op::Div:
            r = a.num / b.num;
            break;
        default:
            folded = false;
        }
        if (folded)
            return numberEx(r);
    }
    switch (op) {
    case Op::Add:
        if (a.t.k == K::String || b.t.k == K::String) {
            Ex e =
                value("(" + conv(a, mk(K::String), line) + " + " + conv(b, mk(K::String), line) + ")", mk(K::String));
            if (a.t.k == K::String && b.t.k == K::String && a.isStr && b.isStr) {
                e.isStr = true;
                e.strValue = a.strValue + b.strValue;
                e.c = stringCode(e.strValue);
            }
            return e;
        }
        [[fallthrough]];
    case Op::Sub:
    case Op::Mul: {
        if (!numeric(a.t) || !numeric(b.t))
            fail(line, "arithmetic needs numbers, not a " + typeName(a.t) + " and a " + typeName(b.t));
        const char *o = op == Op::Add ? " + " : (op == Op::Sub ? " - " : " * ");
        if ((a.t.k == K::Int || a.t.k == K::Bool) && (b.t.k == K::Int || b.t.k == K::Bool))
            return value("(" + conv(a, mk(K::Int), line) + o + conv(b, mk(K::Int), line) + ")", mk(K::Int));
        return value("(" + conv(a, mk(K::Real), line) + o + conv(b, mk(K::Real), line) + ")", mk(K::Real));
    }
    case Op::Div:
        if (!numeric(a.t) || !numeric(b.t))
            fail(line, "division needs numbers");
        return value("(" + (a.t.k == K::Real ? a.c : "static_cast<qreal>(" + conv(a, mk(K::Int), line) + ")") + " / " +
                         conv(b, mk(K::Real), line) + ")",
                     mk(K::Real));
    case Op::Mod:
        if (a.t.k == K::Int && b.t.k == K::Int)
            return value("Qul::Private::jsMod(" + a.c + ", " + b.c + ")", mk(K::Int));
        return value("Qul::Private::jsMod(" + conv(a, mk(K::Real), line) + ", " + conv(b, mk(K::Real), line) + ")",
                     mk(K::Real));
    case Op::Exp:
        return value("std::pow(" + conv(a, mk(K::Real), line) + ", " + conv(b, mk(K::Real), line) + ")", mk(K::Real));
    case Op::Shl:
    case Op::Shr:
    case Op::UShr:
    case Op::BitAnd:
    case Op::BitOr:
    case Op::BitXor: {
        const char *o = op == Op::Shl      ? " << "
                        : op == Op::Shr    ? " >> "
                        : op == Op::UShr   ? " >> "
                        : op == Op::BitAnd ? " & "
                        : op == Op::BitOr  ? " | "
                                           : " ^ ";
        return value("(" + conv(a, mk(K::Int), line) + o + conv(b, mk(K::Int), line) + ")", mk(K::Int));
    }
    case Op::Lt:
    case Op::Gt:
    case Op::Le:
    case Op::Ge: {
        const char *o = op == Op::Lt ? " < " : op == Op::Gt ? " > " : op == Op::Le ? " <= " : " >= ";
        if (a.t.k == K::String && b.t.k == K::String)
            return value("(" + a.c + o + b.c + ")", mk(K::Bool));
        if (!numeric(a.t) || !numeric(b.t))
            fail(line, "cannot compare a " + typeName(a.t) + " and a " + typeName(b.t));
        const Type t = common(a.t, b.t, line);
        return value("(" + conv(a, t, line) + o + conv(b, t, line) + ")", mk(K::Bool));
    }
    case Op::Eq:
    case Op::Ne:
    case Op::StrictEq:
    case Op::StrictNe: {
        const bool ne = op == Op::Ne || op == Op::StrictNe;
        const char *o = ne ? " != " : " == ";
        Type t;
        if (numeric(a.t) && numeric(b.t))
            t = (a.t.k == K::Bool && b.t.k == K::Bool) ? mk(K::Bool) : common(a.t, b.t, line);
        else if ((a.t.k == K::String && numeric(b.t)) || (b.t.k == K::String && numeric(a.t)))
            t = mk(K::Real);
        else
            t = common(a.t, b.t, line);
        if (t.k == K::Object && (a.t.k == K::Null || b.t.k == K::Null))
            return value("(" + (a.t.k == K::Null ? b.c : a.c) + o + "nullptr)", mk(K::Bool));
        return value("(" + conv(a, t, line) + o + conv(b, t, line) + ")", mk(K::Bool));
    }
    default:
        break;
    }
    fail(line, "this operator is not supported");
}

Ex update(Node *n, Ctx &ctx) {
    const int line = n->line;
    Ex target = expr(n->a, ctx);
    Ex cur = rv(target, ctx, line);
    if (!numeric(cur.t))
        fail(line, "++ and -- need a number");
    const char *o = n->op == Op::Inc ? "++" : "--";
    if (target.kind == EK::Value)
        return value(n->flag ? "(" + std::string(o) + cur.c + ")" : "(" + cur.c + o + ")", cur.t);
    Ex one = numberEx(1);
    Ex next = binary(n->op == Op::Inc ? Op::Add : Op::Sub, cur, one, line);
    return value(assignTo(target, conv(next, target.t, line), line), mk(K::Void));
}

Ex assign(Node *n, Ctx &ctx) {
    const int line = n->line;
    Ex target = expr(n->a, ctx);
    Ex v = rv(expr(n->b, ctx), ctx, n->b->line);
    if (n->op != Op::None)
        v = binary(n->op, rv(target, ctx, line), v, line);
    Type t = target.kind == EK::Prop || target.kind == EK::Value ? target.t : Type();
    if (target.kind != EK::Prop && target.kind != EK::Value)
        fail(line, "cannot assign to this");
    const std::string code = assignTo(target, conv(v, t, line), line);
    if (target.kind == EK::Value)
        return value("(" + code + ")", t);
    return value(code, mk(K::Void));
}

Ex logical(Node *n, Ctx &ctx) {
    const int line = n->line;
    Ex a = rv(expr(n->a, ctx), ctx, n->a->line);
    Ex b = rv(expr(n->b, ctx), ctx, n->b->line);
    if (n->op == Op::Nullish) {
        if (a.t.k == K::Object)
            return value("(" + a.c + " ? " + a.c + " : " + conv(b, a.t, line) + ")", a.t);
        return a;
    }
    const bool andOp = n->op == Op::And;
    if (a.t.k == K::Bool && b.t.k == K::Bool)
        return value("(" + a.c + (andOp ? " && " : " || ") + b.c + ")", mk(K::Bool));
    if (same(a.t, b.t) || (numeric(a.t) && numeric(b.t))) {
        const Type t = common(a.t, b.t, line);
        const std::string ta = cppOf(t);
        const std::string first = conv(a, t, line);
        return value("[&]() -> " + ta + " { const " + ta + " q_v = " + first + "; return Qul::Private::truthy(q_v) ? " +
                         (andOp ? conv(b, t, line) + " : q_v; }()" : "q_v : " + conv(b, t, line) + "; }()"),
                     t);
    }
    return value("(" + conv(a, mk(K::Bool), line) + (andOp ? " && " : " || ") + conv(b, mk(K::Bool), line) + ")",
                 mk(K::Bool));
}

Ex expr(Node *n, Ctx &ctx) {
    const int line = n->line;
    switch (n->kind) {
    case Node::Kind::Number:
        return numberEx(n->num);
    case Node::Kind::String: {
        Ex e = value(stringCode(str(n->str)), mk(K::String));
        e.isStr = true;
        e.strValue = str(n->str);
        noteString(e.strValue);
        return e;
    }
    case Node::Kind::Template: {
        std::string code;
        for (int i = 0; i < n->strs.size(); ++i) {
            const std::string part = str(n->strs.at(i));
            noteString(part);
            if (!part.empty())
                code += (code.empty() ? "" : " + ") + stringCode(part);
            if (size_t(i) < n->list.size()) {
                Ex v = rv(expr(n->list[size_t(i)], ctx), ctx, line);
                code += (code.empty() ? "" : " + ") + conv(v, mk(K::String), line);
            }
        }
        return value(code.empty() ? "std::string()" : "(" + code + ")", mk(K::String));
    }
    case Node::Kind::Identifier:
        return ident(str(n->str), ctx, line);
    case Node::Kind::True:
    case Node::Kind::False: {
        Ex e = value(n->kind == Node::Kind::True ? "true" : "false", mk(K::Bool));
        return e;
    }
    case Node::Kind::Null:
        return value("nullptr", mk(K::Null));
    case Node::Kind::This:
        fail(line, "'this' is not supported; use an id");
    case Node::Kind::Member:
        return member(n, ctx);
    case Node::Kind::Call:
        return call(n, ctx);
    case Node::Kind::Unary: {
        Ex a = rv(expr(n->a, ctx), ctx, line);
        switch (n->op) {
        case Op::Not:
            return value("!" + conv(a, mk(K::Bool), line), mk(K::Bool));
        case Op::Minus:
            if (a.isNum)
                return numberEx(-a.num);
            if (a.t.k == K::Int)
                return value("(-" + a.c + ")", mk(K::Int));
            return value("(-" + conv(a, mk(K::Real), line) + ")", mk(K::Real));
        case Op::Plus:
            if (a.t.k == K::Int || a.t.k == K::Real)
                return a;
            return value(conv(a, mk(K::Real), line), mk(K::Real));
        case Op::BitNot:
            return value("(~" + conv(a, mk(K::Int), line) + ")", mk(K::Int));
        case Op::Void:
            return value("static_cast<void>(" + a.c + ")", mk(K::Void));
        default:
            fail(line, "this operator is not supported");
        }
    }
    case Node::Kind::Update:
        return update(n, ctx);
    case Node::Kind::Binary: {
        Ex a = rv(expr(n->a, ctx), ctx, n->a->line);
        Ex b = rv(expr(n->b, ctx), ctx, n->b->line);
        return binary(n->op, a, b, line);
    }
    case Node::Kind::Logical:
        return logical(n, ctx);
    case Node::Kind::Assign:
        return assign(n, ctx);
    case Node::Kind::Conditional: {
        Ex test = rv(expr(n->a, ctx), ctx, n->a->line);
        Ex a = rv(expr(n->b, ctx), ctx, n->b->line);
        Ex b = rv(expr(n->c, ctx), ctx, n->c->line);
        Type t = common(a.t, b.t, line);
        const std::string testCode = conv(test, mk(K::Bool), line);
        Ex out = value("(" + testCode + " ? " + conv(a, t, line) + " : " + conv(b, t, line) + ")", t);
        // Two color names make a color without parsing a string at run time.
        const auto colorOf = [&](const Ex &e) -> std::string {
            Qul::PlatformInterface::Rgba32 parsed;
            if (e.isStr && parseColor(e.strValue, parsed))
                return colorCode(e.strValue, line);
            if (!e.colorAlt.empty())
                return e.colorAlt;
            if (e.t.k == K::Color)
                return e.c;
            return std::string();
        };
        if (t.k == K::String) {
            const std::string ca = colorOf(a);
            const std::string cb = colorOf(b);
            if (!ca.empty() && !cb.empty())
                out.colorAlt = "(" + testCode + " ? " + ca + " : " + cb + ")";
        }
        return out;
    }
    case Node::Kind::Sequence: {
        std::string code;
        Ex last;
        for (Node *e : n->list) {
            last = rv(expr(e, ctx), ctx, e->line);
            code += (code.empty() ? "" : ", ") + last.c;
        }
        return value("(" + code + ")", last.t);
    }
    default:
        break;
    }
    fail(line, "this kind of expression is not supported");
}

// Statements.

struct Out {
    std::vector<std::string> lines;
    void add(int indent, const std::string &s) { lines.push_back(std::string(size_t(indent) * 4, ' ') + s); }
};

void stmt(Node *n, Ctx &ctx, Out &out, int ind);

void block(Node *n, Ctx &ctx, Out &out, int ind) {
    ctx.locals.emplace_back();
    if (n->kind == Node::Kind::Block) {
        for (Node *s : n->list)
            stmt(s, ctx, out, ind);
    } else {
        stmt(n, ctx, out, ind);
    }
    ctx.locals.pop_back();
}

void returnValue(Node *e, Ctx &ctx, Out &out, int ind, int line) {
    if (!e) {
        if (ctx.inferring && !ctx.retSet) {
            ctx.ret = mk(K::Void);
            ctx.retSet = true;
        }
        if (ctx.ret.k != K::Void)
            fail(line, "the function must return a " + typeName(ctx.ret));
        out.add(ind, "return;");
        return;
    }
    Ex v = rv(expr(e, ctx), ctx, line);
    if (ctx.inferring && !ctx.retSet) {
        ctx.ret = v.t.k == K::Null ? mk(K::Object, g_object) : v.t;
        ctx.retSet = true;
    }
    if (ctx.ret.k == K::Void) {
        if (v.t.k != K::Void && v.t.k != K::Null)
            out.add(ind, "static_cast<void>(" + v.c + ");");
        else if (v.t.k == K::Void)
            out.add(ind, v.c + ";");
        out.add(ind, "return;");
        return;
    }
    out.add(ind, "return " + conv(v, ctx.ret, line) + ";");
}

void stmt(Node *n, Ctx &ctx, Out &out, int ind) {
    const int line = n->line;
    switch (n->kind) {
    case Node::Kind::ExprStmt: {
        Ex e = expr(n->a, ctx);
        if (e.kind != EK::Value)
            e = rv(e, ctx, line);
        if (e.t.k == K::Void)
            out.add(ind, e.c + ";");
        else
            out.add(ind, "static_cast<void>(" + e.c + ");");
        return;
    }
    case Node::Kind::VarDecl:
        for (Node *d : n->list) {
            const std::string name = str(d->str);
            if (!d->a)
                fail(line, "'" + name + "' needs an initial value, so that its type is known");
            Ex v = rv(expr(d->a, ctx), ctx, d->a->line);
            Type t = v.t;
            if (t.k == K::Null || t.k == K::Void)
                fail(line, "cannot tell the type of '" + name + "' from its initial value");
            Local l;
            l.cpp = localName(name);
            l.type = t;
            l.isConst = n->op2 == 2;
            out.add(ind, std::string(l.isConst ? "const " : "") + cppOf(t) + " " + l.cpp + " = " + v.c + ";");
            ctx.locals.back()[name] = l;
        }
        return;
    case Node::Kind::Block:
        out.add(ind, "{");
        block(n, ctx, out, ind + 1);
        out.add(ind, "}");
        return;
    case Node::Kind::If: {
        Ex c = rv(expr(n->a, ctx), ctx, line);
        out.add(ind, "if (" + conv(c, mk(K::Bool), line) + ") {");
        block(n->b, ctx, out, ind + 1);
        if (n->c) {
            out.add(ind, "} else {");
            block(n->c, ctx, out, ind + 1);
        }
        out.add(ind, "}");
        return;
    }
    case Node::Kind::For: {
        out.add(ind, "{");
        ctx.locals.emplace_back();
        if (n->a) {
            if (n->a->kind == Node::Kind::VarDecl) {
                stmt(n->a, ctx, out, ind + 1);
            } else {
                Ex e = rv(expr(n->a, ctx), ctx, line);
                out.add(ind + 1, (e.t.k == K::Void ? e.c : "static_cast<void>(" + e.c + ")") + ";");
            }
        }
        std::string test;
        if (n->b)
            test = conv(rv(expr(n->b, ctx), ctx, line), mk(K::Bool), line);
        std::string step;
        if (n->c)
            step = rv(expr(n->c, ctx), ctx, line).c;
        out.add(ind + 1, "for (; " + test + "; " + step + ") {");
        block(n->d, ctx, out, ind + 2);
        out.add(ind + 1, "}");
        ctx.locals.pop_back();
        out.add(ind, "}");
        return;
    }
    case Node::Kind::While: {
        Ex c = rv(expr(n->a, ctx), ctx, line);
        out.add(ind, "while (" + conv(c, mk(K::Bool), line) + ") {");
        block(n->d, ctx, out, ind + 1);
        out.add(ind, "}");
        return;
    }
    case Node::Kind::DoWhile: {
        out.add(ind, "do {");
        block(n->d, ctx, out, ind + 1);
        Ex c = rv(expr(n->a, ctx), ctx, line);
        out.add(ind, "} while (" + conv(c, mk(K::Bool), line) + ");");
        return;
    }
    case Node::Kind::Return:
        returnValue(n->a, ctx, out, ind, line);
        return;
    case Node::Kind::Break:
    case Node::Kind::Continue:
        if (!n->str.isEmpty())
            fail(line, "labels are not supported");
        out.add(ind, n->kind == Node::Kind::Break ? "break;" : "continue;");
        return;
    case Node::Kind::Switch: {
        Ex d = rv(expr(n->a, ctx), ctx, line);
        const std::string var = "q_switch" + std::to_string(ctx.tmp++);
        out.add(ind, "do {");
        out.add(ind + 1, "const " + cppOf(d.t) + " " + var + " = " + d.c + ";");
        out.add(ind + 1, "bool " + var + "_matched = false;");
        Ex dv = value(var, d.t);
        // A JavaScript switch falls through like C++'s, but its cases may be any expression.
        bool hasDefault = false;
        for (size_t i = 0; i < n->list.size(); ++i) {
            Node *c = n->list[i];
            if (!c->a) {
                hasDefault = true;
                if (i + 1 != n->list.size())
                    fail(c->line, "default must be the last clause of a switch");
                out.add(ind + 1, var + "_matched = true;");
                out.add(ind + 1, "{");
            } else {
                Ex cv = rv(expr(c->a, ctx), ctx, c->line);
                Ex eq = binary(Op::StrictEq, dv, cv, c->line);
                out.add(ind + 1, "if (" + var + "_matched || " + eq.c + ") {");
                out.add(ind + 2, var + "_matched = true;");
            }
            ctx.locals.emplace_back();
            for (Node *s : c->list)
                stmt(s, ctx, out, ind + 2);
            ctx.locals.pop_back();
            out.add(ind + 1, "}");
        }
        if (!hasDefault)
            out.add(ind + 1, "static_cast<void>(" + var + "_matched);");
        out.add(ind, "} while (false);");
        return;
    }
    case Node::Kind::Empty:
        return;
    case Node::Kind::FuncDecl:
        fail(line, "nested functions are not supported");
    case Node::Kind::Throw:
    case Node::Kind::Try:
        fail(line, "exceptions are not supported");
    case Node::Kind::ForIn:
        fail(line, "for...in and for...of are not supported");
    default:
        break;
    }
    fail(line, "this kind of statement is not supported");
}

// The body of a function or handler, with params as locals.
std::vector<std::string> body(Node *bodyNode, Node *exprBody, Ctx &ctx, int ind) {
    Out out;
    if (exprBody) {
        if (ctx.ret.k == K::Void && !ctx.inferring) {
            Ex e = rv(expr(exprBody, ctx), ctx, exprBody->line);
            out.add(ind, (e.t.k == K::Void ? e.c : "static_cast<void>(" + e.c + ")") + ";");
        } else {
            returnValue(exprBody, ctx, out, ind, exprBody->line);
        }
    } else if (bodyNode) {
        ctx.locals.emplace_back();
        for (Node *s : bodyNode->list)
            stmt(s, ctx, out, ind);
        ctx.locals.pop_back();
    }
    return out.lines;
}

std::string paramList(const std::vector<ParamInfo> &params) {
    std::vector<std::string> parts;
    for (const ParamInfo &p : params)
        parts.push_back(cppOf(p.type) + " " + localName(p.name));
    return args(parts);
}

void ensureTyped(MethodInfo *m, int line) {
    if (m->retKnown)
        return;
    if (m->inferring)
        fail(line, "cannot tell what the recursive function " + m->cpp + "() returns; give it a return type");
    m->inferring = true;
    Ctx ctx;
    ctx.cls = m->owner;
    ctx.scope = m->scope;
    ctx.inferring = true;
    ctx.locals.emplace_back();
    for (const ParamInfo &p : m->params)
        ctx.locals.back()[p.name] = Local{localName(p.name), p.type, false};
    body(m->function->body, m->function->exprBody, ctx, 1);
    m->ret = ctx.retSet ? ctx.ret : mk(K::Void);
    m->retKnown = true;
    m->inferring = false;
}

// Documents.

struct Doc {
    std::string name;
    std::string path;
    std::shared_ptr<ProgramData> program;
    std::unique_ptr<Cls> cls;
    int state = 0; // 0 not started, 1 in progress, 2 done
};

std::map<std::string, Doc> g_docs;
std::vector<std::string> g_importPaths;
std::vector<Doc *> g_order;

void processDoc(Doc &doc);

const TypeInfo *resolveType(const std::string &qualified, int line) {
    std::string name = qualified;
    const size_t dot = name.rfind('.');
    if (dot != std::string::npos)
        name = name.substr(dot + 1);
    auto it = g_types.find(name);
    if (it != g_types.end())
        return it->second;
    auto d = g_docs.find(name);
    if (d == g_docs.end()) {
        for (const std::string &dir : g_importPaths) {
            const std::string path = dir + "/" + name + ".qml";
            if (QFileInfo::exists(QString::fromStdString(path))) {
                Doc &doc = g_docs[name];
                doc.name = name;
                doc.path = path;
                d = g_docs.find(name);
                break;
            }
        }
    }
    if (d == g_docs.end())
        fail(line, "unknown type '" + qualified + "'");
    if (d->second.state == 1)
        fail(line, "the component " + name + " uses itself");
    const std::string saved = g_file;
    processDoc(d->second);
    g_file = saved;
    return g_types.at(name);
}

std::string newMember(Cls *cls, const std::string &id) {
    if (!id.empty()) {
        const TypeInfo *rootInfo = cls->root ? cls->root->type : nullptr;
        bool clash = g_keywords.count(id) || id.compare(0, 2, "q_") == 0;
        if (rootInfo && (rootInfo->prop(id) || rootInfo->sig(id) || rootInfo->method(id)))
            clash = true;
        return clash ? "q_id_" + id : id;
    }
    return "q_obj" + std::to_string(++cls->counter);
}

Obj *build(Cls *cls, QmlObjectNode *node, Obj *parent, bool root);

void makeDelegate(Cls *cls, Obj *rep, QmlObjectNode *node) {
    if (node->typeName == QLatin1String("Component")) {
        if (node->children.size() != 1)
            fail(node->line, "a Component needs exactly one object");
        node = node->children[0];
    }
    auto d = std::make_unique<Cls>();
    d->name = "Q_Delegate" + std::to_string(++cls->counter);
    d->qname = cls->qname + "::" + d->name;
    d->outer = cls;
    d->isDelegate = true;
    d->repeater = rep;
    d->file = cls->file;
    d->dir = cls->dir;
    Cls *raw = d.get();
    cls->nested.push_back(std::move(d));
    rep->delegate = raw;
    build(raw, node, nullptr, true);
}

Obj *build(Cls *cls, QmlObjectNode *node, Obj *parent, bool root) {
    const TypeInfo *type = resolveType(str(node->typeName), node->line);
    auto owned = std::make_unique<Obj>();
    Obj *o = owned.get();
    cls->objs.push_back(std::move(owned));
    o->node = node;
    o->type = type;
    o->cls = cls;
    o->parent = parent;
    o->isRoot = root;
    if (type->abstract)
        fail(node->line, type->name + " cannot be created");
    if (root) {
        cls->root = o;
        cls->info = newType(cls->name, cls->qname, type, Role::Plain, false);
        cls->info->cls = cls;
    }
    if (!node->id.isEmpty()) {
        o->id = str(node->id);
        if (cls->ids.count(o->id))
            fail(node->line, "the id '" + o->id + "' is used twice");
        cls->ids[o->id] = o;
    }
    if (!root)
        o->member = newMember(cls, o->id);
    const Role role = type->effectiveRole();
    if (role == Role::Repeater) {
        if (node->children.size() > 1)
            fail(node->line, "a Repeater has one delegate");
        if (!node->children.empty())
            makeDelegate(cls, o, node->children[0]);
    } else if (role == Role::ListModel) {
        o->noMember = false;
    } else if (role == Role::Component) {
        fail(node->line, "a Component is only supported as a Repeater's delegate");
    } else {
        for (QmlObjectNode *child : node->children)
            o->children.push_back(build(cls, child, o, false));
    }
    if (role == Role::State || role == Role::PropertyChanges || role == Role::Connections || role == Role::Transition)
        o->noMember = true;
    for (QmlBinding *b : node->bindings) {
        const std::string name = str(b->name);
        if (b->onAssignment && b->object) {
            Obj *child = build(cls, b->object, o, false);
            child->onTarget = o;
            child->onProp = name;
            o->children.push_back(child);
        } else if (name == "delegate" && role == Role::Repeater) {
            if (!b->object)
                fail(b->line, "the delegate must be an object");
            makeDelegate(cls, o, b->object);
        } else if (name == "states") {
            std::vector<QmlObjectNode *> list = b->objects;
            if (b->object)
                list.push_back(b->object);
            for (QmlObjectNode *s : list) {
                Obj *state = build(cls, s, o, false);
                if (state->type->effectiveRole() != Role::State)
                    fail(s->line, "states holds State objects");
                o->states.push_back(state);
            }
        } else if (name == "transitions") {
            warn(b->line, "transitions are not supported yet and are ignored");
        } else if (b->object) {
            o->valueObjs.push_back({name, build(cls, b->object, o, false)});
        } else if (!b->objects.empty()) {
            if (name != "data" && name != "children" && name != "resources" && name != "changes" &&
                name != "animations")
                fail(b->line, "a list of objects is not supported for '" + name + "'");
            for (QmlObjectNode *child : b->objects)
                o->children.push_back(build(cls, child, o, false));
        }
    }
    for (QmlPropertyDecl *p : node->properties) {
        if (p->value && p->value->object)
            o->valueObjs.push_back({str(p->name), build(cls, p->value->object, o, false)});
    }
    return o;
}

// Declarations: the properties, signals and functions an object declares, the types of animations, and models.

TypeInfo *declInfo(Obj *o) {
    if (o->isRoot)
        return o->cls->info;
    if (!o->ext) {
        o->ext = newType(infoOf(o)->name, o->cls->qname + "::Q_Type_" + o->member, o->type, Role::Plain, false);
    }
    return o->ext;
}

bool hasDeclarations(const QmlObjectNode *n) {
    return !n->properties.empty() || !n->signalDecls.empty() || !n->functions.empty() || !n->enums.empty();
}

struct PendingAlias {
    Obj *obj;
    QmlPropertyDecl *decl;
};

void declareObject(Obj *o, std::vector<PendingAlias> &aliases) {
    QmlObjectNode *n = o->node;
    const Role role = o->type->effectiveRole();
    if (role == Role::Connections) {
        return;
    }
    if (!hasDeclarations(n))
        return;
    TypeInfo *info = declInfo(o);
    for (QmlEnumDecl *e : n->enums) {
        for (int i = 0; i < e->keys.size(); ++i)
            info->enums[str(e->keys.at(i))] = std::to_string(e->values.at(i));
    }
    for (QmlPropertyDecl *p : n->properties) {
        if (p->alias) {
            aliases.push_back({o, p});
            continue;
        }
        const std::string type = str(p->type);
        if (type.compare(0, 5, "list<") == 0)
            fail(p->line, "list properties are not supported");
        PropInfo pi;
        pi.type = typeFromName(type, p->line);
        pi.cpp = str(p->name);
        pi.readonly = false;
        info->props[pi.cpp] = pi;
    }
    for (QmlSignalDecl *s : n->signalDecls) {
        SignalInfo si;
        si.cpp = str(s->name);
        for (int i = 0; i < s->parameterNames.size(); ++i) {
            const std::string t = i < s->parameterTypes.size() ? str(s->parameterTypes.at(i)) : std::string();
            if (t.empty())
                fail(s->line, "signal parameters need a type, as in signal " + si.cpp + "(int value)");
            si.params.push_back({str(s->parameterNames.at(i)), typeFromName(t, s->line)});
        }
        info->sigs[si.cpp] = si;
    }
    for (FunctionNode *f : n->functions) {
        MethodInfo m;
        const std::string name = str(f->name);
        m.cpp = o->isRoot ? name : "q_f_" + o->member + "_" + name;
        m.function = f;
        m.scope = o;
        m.owner = o->cls;
        for (const FunctionNode::Param &p : f->params) {
            if (p.rest || p.defaultValue)
                fail(f->line, "rest and default parameters are not supported");
            if (p.type.isEmpty())
                fail(f->line, "function parameters need a type, as in function " + name + "(" + str(p.name) + ": int)");
            m.params.push_back({str(p.name), typeFromName(str(p.type), f->line)});
        }
        if (!f->returnType.isEmpty()) {
            m.ret = typeFromName(str(f->returnType), f->line, true);
        } else {
            m.retKnown = false;
        }
        info->methods[name] = m;
    }
}

void resolveAlias(const PendingAlias &a) {
    Obj *o = a.obj;
    if (!o->isRoot)
        fail(a.decl->line, "property aliases are only supported on the root object");
    Ctx ctx;
    ctx.cls = o->cls;
    ctx.scope = o;
    Node *target = a.decl->value ? a.decl->value->expression : nullptr;
    if (!target)
        fail(a.decl->line, "an alias needs a target");
    Ex e = expr(target, ctx);
    const std::string name = str(a.decl->name);
    PropInfo p;
    p.cpp = name;
    if (e.kind == EK::Prop && !e.plain) {
        p.type = e.t;
        p.readonly = e.readonly;
        o->cls->aliases.push_back("Qul::Property<" + cppOf(e.t) + "> &" + name + " = " + e.c + ";");
    } else if (e.kind == EK::Obj) {
        p.type = mk(K::Object, e.info);
        p.objectAlias = true;
        o->cls->aliases.push_back(e.info->decl() + " &" + name + " = " + e.c + ";");
    } else {
        fail(a.decl->line, "an alias must name a property or an object");
    }
    o->cls->info->props[name] = p;
}

// The property an animation animates, as an Ex in its class.
bool animationTarget(Obj *a, Ex &out, int depth = 0) {
    if (depth > 8)
        return false;
    Ctx ctx;
    ctx.cls = a->cls;
    ctx.scope = a->parent;
    auto propOf = [&](Obj *target, const std::string &name, int line) {
        Ex cur = objEx(target, ctx, line);
        std::stringstream ss(name);
        std::string part;
        while (std::getline(ss, part, '.')) {
            Ex next;
            if (cur.kind == EK::Obj) {
                if (!memberOfInfo(cur.c, cur.info, cur.obj, part, ctx, line, next))
                    fail(line, "'" + part + "' is not a property of " + cur.info->name);
            } else if (cur.kind == EK::Group) {
                const PropInfo *p = cur.info->prop(part);
                if (!p)
                    fail(line, "'" + part + "' is not a property of " + cur.info->name);
                next.kind = EK::Prop;
                next.c = cur.c + "." + p->cpp;
                next.t = p->type;
            } else {
                fail(line, "'" + name + "' is not a property");
            }
            cur = next;
        }
        if (cur.kind != EK::Prop || cur.plain)
            fail(line, "'" + name + "' is not a property");
        return cur;
    };
    if (a->onTarget) {
        out = propOf(a->onTarget, a->onProp, a->node->line);
        return true;
    }
    Obj *target = nullptr;
    std::string property;
    int line = a->node->line;
    for (QmlBinding *b : a->node->bindings) {
        const std::string name = str(b->name);
        if (name == "target") {
            if (!b->expression || b->expression->kind != Node::Kind::Identifier)
                fail(b->line, "an animation's target must be an id");
            Ex t = expr(b->expression, ctx);
            if (t.kind != EK::Obj)
                fail(b->line, "an animation's target must be an object");
            target = t.obj;
            line = b->line;
        } else if (name == "property" || name == "properties") {
            if (!b->expression || b->expression->kind != Node::Kind::String)
                fail(b->line, "'" + name + "' must be a string");
            property = str(b->expression->str);
            const size_t comma = property.find(',');
            if (comma != std::string::npos) {
                warn(b->line,
                     "an animation animates one property here; only '" + property.substr(0, comma) + "' is used");
                property = property.substr(0, comma);
            }
            property.erase(std::remove(property.begin(), property.end(), ' '), property.end());
        }
    }
    if (target && !property.empty()) {
        out = propOf(target, property, line);
        return true;
    }
    if (!property.empty() || target)
        fail(line, "an animation needs both a target and a property");
    if (a->parent) {
        const Role r = a->parent->type->effectiveRole();
        if (r == Role::Behavior || r == Role::AnimationGroup)
            return animationTarget(a->parent, out, depth + 1);
    }
    return false;
}

void declareAnimation(Obj *o) {
    const Role role = o->type->effectiveRole();
    if (role == Role::PropertyAnimation) {
        Ex target;
        Type t;
        if (animationTarget(o, target)) {
            t = target.t;
            o->animTarget = addrOf(target.c);
            if (target.readonly)
                fail(o->node->line, "the animated property is read-only");
        } else if (o->type->animType != K::Void) {
            t = mk(o->type->animType);
        } else {
            fail(o->node->line, "a PropertyAnimation needs a target and a property");
        }
        if (o->type->animType == K::Real && t.k != K::Real && t.k != K::Int)
            fail(o->node->line, "a NumberAnimation animates numbers, not a " + typeName(t));
        if (o->type->animType == K::Color && t.k != K::Color)
            fail(o->node->line, "a ColorAnimation animates colors, not a " + typeName(t));
        if (t.k != K::Real && t.k != K::Int && t.k != K::Color)
            fail(o->node->line, "cannot animate a " + typeName(t));
        o->animT = t;
        o->cppType = NS + "PropertyAnimationT<" + cppOf(t) + ">";
    } else if (role == Role::Behavior) {
        if (!o->onTarget)
            fail(o->node->line, "a Behavior is written as Behavior on property { ... }");
        Ex target;
        animationTarget(o, target);
        if (target.t.k != K::Real && target.t.k != K::Int && target.t.k != K::Color)
            fail(o->node->line, "cannot animate a " + typeName(target.t));
        o->animT = target.t;
        o->animTarget = addrOf(target.c);
        o->cppType = NS + "AnimationBehavior<" + cppOf(target.t) + ">";
    }
}

void declareListModel(Obj *o) {
    // The roles, from the values of the elements.
    for (QmlObjectNode *e : o->node->children) {
        if (e->typeName != QLatin1String("ListElement"))
            fail(e->line, "a ListModel holds ListElement objects");
        for (QmlBinding *b : e->bindings) {
            const std::string name = str(b->name);
            Node *v = b->expression;
            K k;
            if (!v)
                fail(b->line, "a ListElement role needs a value");
            if (v->kind == Node::Kind::Unary && v->op == Op::Minus && v->a->kind == Node::Kind::Number)
                v = v->a;
            if (v->kind == Node::Kind::Number)
                k = isInt(v->num) ? K::Int : K::Real;
            else if (v->kind == Node::Kind::String)
                k = K::String;
            else if (v->kind == Node::Kind::True || v->kind == Node::Kind::False)
                k = K::Bool;
            else
                fail(b->line, "a ListElement role must be a number, string or boolean");
            auto it = std::find_if(o->roles.begin(), o->roles.end(), [&](const auto &r) { return r.first == name; });
            if (it == o->roles.end()) {
                o->roles.push_back({name, mk(k)});
            } else if (it->second.k != k) {
                if ((it->second.k == K::Int && k == K::Real) || (it->second.k == K::Real && k == K::Int))
                    it->second = mk(K::Real);
                else
                    fail(b->line, "the role '" + name + "' has values of different types");
            }
        }
    }
    Cls *cls = o->cls;
    const std::string dataName = "Q_" + o->member + "_Data";
    const std::string modelName = "Q_" + o->member + "_Model";
    TypeInfo *data = newType(dataName, cls->qname + "::" + dataName, nullptr, Role::Struct, false);
    for (const auto &r : o->roles)
        field(data, r.first, r.second.k);
    TypeInfo *model = newType("ListModel", cls->qname + "::" + modelName, nullptr, Role::ListModel, false);
    model->modelData = data;
    method(model, "get", mk(K::Struct, data), {{"index", mk(K::Int)}});
    o->type = model;
    o->cppType = modelName;
    std::string def = "struct " + dataName + "\n{\n";
    std::string eq;
    for (const auto &r : o->roles) {
        std::string init = r.second.k == K::Int    ? " = 0"
                           : r.second.k == K::Real ? " = 0.0"
                           : r.second.k == K::Bool ? " = false"
                                                   : "";
        def += "    " + cppOf(r.second) + " " + r.first + init + ";\n";
        eq += std::string(eq.empty() ? "" : " && ") + r.first + " == other." + r.first;
    }
    def +=
        "    bool operator==(const " + dataName + " &other) const { return " + (eq.empty() ? "true" : eq) + "; }\n};";
    cls->types.push_back(def);
    cls->types.push_back("struct " + modelName + " : Qul::ListModel<" + dataName +
                         ">\n{\n    int count() const override { return " + std::to_string(o->node->children.size()) +
                         "; }\n    " + dataName + " data(int index) const override;\n};");
    std::string impl = cls->qname + "::" + dataName + " " + defName(cls) + "::" + modelName +
                       "::data(int index) const\n{\n    " + dataName + " item;\n    switch (index) {\n";
    for (size_t i = 0; i < o->node->children.size(); ++i) {
        impl += "    case " + std::to_string(i) + ":\n";
        for (QmlBinding *b : o->node->children[i]->bindings) {
            Node *v = b->expression;
            const std::string name = str(b->name);
            Type t =
                std::find_if(o->roles.begin(), o->roles.end(), [&](const auto &r) { return r.first == name; })->second;
            std::string code;
            if (v->kind == Node::Kind::String) {
                code = stringCode(str(v->str));
                noteString(str(v->str));
            } else if (v->kind == Node::Kind::True || v->kind == Node::Kind::False) {
                code = v->kind == Node::Kind::True ? "true" : "false";
            } else {
                const bool neg = v->kind == Node::Kind::Unary;
                const double num = neg ? -v->a->num : v->num;
                code = t.k == K::Int ? std::to_string(static_cast<long long>(num)) : realCode(num);
            }
            impl += "        item." + name + " = " + code + ";\n";
        }
        impl += "        break;\n";
    }
    impl += "    default:\n        break;\n    }\n    return item;\n}";
    cls->defs.push_back(impl);
}

void declareRepeater(Obj *o) {
    Cls *cls = o->cls;
    o->repeaterType = "Q_Repeater" + std::to_string(++cls->counter);
    o->cppType = o->repeaterType;
    for (QmlBinding *b : o->node->bindings) {
        if (str(b->name) != "model")
            continue;
        Ctx ctx;
        ctx.cls = cls;
        ctx.scope = o;
        Ex m;
        if (b->expression) {
            m = expr(b->expression, ctx);
        } else if (b->object) {
            for (auto &v : o->valueObjs) {
                if (v.first == "model")
                    m = objEx(v.second, ctx, b->line);
            }
        }
        if (m.kind == EK::Obj || m.kind == EK::TypeRef) {
            const TypeInfo *info = m.kind == EK::Obj ? m.info : m.info;
            if (info->effectiveRole() == Role::ListModel) {
                const TypeInfo *t = info;
                while (t && !t->modelData)
                    t = t->base;
                o->listModel = true;
                o->modelData = t ? t->modelData : nullptr;
            }
        }
    }
    if (o->delegate)
        o->delegate->modelData = o->modelData;
}

void declareClass(Cls *cls) {
    std::vector<PendingAlias> aliases;
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        const Role role = o->type->effectiveRole();
        // A model of an interface header is a C++ class that has its items, unlike the ListModel of QML.
        if (role == Role::ListModel && o->type->header.empty()) {
            declareListModel(o);
            continue;
        }
        declareObject(o, aliases);
    }
    for (const PendingAlias &a : aliases)
        resolveAlias(a);
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        const Role role = o->type->effectiveRole();
        if (role == Role::PropertyAnimation || role == Role::Behavior)
            declareAnimation(o);
        else if (role == Role::Repeater)
            declareRepeater(o);
        if (o->cppType.empty() && !o->isRoot && !o->noMember)
            o->cppType = o->ext ? o->ext->cpp : o->type->decl();
    }
    for (auto &n : cls->nested)
        declareClass(n.get());
}

// Bindings and handlers.

Ctx ctxFor(Obj *o) {
    Ctx ctx;
    ctx.cls = o->cls;
    ctx.scope = o;
    return ctx;
}

std::string lambdaFor(Type t, const std::string &code) {
    return "[this]() -> " + cppOf(t) + " { return " + code + "; }";
}

std::string indentLines(const std::vector<std::string> &lines) {
    std::string out;
    for (const std::string &l : lines)
        out += l + "\n";
    return out;
}

// Emits a binding of target, a property, to the QML binding b.
void emitBinding(Obj *scope, const Ex &target, QmlBinding *b, std::vector<std::string> &into) {
    if (target.kind != EK::Prop)
        fail(b->line, "'" + str(b->name) + "' is not a property");
    if (target.readonly)
        fail(b->line, "'" + str(b->name) + "' is read-only");
    Ctx ctx = ctxFor(scope);
    if (b->block) {
        ctx.ret = target.t;
        std::vector<std::string> lines = body(b->block, nullptr, ctx, 1);
        into.push_back(target.c + ".setBinding([this]() -> " + cppOf(target.t) + " {\n" + indentLines(lines) + "});");
        return;
    }
    if (!b->expression)
        fail(b->line, "'" + str(b->name) + "' needs a value");
    Ex v = rv(expr(b->expression, ctx), ctx, b->line);
    const std::string code = conv(v, target.t, b->line);
    if (target.plain) {
        into.push_back(target.c + " = " + code + ";");
        return;
    }
    if (!ctx.reads)
        into.push_back(target.c + ".setValue(" + code + ");");
    else
        into.push_back(target.c + ".setBinding(" + lambdaFor(target.t, code) + ");");
}

// Finds the property name, which may be dotted, on obj.
Ex propertyPath(Obj *o, const std::string &name, int line, Ctx &ctx) {
    Ex cur = objEx(o, ctx, line);
    std::stringstream ss(name);
    std::string part;
    bool first = true;
    while (std::getline(ss, part, '.')) {
        Ex next;
        if (cur.kind == EK::Obj) {
            if (!memberOfInfo(cur.c, cur.info, cur.obj, part, ctx, line, next)) {
                // PropertyChanges { box.color: "red" } names the object first.
                auto id = ctx.cls->ids.find(part);
                if (first && id != ctx.cls->ids.end()) {
                    next = objEx(id->second, ctx, line);
                } else {
                    fail(line, "'" + part + "' is not a property of " + cur.info->name);
                }
            }
        } else if (cur.kind == EK::Group) {
            const PropInfo *p = cur.info->prop(part);
            if (!p)
                fail(line, "'" + part + "' is not a property of " + cur.info->name);
            next.kind = EK::Prop;
            next.c = cur.c + "." + p->cpp;
            next.t = p->type;
            next.readonly = p->readonly;
        } else {
            fail(line, "'" + name + "' is not a property");
        }
        cur = next;
        first = false;
    }
    return cur;
}

struct Handler {
    std::vector<ParamInfo> params;
    std::vector<std::string> lines;
};

// The body of a handler: an expression, a block, or a function written as the value.
Handler compileHandler(Obj *scope, QmlBinding *b, FunctionNode *fn, const std::vector<ParamInfo> &sigParams, int line) {
    Handler h;
    Ctx ctx = ctxFor(scope);
    ctx.ret = mk(K::Void);
    ctx.locals.emplace_back();
    Node *bodyNode = nullptr;
    Node *exprBody = nullptr;
    if (!fn && b && b->expression && b->expression->kind == Node::Kind::Function)
        fn = b->expression->func;
    if (fn) {
        if (fn->params.size() > sigParams.size())
            fail(line, "the handler takes more parameters than the signal has");
        for (size_t i = 0; i < fn->params.size(); ++i) {
            ParamInfo p = sigParams[i];
            p.name = str(fn->params[i].name);
            h.params.push_back(p);
        }
        for (size_t i = fn->params.size(); i < sigParams.size(); ++i)
            h.params.push_back({"q_unused" + std::to_string(i), sigParams[i].type});
        bodyNode = fn->body;
        exprBody = fn->exprBody;
    } else {
        h.params = sigParams;
        if (b->block)
            bodyNode = b->block;
        else
            exprBody = b->expression;
    }
    for (const ParamInfo &p : h.params)
        ctx.locals.back()[p.name] = Local{localName(p.name), p.type, false};
    for (const ParamInfo &p : h.params)
        h.lines.push_back("    static_cast<void>(" + localName(p.name) + ");");
    std::vector<std::string> lines = body(bodyNode, exprBody, ctx, 1);
    h.lines.insert(h.lines.end(), lines.begin(), lines.end());
    return h;
}

std::string connectCode(const std::string &signal, const Handler &h) {
    return signal + ".connect([this](" + paramList(h.params) + ") {\n" + indentLines(h.lines) + "});";
}

std::string lowerFirst(std::string s) {
    if (!s.empty())
        s[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[0])));
    return s;
}

// A handler, onClicked or onWidthChanged, on the object whose lvalue is lv.
void emitHandler(Cls *cls, Obj *scope, const std::string &lv, const TypeInfo *info, const std::string &handlerName,
                 QmlBinding *b, FunctionNode *fn, int line) {
    const std::string sigName = lowerFirst(handlerName.substr(2));
    if (const SignalInfo *s = info->sig(sigName)) {
        Handler h = compileHandler(scope, b, fn, s->params, line);
        cls->ctor.push_back(connectCode(memberOf(lv, s->cpp), h));
        return;
    }
    const std::string suffix = "Changed";
    if (sigName.size() > suffix.size() && sigName.compare(sigName.size() - suffix.size(), suffix.size(), suffix) == 0) {
        const std::string propName = sigName.substr(0, sigName.size() - suffix.size());
        if (const PropInfo *p = info->prop(propName)) {
            if (p->group || p->plain || p->objectAlias)
                fail(line, "'" + handlerName + "' is not supported");
            Handler h = compileHandler(scope, b, fn, {}, line);
            const std::string member = "q_changed" + std::to_string(++cls->counter);
            cls->late.push_back("Qul::Private::ChangeHandler<std::function<void()>> " + member + "{[this]() {\n" +
                                indentLines(h.lines) + "}};");
            // Observed after the initial values are set, which in QML emit no change signal.
            cls->observes.push_back(member + ".observe(" + memberOf(lv, p->cpp) + ");");
            return;
        }
    }
    fail(line, info->name + " has no signal '" + sigName + "'");
}

bool isHandlerName(const std::string &n) {
    return n.size() > 2 && n[0] == 'o' && n[1] == 'n' && std::isupper(static_cast<unsigned char>(n[2]));
}

std::string anchorEdge(const Ex &target, bool isParent, const std::string &line) {
    // A position on the target's edge, in the coordinates of the anchored item's parent.
    auto get = [&](const char *p) { return memberOf(target.c, std::string(p) + ".value()"); };
    if (line == "left")
        return isParent ? "0.0" : get("x");
    if (line == "top")
        return isParent ? "0.0" : get("y");
    if (line == "right")
        return isParent ? get("width") : "(" + get("x") + " + " + get("width") + ")";
    if (line == "bottom")
        return isParent ? get("height") : "(" + get("y") + " + " + get("height") + ")";
    if (line == "horizontalCenter")
        return isParent ? "(" + get("width") + " / 2)" : "(" + get("x") + " + " + get("width") + " / 2)";
    if (line == "verticalCenter")
        return isParent ? "(" + get("height") + " / 2)" : "(" + get("y") + " + " + get("height") + " / 2)";
    return "";
}

void emitAnchors(Cls *cls, Obj *o, const std::map<std::string, QmlBinding *> &anchors) {
    Ctx ctx = ctxFor(o);
    const std::string lv = lvIn(o, cls, o->node->line);
    std::map<std::string, std::string> edges; // left, right, ... -> code
    std::map<std::string, std::string> margins;
    auto targetOf = [&](Node *n, int line, bool &isParent) {
        Ex t = expr(n, ctx);
        if (t.kind == EK::Obj) {
            isParent = o->parent == t.obj || (o->isRoot && false);
            return t;
        }
        Ex v = rv(t, ctx, line);
        if (v.t.k == K::Object && v.t.info->isA(g_item)) {
            Ex e;
            e.kind = EK::Obj;
            e.c = derefPtr(v.c);
            e.info = v.t.info;
            isParent = v.c.find("parentItem()") != std::string::npos;
            return e;
        }
        fail(line, "an anchor needs an item");
    };
    for (const auto &a : anchors) {
        const std::string &name = a.first;
        QmlBinding *b = a.second;
        if (!b->expression)
            fail(b->line, "anchors." + name + " needs a value");
        if (name == "fill" || name == "centerIn") {
            bool isParent = false;
            Ex t = targetOf(b->expression, b->line, isParent);
            if (name == "fill") {
                for (const char *e : {"left", "right", "top", "bottom"})
                    edges[e] = anchorEdge(t, isParent, e);
            } else {
                edges["horizontalCenter"] = anchorEdge(t, isParent, "horizontalCenter");
                edges["verticalCenter"] = anchorEdge(t, isParent, "verticalCenter");
            }
        } else if (name == "left" || name == "right" || name == "top" || name == "bottom" ||
                   name == "horizontalCenter" || name == "verticalCenter") {
            Node *n = b->expression;
            if (n->kind != Node::Kind::Member)
                fail(b->line, "anchors." + name + " needs an anchor line, such as parent.left");
            bool isParent = false;
            Ex t = targetOf(n->a, b->line, isParent);
            const std::string edge = anchorEdge(t, isParent, str(n->str));
            if (edge.empty())
                fail(b->line, "'" + str(n->str) + "' is not an anchor line");
            edges[name] = edge;
        } else if (name == "margins" || name == "leftMargin" || name == "rightMargin" || name == "topMargin" ||
                   name == "bottomMargin" || name == "horizontalCenterOffset" || name == "verticalCenterOffset") {
            Ex v = rv(expr(b->expression, ctx), ctx, b->line);
            margins[name] = conv(v, mk(K::Real), b->line);
        } else {
            fail(b->line, "anchors." + name + " is not supported");
        }
    }
    auto margin = [&](const std::string &side) -> std::string {
        auto it = margins.find(side + "Margin");
        if (it != margins.end())
            return it->second;
        it = margins.find("margins");
        return it != margins.end() ? it->second : "0.0";
    };
    auto offset = [&](const std::string &n) -> std::string {
        auto it = margins.find(n);
        return it != margins.end() ? it->second : "0.0";
    };
    auto bind = [&](const std::string &p, const std::string &code) {
        cls->ctor.push_back(memberOf(lv, p) + ".setBinding([this]() -> qreal { return " + code + "; });");
    };
    auto axis = [&](const char *lo, const char *hi, const char *center, const char *pos, const char *size,
                    const char *offsetName) {
        const bool hasLo = edges.count(lo), hasHi = edges.count(hi), hasCenter = edges.count(center);
        const std::string sizeNow = memberOf(lv, std::string(size) + ".value()");
        if (hasLo && hasHi) {
            const std::string start = "(" + edges[lo] + " + " + margin(lo) + ")";
            bind(pos, start);
            bind(size, "(" + edges[hi] + " - " + margin(hi) + ") - " + start);
        } else if (hasLo) {
            bind(pos, edges[lo] + " + " + margin(lo));
        } else if (hasHi) {
            bind(pos, edges[hi] + " - " + margin(hi) + " - " + sizeNow);
        } else if (hasCenter) {
            bind(pos, edges[center] + " + " + offset(offsetName) + " - " + sizeNow + " / 2");
        }
    };
    axis("left", "right", "horizontalCenter", "x", "width", "horizontalCenterOffset");
    axis("top", "bottom", "verticalCenter", "y", "height", "verticalCenterOffset");
}

void compileStates(Cls *cls, Obj *owner) {
    const std::string group = "q_states" + std::to_string(++cls->counter);
    const std::string ownerLv = lvIn(owner, cls, owner->node->line);
    std::vector<std::pair<std::string, Node *>> whens;
    std::vector<std::string> setup;
    for (Obj *s : owner->states) {
        const std::string state = "q_state" + std::to_string(++cls->counter);
        cls->late.push_back(NS + "State " + state + ";");
        std::string stateName;
        for (QmlBinding *b : s->node->bindings) {
            const std::string name = str(b->name);
            if (name == "name") {
                if (!b->expression || b->expression->kind != Node::Kind::String)
                    fail(b->line, "a state's name must be a string");
                stateName = str(b->expression->str);
            } else if (name == "when") {
                whens.push_back({stateName, b->expression});
            } else if (name == "extend") {
                fail(b->line, "extend is not supported");
            } else {
                fail(b->line, "a State has no property '" + name + "'");
            }
        }
        for (auto &w : whens) {
            if (w.first.empty())
                w.first = stateName;
        }
        setup.push_back(state + ".name = " + cString(stateName) + ";");
        for (Obj *pc : s->children) {
            if (pc->type->effectiveRole() != Role::PropertyChanges)
                fail(pc->node->line, "a State holds PropertyChanges objects");
            Ctx ctx = ctxFor(owner);
            Obj *target = nullptr;
            for (QmlBinding *b : pc->node->bindings) {
                if (str(b->name) == "target") {
                    Ex t = b->expression ? expr(b->expression, ctx) : Ex();
                    if (t.kind != EK::Obj)
                        fail(b->line, "target must be an id");
                    target = t.obj;
                }
            }
            for (QmlBinding *b : pc->node->bindings) {
                const std::string name = str(b->name);
                if (name == "target" || name == "explicit" || name == "restoreEntryValues")
                    continue;
                Ex p;
                if (target) {
                    p = propertyPath(target, name, b->line, ctx);
                } else {
                    const size_t dot = name.find('.');
                    auto id = dot == std::string::npos ? cls->ids.end() : cls->ids.find(name.substr(0, dot));
                    if (id == cls->ids.end())
                        fail(b->line, "PropertyChanges needs a target");
                    p = propertyPath(id->second, name.substr(dot + 1), b->line, ctx);
                }
                if (p.kind != EK::Prop || p.plain)
                    fail(b->line, "'" + name + "' is not a property");
                if (!b->expression)
                    fail(b->line, "'" + name + "' needs a value");
                Ctx vctx = ctxFor(owner);
                Ex v = rv(expr(b->expression, vctx), vctx, b->line);
                const std::string code = conv(v, p.t, b->line);
                const std::string change = "q_change" + std::to_string(++cls->counter);
                const std::string type = NS + "PropertyChange<" + cppOf(p.t) + ">";
                if (!vctx.reads)
                    cls->late.push_back(type + " " + change + "{" + addrOf(p.c) + ", " + code + "};");
                else
                    cls->late.push_back(type + " " + change + "{" + addrOf(p.c) + ", std::function<" + cppOf(p.t) +
                                        "()>(" + lambdaFor(p.t, code) + ")};");
                setup.push_back(state + ".changes.push_back(&" + change + ");");
            }
        }
        setup.push_back(group + ".addState(&" + state + ");");
    }
    cls->late.push_back(NS + "StateGroup " + group + "{" + addrOf(memberOf(ownerLv, "state")) + "};");
    cls->ctor.insert(cls->ctor.end(), setup.begin(), setup.end());
    if (!whens.empty()) {
        Ctx ctx = ctxFor(owner);
        std::string code = "[this]() -> std::string {\n";
        for (const auto &w : whens) {
            Ex c = rv(expr(w.second, ctx), ctx, w.second->line);
            code += "    if (" + conv(c, mk(K::Bool), w.second->line) + ")\n        return " + cString(w.first) + ";\n";
        }
        code += "    return std::string();\n}";
        cls->ctor.push_back(memberOf(ownerLv, "state") + ".setBinding(" + code + ");");
    }
    cls->after.push_back(group + ".start();");
}

void compileObject(Cls *cls, Obj *o) {
    const int line = o->node->line;
    const Role role = o->type->effectiveRole();
    const TypeInfo *info = infoOf(o);
    if (o->noMember && role != Role::Connections)
        return;
    if (role == Role::ListModel && o->type->header.empty())
        return;
    Ctx ctx = ctxFor(o);
    const std::string lv = role == Role::Connections ? std::string() : lvIn(o, cls, line);
    // The item tree.
    if (!o->isRoot && info->isA(g_item) && o->parent && infoOf(o->parent)->isA(g_item) && !o->onTarget) {
        bool isChild =
            std::find(o->parent->children.begin(), o->parent->children.end(), o) != o->parent->children.end();
        if (isChild)
            cls->ctor.push_back(memberOf(lv, "setParentItem(" + addrOf(lvIn(o->parent, cls, line)) + ");"));
    }
    if (role == Role::Repeater)
        cls->ctor.push_back(memberOf(lv, "q_outer = this;"));
    if (role == Role::Connections) {
        Ex target;
        bool hasTarget = false;
        for (QmlBinding *b : o->node->bindings) {
            if (str(b->name) == "target") {
                target = expr(b->expression, ctx);
                hasTarget = true;
            }
        }
        if (!hasTarget) {
            if (!o->parent)
                fail(line, "Connections needs a target");
            target = objEx(o->parent, ctx, line);
        }
        std::string tlv;
        const TypeInfo *tinfo = nullptr;
        if (target.kind == EK::Obj) {
            tlv = target.c;
            tinfo = target.info;
        } else if (target.kind == EK::TypeRef && target.info->singleton) {
            tlv = target.info->cpp + "::instance()";
            tinfo = target.info;
        } else {
            Ex v = rv(target, ctx, line);
            if (v.t.k != K::Object)
                fail(line, "the target of Connections must be an object");
            tlv = derefPtr(v.c);
            tinfo = v.t.info;
            warn(line, "the target of Connections is read once, when the object is created");
        }
        for (QmlBinding *b : o->node->bindings) {
            const std::string name = str(b->name);
            if (name == "target" || name == "enabled" || name == "ignoreUnknownSignals")
                continue;
            if (!isHandlerName(name))
                fail(b->line, "Connections has no property '" + name + "'");
            emitHandler(cls, o->parent ? o->parent : cls->root, tlv, tinfo, name, b, nullptr, b->line);
        }
        for (FunctionNode *f : o->node->functions) {
            const std::string name = str(f->name);
            if (!isHandlerName(name))
                fail(f->line, "functions in Connections must be handlers, such as onClicked");
            emitHandler(cls, o->parent ? o->parent : cls->root, tlv, tinfo, name, nullptr, f, f->line);
        }
        return;
    }
    std::map<std::string, QmlBinding *> anchors;
    bool hasRunning = false;
    for (QmlBinding *b : o->node->bindings) {
        const std::string name = str(b->name);
        if (b->onAssignment || name == "states" || name == "transitions" || name == "delegate")
            continue;
        if (name.compare(0, 8, "anchors.") == 0) {
            anchors[name.substr(8)] = b;
            continue;
        }
        if (name == "Component.onCompleted") {
            Handler h = compileHandler(o, b, nullptr, {}, b->line);
            cls->completed.push_back("{\n" + indentLines(h.lines) + "}");
            continue;
        }
        if (name == "Component.onDestruction") {
            warn(b->line, "Component.onDestruction is not supported and is ignored");
            continue;
        }
        const size_t dot = name.find('.');
        if (dot != std::string::npos && std::isupper(static_cast<unsigned char>(name[0]))) {
            warn(b->line, "attached properties such as '" + name + "' are not supported and are ignored");
            continue;
        }
        if (isHandlerName(name) && dot == std::string::npos) {
            emitHandler(cls, o, lv, info, name, b, nullptr, b->line);
            continue;
        }
        if (role == Role::Repeater && name == "model") {
            bool list = false;
            for (auto &v : o->valueObjs) {
                if (v.first == "model") {
                    cls->ctor.push_back(memberOf(lv, "setListModel(" + addrOf(lvIn(v.second, cls, b->line)) + ");"));
                    list = true;
                }
            }
            if (list)
                continue;
            Ex m = expr(b->expression, ctx);
            if (o->listModel) {
                Ex v = rv(m, ctx, b->line);
                cls->ctor.push_back(memberOf(lv, "setListModel(" + v.c + ");"));
                continue;
            }
            Ex target;
            target.kind = EK::Prop;
            target.c = memberOf(lv, "model");
            target.t = mk(K::Int);
            emitBinding(o, target, b, cls->ctor);
            continue;
        }
        if (role == Role::PropertyAnimation && (name == "target" || name == "property" || name == "properties"))
            continue;
        if (role == Role::PropertyAnimation && (name == "from" || name == "to")) {
            Ctx vctx = ctxFor(o);
            Ex v = rv(expr(b->expression, vctx), vctx, b->line);
            const std::string code = conv(v, o->animT, b->line);
            const std::string flag = name == "from" ? "hasFrom" : "hasTo";
            if (!vctx.reads) {
                cls->ctor.push_back(memberOf(lv, std::string(name == "from" ? "setFrom(" : "setTo(") + code + ");"));
            } else {
                cls->ctor.push_back(memberOf(lv, name) + ".setBinding(" + lambdaFor(o->animT, code) + ");");
                cls->ctor.push_back(memberOf(lv, flag) + " = true;");
            }
            continue;
        }
        if (role == Role::Behavior && name == "enabled") {
            Ex target;
            target.kind = EK::Prop;
            target.c = memberOf(lv, "enabledProperty");
            target.t = mk(K::Bool);
            emitBinding(o, target, b, cls->ctor);
            continue;
        }
        if (role == Role::ScriptAction && name == "script") {
            Handler h = compileHandler(o, b, nullptr, {}, b->line);
            cls->ctor.push_back(connectCode(memberOf(lv, "script"), h));
            continue;
        }
        if (name == "running")
            hasRunning = true;
        bool isValueObj = false;
        for (auto &v : o->valueObjs) {
            if (v.first == name) {
                Ex target = propertyPath(o, name, b->line, ctx);
                if (target.kind != EK::Prop || target.t.k != K::Object)
                    fail(b->line, "'" + name + "' does not take an object");
                Ex val = rv(objEx(v.second, ctx, b->line), ctx, b->line);
                cls->ctor.push_back(target.c + ".setValue(" + conv(val, target.t, b->line) + ");");
                isValueObj = true;
            }
        }
        if (isValueObj)
            continue;
        if (!b->expression && !b->block)
            fail(b->line, "'" + name + "' cannot take this value");
        Ex target = propertyPath(o, name, b->line, ctx);
        emitBinding(o, target, b, cls->ctor);
    }
    // Initial values of the properties the object declares.
    for (QmlPropertyDecl *p : o->node->properties) {
        if (p->alias || !p->value)
            continue;
        if (p->value->object) {
            Ex target = propertyPath(o, str(p->name), p->line, ctx);
            for (auto &v : o->valueObjs) {
                if (v.first == str(p->name)) {
                    Ex val = rv(objEx(v.second, ctx, p->line), ctx, p->line);
                    cls->ctor.push_back(target.c + ".setValue(" + conv(val, target.t, p->line) + ");");
                }
            }
            continue;
        }
        Ex target = propertyPath(o, str(p->name), p->line, ctx);
        target.readonly = false;
        emitBinding(o, target, p->value, cls->ctor);
    }
    if (!anchors.empty())
        emitAnchors(cls, o, anchors);
    // Animations.
    if (role == Role::PropertyAnimation && !o->animTarget.empty())
        cls->ctor.push_back(memberOf(lv, "target = " + o->animTarget + ";"));
    if (role == Role::AnimationGroup) {
        for (Obj *c : o->children) {
            if (!infoOf(c)->isA(g_types.at("Animation")))
                fail(c->node->line, "an animation group holds animations");
            cls->ctor.push_back(memberOf(lv, "addAnimation(" + addrOf(lvIn(c, cls, line)) + ");"));
        }
    }
    if (role == Role::Behavior) {
        if (o->children.size() != 1)
            fail(line, "a Behavior holds one animation");
        Obj *anim = o->children[0];
        if (anim->type->effectiveRole() != Role::PropertyAnimation || !same(anim->animT, o->animT))
            fail(line, "a Behavior holds a property animation of the property's type");
        cls->after.push_back(memberOf(lv, "attach(" + o->animTarget + ", " + addrOf(lvIn(anim, cls, line)) + ");"));
    }
    if (o->onTarget && infoOf(o)->isA(g_types.at("Animation")) && !hasRunning)
        cls->after.push_back(memberOf(lv, "running.setValue(true);"));
    if (!o->states.empty())
        compileStates(cls, o);
}

void compileFunctions(Cls *cls) {
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        for (FunctionNode *f : o->node->functions) {
            if (o->type->effectiveRole() == Role::Connections)
                continue;
            MethodInfo *m = infoOf(o)->method(str(f->name));
            ensureTyped(m, f->line);
            Ctx ctx;
            ctx.cls = cls;
            ctx.scope = o;
            ctx.ret = m->ret;
            ctx.locals.emplace_back();
            for (const ParamInfo &p : m->params)
                ctx.locals.back()[p.name] = Local{localName(p.name), p.type, false};
            std::vector<std::string> lines = body(f->body, f->exprBody, ctx, 1);
            cls->methodDecls.push_back(cppOf(m->ret) + " " + m->cpp + "(" + paramList(m->params) + ");");
            cls->defs.push_back(cppOf(m->ret) + " " + defName(cls) + "::" + m->cpp + "(" + paramList(m->params) +
                                ")\n{\n" + indentLines(lines) + "}");
        }
    }
}

void compileClass(Cls *cls) {
    for (auto &owned : cls->objs)
        compileObject(cls, owned.get());
    compileFunctions(cls);
    for (auto &n : cls->nested)
        compileClass(n.get());
}

// Writing the classes.

void indentInto(std::string &out, const std::string &text, int indent) {
    std::stringstream ss(text);
    std::string line;
    const std::string pad(size_t(indent) * 4, ' ');
    while (std::getline(ss, line))
        out += (line.empty() ? std::string() : pad + line) + "\n";
}

void declareMembers(Cls *cls, std::string &out) {
    // Nested types first: the objects' own types, models, repeaters and delegates.
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        if (!o->ext || o->isRoot)
            continue;
        std::string def = "struct Q_Type_" + o->member + " : " + o->type->cpp + "\n{\n";
        for (const auto &p : o->ext->props)
            def += "    Qul::Property<" + cppOf(p.second.type) + "> " + p.second.cpp + ";\n";
        for (const auto &s : o->ext->sigs) {
            std::vector<std::string> ps;
            for (const ParamInfo &p : s.second.params)
                ps.push_back(cppOf(p.type) + " " + p.name);
            def += "    Qul::Signal<void(" + args(ps) + ")> " + s.second.cpp + ";\n";
        }
        def += "};";
        cls->types.push_back(def);
    }
    for (auto &n : cls->nested)
        cls->types.push_back("struct " + n->name + ";");
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        if (o->type->effectiveRole() != Role::Repeater)
            continue;
        if (!o->delegate)
            fail(o->node->line, "the Repeater has no delegate");
        std::string def = "struct " + o->repeaterType + " : " + NS + "Repeater\n{\n    " + cls->info->decl() +
                          " *q_outer = nullptr;\n    " + NS + "Item *createDelegate(int index) override;\n";
        const std::string dname = o->delegate->qname;
        std::string dataArg;
        if (o->listModel && o->modelData) {
            def += "    void updateDelegate(" + NS + "Item *item, int index) override;\n";
            dataArg = ", static_cast<const Qul::ListModel<" + o->modelData->cpp + "> *>(listModel())->data(index)";
            cls->defs.push_back("void " + defName(cls) + "::" + o->repeaterType + "::updateDelegate(" + NS +
                                "Item *item, int index)\n{\n    static_cast< " + dname +
                                " *>(item)->q_model.setValue(static_cast<const Qul::ListModel<" + o->modelData->cpp +
                                "> *>(listModel())->data(index));\n}");
        } else if (o->listModel) {
            fail(o->node->line, "the model's item type is not known");
        }
        def += "};";
        cls->types.push_back(def);
        cls->defs.push_back(NS + "Item *" + defName(cls) + "::" + o->repeaterType +
                            "::createDelegate(int index)\n{\n    return new " + dname + "(q_outer, index" + dataArg +
                            ");\n}");
    }
    for (const std::string &t : cls->types)
        indentInto(out, t, 1), out += "\n";
    // The root's own declarations.
    for (const auto &p : cls->info->props) {
        if (p.second.objectAlias || cls->info->base->prop(p.first))
            continue;
        bool isAlias = false;
        for (const std::string &a : cls->aliases) {
            if (a.find(" &" + p.first + " = ") != std::string::npos)
                isAlias = true;
        }
        if (!isAlias)
            out += "    Qul::Property<" + cppOf(p.second.type) + "> " + p.second.cpp + ";\n";
    }
    for (const auto &s : cls->info->sigs) {
        std::vector<std::string> ps;
        for (const ParamInfo &p : s.second.params)
            ps.push_back(cppOf(p.type) + " " + p.name);
        out += "    Qul::Signal<void(" + args(ps) + ")> " + s.second.cpp + ";\n";
    }
    if (cls->isDelegate) {
        out += "    " + cls->outer->info->decl() + " *q_outer;\n";
        out += "    Qul::Property<int> q_index;\n";
        if (cls->modelData)
            out += "    Qul::Property<" + cls->modelData->cpp + "> q_model;\n";
    }
    out += "\n";
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        if (o->isRoot || o->noMember)
            continue;
        out += "    " + o->cppType + " " + o->member + ";\n";
    }
    if (!cls->late.empty() || !cls->aliases.empty())
        out += "\n";
    for (const std::string &l : cls->late)
        indentInto(out, l, 1);
    for (const std::string &a : cls->aliases)
        indentInto(out, a, 1);
    if (!cls->methodDecls.empty())
        out += "\n";
    for (const std::string &m : cls->methodDecls)
        out += "    " + m + "\n";
}

std::string ctorBody(Cls *cls) {
    std::string out;
    out += "{\n";
    if (!cls->ctor.empty()) {
        out += "    {\n        Qul::Private::BatchScope q_batch;\n";
        for (const std::string &s : cls->ctor)
            indentInto(out, s, 2);
        out += "    }\n";
    }
    for (const std::string &s : cls->observes)
        indentInto(out, s, 1);
    for (const std::string &s : cls->after)
        indentInto(out, s, 1);
    for (const std::string &s : cls->completed)
        indentInto(out, s, 1);
    out += "}\n";
    return out;
}

void writeNested(Cls *cls, std::string &header, std::string &source) {
    for (auto &n : cls->nested) {
        Cls *d = n.get();
        const std::string base = d->root->type->cpp;
        header += "\nstruct " + defName(d) + " : " + base + "\n{\n";
        std::string params = cls->info->decl() + " *outer, int index";
        if (d->modelData)
            params += ", const " + d->modelData->cpp + " &data";
        header += "    " + d->name + "(" + params + ");\n\n";
        declareMembers(d, header);
        header += "};\n";
        source += "\n" + defName(d) + "::" + d->name + "(" + params + ")\n    : q_outer(outer)\n{\n";
        source += "    q_index.setValue(index);\n";
        if (d->modelData)
            source += "    q_model.setValue(data);\n";
        std::string rest = ctorBody(d);
        source += rest.substr(2);
        for (const std::string &def : d->defs)
            source += "\n" + def + "\n";
        writeNested(d, header, source);
    }
}

bool writeFile(const std::string &path, const std::string &content) {
    // Leave an unchanged file alone, so that what includes it is not rebuilt.
    std::ifstream in(path, std::ios::binary);
    if (in) {
        std::stringstream ss;
        ss << in.rdbuf();
        if (ss.str() == content)
            return true;
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::fprintf(stderr, "ntqmltocpp: cannot write %s\n", path.c_str());
        return false;
    }
    out << content;
    return bool(out);
}

std::string g_outDir = ".";
std::vector<std::string> g_interfaceHeaders;
std::vector<std::string> g_written;

void emitDoc(Doc &doc) {
    Cls *cls = doc.cls.get();
    const bool isItem = cls->root->type->isA(g_item);
    std::string header = "// Generated by ntqmltocpp from " +
                         QFileInfo(QString::fromStdString(doc.path)).fileName().toStdString() +
                         ". Do not edit.\n#pragma once\n\n#include <qul/private/generated.h>\n";
    std::set<std::string> includes;
    for (auto &owned : cls->objs) {
        if (owned->type->component)
            includes.insert(owned->type->name + ".h");
        for (const TypeInfo *t = owned->type; t; t = t->base) {
            if (!t->header.empty())
                includes.insert(t->header);
            if (t->component)
                includes.insert(t->name + ".h");
        }
    }
    std::function<void(Cls *)> nestedIncludes = [&](Cls *c) {
        for (auto &n : c->nested) {
            for (auto &owned : n->objs) {
                for (const TypeInfo *t = owned->type; t; t = t->base) {
                    if (t->component)
                        includes.insert(t->name + ".h");
                }
            }
            nestedIncludes(n.get());
        }
    };
    nestedIncludes(cls);
    for (const std::string &h : g_interfaceHeaders)
        includes.insert(h);
    includes.erase(doc.name + ".h");
    if (!includes.empty())
        header += "\n";
    for (const std::string &i : includes)
        header += "#include \"" + i + "\"\n";
    header += "\nstruct " + doc.name + " : " + cls->root->type->cpp + (isItem ? ", Qul::RootItem" : "") + "\n{\n";
    header += "    " + doc.name + "();\n";
    if (isItem)
        header += "    " + NS + "Item *rootItemPointer() override { return this; }\n";
    header += "\n";
    declareMembers(cls, header);
    header += "};\n";
    std::string source = "// Generated by ntqmltocpp. Do not edit.\n#include \"" + doc.name + ".h\"\n\n";
    source += doc.name + "::" + doc.name + "()\n" + ctorBody(cls);
    for (const std::string &def : cls->defs)
        source += "\n" + def + "\n";
    writeNested(cls, header, source);
    const std::string base = g_outDir + "/" + doc.name;
    if (!writeFile(base + ".h", header) || !writeFile(base + ".cpp", source))
        throw CompileError{doc.path, 0, "cannot write the output"};
    g_written.push_back(doc.name + ".cpp");
}

void processDoc(Doc &doc) {
    if (doc.state == 2)
        return;
    doc.state = 1;
    g_file = doc.path;
    QFile file(QString::fromStdString(doc.path));
    if (!file.open(QIODevice::ReadOnly))
        throw CompileError{doc.path, 0, "cannot read the file"};
    const QString source = QString::fromUtf8(file.readAll());
    ParseError error;
    doc.program = Parser::parseQml(source, QString::fromStdString(doc.path), &error);
    if (!doc.program)
        throw CompileError{doc.path, error.line, str(error.message)};
    auto cls = std::make_unique<Cls>();
    cls->name = doc.name;
    cls->qname = "::" + doc.name;
    cls->file = doc.path;
    cls->dir = QFileInfo(QString::fromStdString(doc.path)).absolutePath().toStdString();
    doc.cls = std::move(cls);
    Cls *c = doc.cls.get();
    build(c, doc.program->qml.root, nullptr, true);
    c->info->name = doc.name;
    c->info->component = true;
    g_file = doc.path;
    declareClass(c);
    g_types[doc.name] = c->info;
    compileClass(c);
    emitDoc(doc);
    doc.state = 2;
    g_order.push_back(&doc);
}

// C++ interface headers: the Qul::Object, Qul::Singleton and Qul::ListModel types an application gives QML.

std::string stripComments(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            while (i < s.size() && s[i] != '\n')
                ++i;
            out += '\n';
        } else if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/'))
                ++i;
            ++i;
        } else {
            out += s[i];
        }
    }
    return out;
}

bool cppType(const std::string &raw, Type &t) {
    std::string s = std::regex_replace(raw, std::regex("\\bconst\\b|&|\\s+"), "");
    if (s == "int" || s == "short" || s == "long" || s == "unsigned" || s == "unsignedint" || s == "int32_t" ||
        s == "uint32_t" || s == "int16_t" || s == "uint16_t" || s == "int8_t" || s == "uint8_t" || s == "size_t")
        t = mk(K::Int);
    else if (s == "bool")
        t = mk(K::Bool);
    else if (s == "float" || s == "double" || s == "qreal")
        t = mk(K::Real);
    else if (s == "std::string")
        t = mk(K::String);
    else if (s == "Qul::PlatformInterface::Rgba32" || s == "PlatformInterface::Rgba32" || s == "Rgba32")
        t = mk(K::Color);
    else if (s == "void")
        t = mk(K::Void);
    else if (g_types.count(s))
        t = typeFromName(s, 0);
    else
        return false;
    return true;
}

std::vector<ParamInfo> cppParams(const std::string &list) {
    std::vector<ParamInfo> out;
    std::stringstream ss(list);
    std::string part;
    int i = 0;
    while (std::getline(ss, part, ',')) {
        std::smatch m;
        if (std::regex_match(part, m, std::regex("\\s*(.*?)\\s*(\\b\\w+)?\\s*")) && !m[1].str().empty()) {
            std::string type = m[1].str();
            std::string name = m[2].str();
            Type t;
            if (!cppType(type, t)) {
                // The last word may be part of the type: void(int).
                if (!cppType(type + " " + name, t))
                    throw CompileError{g_file, 0, "unsupported parameter type '" + part + "'"};
                name.clear();
            }
            out.push_back({name.empty() ? "arg" + std::to_string(i) : name, t});
        }
        ++i;
    }
    return out;
}

void readInterface(const std::string &path) {
    std::ifstream in(path);
    if (!in)
        throw CompileError{path, 0, "cannot read the interface header"};
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = stripComments(ss.str());
    g_file = path;
    g_interfaceHeaders.push_back(QFileInfo(QString::fromStdString(path)).fileName().toStdString());
    const std::regex structRe(
        "\\b(struct|class)\\s+(\\w+)\\s*(?:final\\s*)?(?::\\s*(?:public\\s+)?([\\w:<>\\s]+?))?\\s*\\{");
    auto begin = std::sregex_iterator(text.begin(), text.end(), structRe);
    for (auto it = begin; it != std::sregex_iterator(); ++it) {
        const std::smatch &m = *it;
        const std::string name = m[2].str();
        std::string base = std::regex_replace(m[3].str(), std::regex("\\s+"), "");
        // The body, to its closing brace.
        size_t pos = size_t(m.position(0) + m.length(0));
        int depth = 1;
        size_t end = pos;
        while (end < text.size() && depth > 0) {
            if (text[end] == '{')
                ++depth;
            else if (text[end] == '}')
                --depth;
            ++end;
        }
        std::string bodyText = text.substr(pos, end - pos - 1);
        // Only the declarations at the struct's own level.
        std::string flat;
        depth = 0;
        for (char c : bodyText) {
            if (c == '{') {
                ++depth;
                if (depth == 1)
                    flat += ';';
                continue;
            }
            if (c == '}') {
                --depth;
                continue;
            }
            if (depth == 0)
                flat += c;
        }
        TypeInfo *t;
        std::smatch bm;
        if (base == "Qul::Object") {
            t = newType(name, "::" + name, g_object, Role::Plain);
        } else if (std::regex_match(base, bm, std::regex("Qul::Singleton<(\\w+)>"))) {
            t = newType(name, "::" + name, g_object, Role::Plain);
            t->singleton = true;
        } else if (std::regex_match(base, bm, std::regex("Qul::(?:StaticCount)?ListModel<(\\w+)(?:,\\d+)?>"))) {
            t = newType(name, "::" + name, nullptr, Role::ListModel);
            auto data = g_types.find(bm[1].str());
            if (data == g_types.end())
                throw CompileError{path, 0, "the item type " + bm[1].str() + " of " + name + " is not known"};
            t->modelData = data->second;
            method(t, "get", mk(K::Struct, data->second), {{"index", mk(K::Int)}});
        } else if (base.empty()) {
            t = newType(name, "::" + name, nullptr, Role::Struct);
        } else {
            continue;
        }
        t->header = g_interfaceHeaders.back();
        std::stringstream decls(flat);
        std::string decl;
        while (std::getline(decls, decl, ';')) {
            std::smatch dm;
            decl = std::regex_replace(decl, std::regex("^\\s*(public|private|protected)\\s*:"), "");
            if (std::regex_search(decl, dm, std::regex("Qul::Property<\\s*(.+?)\\s*>\\s+(\\w+)"))) {
                Type pt;
                if (cppType(dm[1].str(), pt))
                    prop(t, dm[2].str(), pt.k, false, pt.info);
            } else if (std::regex_search(decl, dm, std::regex("Qul::Signal<\\s*void\\s*\\((.*)\\)\\s*>\\s+(\\w+)"))) {
                std::string sname = dm[2].str();
                std::vector<ParamInfo> params = cppParams(dm[1].str());
                sig(t, sname, sname, params);
            } else if (std::regex_search(decl, dm, std::regex("enum\\s+(?:class\\s+)?(\\w+)\\s*$"))) {
                // Enum bodies were cut off with the braces; read them from the original text.
                const std::regex enumRe("enum\\s+(?:class\\s+)?" + dm[1].str() + "\\s*\\{([^}]*)\\}");
                std::smatch em;
                if (std::regex_search(bodyText, em, enumRe)) {
                    std::stringstream es(em[1].str());
                    std::string e;
                    int next = 0;
                    while (std::getline(es, e, ',')) {
                        std::smatch kv;
                        if (std::regex_match(e, kv, std::regex("\\s*(\\w+)\\s*(?:=\\s*(-?\\d+))?\\s*"))) {
                            if (kv[2].matched)
                                next = std::stoi(kv[2].str());
                            t->enums[kv[1].str()] = std::to_string(next++);
                        }
                    }
                }
            } else if (std::regex_search(decl, dm,
                                         std::regex("^\\s*(?:virtual\\s+|static\\s+|inline\\s+)*([\\w:<>]+(?:\\s*[*&])?"
                                                    ")\\s+(\\w+)\\s*\\(([^)]*)\\)"))) {
                Type rt;
                const std::string mname = dm[2].str();
                if (mname == name || mname.compare(0, 8, "operator") == 0 || !cppType(dm[1].str(), rt))
                    continue;
                method(t, mname, rt, cppParams(dm[3].str()));
            } else if (t->role == Role::Struct &&
                       std::regex_search(decl, dm, std::regex("^\\s*([\\w:<>]+)\\s+(\\w+)\\s*(?:=.*)?$"))) {
                Type ft;
                if (cppType(dm[1].str(), ft))
                    field(t, dm[2].str(), ft.k, ft.info);
            }
        }
    }
}

// Resources: images and fonts, baked into arrays.

struct FontKey {
    std::string family;
    int pixelSize;
    bool bold;
    bool italic;
    bool operator<(const FontKey &o) const {
        return std::tie(family, pixelSize, bold, italic) < std::tie(o.family, o.pixelSize, o.bold, o.italic);
    }
};

std::set<FontKey> g_fonts;
int g_defaultFontSize = 16;
std::string g_defaultFamily;
// Font files to bake text from, from --font-file and the project's FontFiles, and the one that --default-font-file
// names, which gives the default family when neither these nor --default-font-family do.
std::vector<std::string> g_fontFiles;
std::string g_defaultFontFile;
std::vector<std::string> g_extraImages;

bool constantOf(Node *n, double &num, std::string &s, bool &isNum) {
    if (!n)
        return false;
    if (n->kind == Node::Kind::Number) {
        num = n->num;
        isNum = true;
        return true;
    }
    if (n->kind == Node::Kind::String) {
        s = str(n->str);
        isNum = false;
        return true;
    }
    if (n->kind == Node::Kind::True || n->kind == Node::Kind::False) {
        num = n->kind == Node::Kind::True ? 1 : 0;
        isNum = true;
        return true;
    }
    return false;
}

void collectFonts(Cls *cls) {
    for (auto &owned : cls->objs) {
        Obj *o = owned.get();
        if (!o->type->isA(g_types.at("Text")))
            continue;
        FontKey key{g_defaultFamily, g_defaultFontSize, false, false};
        bool sized = false;
        for (QmlBinding *b : o->node->bindings) {
            const std::string name = str(b->name);
            double num = 0;
            std::string s;
            bool isNum = false;
            if (name.compare(0, 5, "font.") != 0)
                continue;
            if (!constantOf(b->expression, num, s, isNum)) {
                warn(b->line, "'" + name +
                                  "' is not a constant, so the font is baked at the default size; give it a "
                                  "constant value for a sharp font");
                continue;
            }
            if (name == "font.pixelSize" && isNum) {
                key.pixelSize = int(num);
                sized = true;
            } else if (name == "font.pointSize" && isNum && !sized) {
                key.pixelSize = int(std::lround(num * 96.0 / 72.0));
            } else if (name == "font.family" && !isNum) {
                key.family = s;
            } else if (name == "font.bold" && isNum) {
                key.bold = num != 0;
            } else if (name == "font.italic" && isNum) {
                key.italic = num != 0;
            }
        }
        g_fonts.insert(key);
    }
    for (auto &n : cls->nested)
        collectFonts(n.get());
}

std::string byteArray(const std::string &name, const unsigned char *data, size_t size) {
    std::string out = "const unsigned char " + name + "[] = {";
    for (size_t i = 0; i < size; ++i) {
        if (i % 24 == 0)
            out += "\n   ";
        out += " " + std::to_string(data[i]) + ",";
    }
    if (size == 0)
        out += " 0";
    out += "\n};\n";
    return out;
}

std::string findImage(const std::string &name) {
    std::string n = name;
    if (n.compare(0, 5, "qrc:/") == 0)
        n = n.substr(5);
    else if (n.compare(0, 2, "./") == 0)
        n = n.substr(2);
    if (QFileInfo(QString::fromStdString(n)).isAbsolute())
        return QFileInfo::exists(QString::fromStdString(n)) ? n : std::string();
    std::vector<std::string> dirs = g_importPaths;
    for (Doc *d : g_order)
        dirs.push_back(d->cls->dir);
    for (const std::string &dir : dirs) {
        const std::string path = dir + "/" + n;
        if (QFileInfo::exists(QString::fromStdString(path)))
            return path;
    }
    return std::string();
}

bool writeResources() {
    std::string out = "// Generated by ntqmltocpp. Do not edit.\n#include <qul/private/resources.h>\n\nnamespace {\n\n";
    std::vector<std::string> imageEntries;
    std::set<std::string> names(g_imageNames);
    for (const std::string &e : g_extraImages)
        names.insert(e);
    int index = 0;
    for (const std::string &name : names) {
        const std::string path = findImage(name);
        if (path.empty()) {
            if (std::find(g_extraImages.begin(), g_extraImages.end(), name) != g_extraImages.end())
                std::fprintf(stderr, "ntqmltocpp: warning: cannot find the image %s\n", name.c_str());
            continue;
        }
        QImage image(QString::fromStdString(path));
        if (image.isNull()) {
            std::fprintf(stderr, "ntqmltocpp: warning: cannot read the image %s\n", path.c_str());
            continue;
        }
        const bool alpha = image.hasAlphaChannel();
        image = image.convertToFormat(alpha ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
        const int w = image.width();
        const int h = image.height();
        std::vector<unsigned char> pixels(size_t(w) * size_t(h) * 4);
        for (int y = 0; y < h; ++y)
            std::copy(image.constScanLine(y), image.constScanLine(y) + size_t(w) * 4, pixels.begin() + long(y) * w * 4);
        const std::string var = "s_image" + std::to_string(index++);
        out += byteArray(var, pixels.data(), pixels.size()) + "\n";
        std::string key = name;
        if (key.compare(0, 5, "qrc:/") == 0)
            key = key.substr(5);
        else if (key.compare(0, 2, "./") == 0)
            key = key.substr(2);
        imageEntries.push_back(
            "    {" + cString(key) + ", Qul::" + (alpha ? "PixelFormat_ARGB32_Premultiplied" : "PixelFormat_RGB32") +
            ", " + std::to_string(w) + ", " + std::to_string(h) + ", " + std::to_string(w * 4) + ", " + var + "},");
    }
    if (!imageEntries.empty()) {
        out += "const Qul::Private::ImageData s_images[] = {\n";
        for (const std::string &e : imageEntries)
            out += e + "\n";
        out += "};\n\n";
    }
    // The glyphs every font bakes: printable ASCII, the ellipsis that elision uses, and the text in the documents.
    std::set<char32_t> codePoints = g_codePoints;
    for (char32_t c = 32; c < 127; ++c)
        codePoints.insert(c);
    std::vector<std::string> fontNames;
    int fi = 0;
    if (g_fonts.empty())
        g_fonts.insert(FontKey{g_defaultFamily, g_defaultFontSize, false, false});
    for (const FontKey &key : g_fonts) {
        QFont font;
        if (!key.family.empty())
            font.setFamily(QString::fromStdString(key.family));
        font.setPixelSize(key.pixelSize);
        font.setBold(key.bold);
        font.setItalic(key.italic);
        std::shared_ptr<QFontEngine> engine = QFontEngine::create(font);
        std::vector<unsigned char> bitmap;
        std::string glyphs;
        int count = 0;
        for (char32_t cp : codePoints) {
            const QGlyph &g = engine->glyph(cp);
            const size_t offset = bitmap.size();
            for (int y = 0; y < g.height; ++y) {
                for (int x = 0; x < g.width; ++x)
                    bitmap.push_back(g.bitmap[size_t(y) * size_t(g.stride) + size_t(x)]);
            }
            glyphs += "    {" + std::to_string(uint32_t(cp)) + ", " + std::to_string((g.advance64 + 32) / 64) + ", " +
                      std::to_string(g.left) + ", " + std::to_string(g.top) + ", " + std::to_string(g.width) + ", " +
                      std::to_string(g.height) + ", " + std::to_string(offset) + "},\n";
            ++count;
        }
        const std::string var = "s_font" + std::to_string(fi++);
        out += byteArray(var + "Bitmap", bitmap.data(), bitmap.size());
        out += "\nconst Qul::Private::GlyphData " + var + "Glyphs[] = {\n" + glyphs + "};\n\n";
        out += "const Qul::Private::FontData " + var + " = {" + cString(key.family) + ", " +
               std::to_string(key.pixelSize) + ", " + (key.bold ? "true" : "false") + ", " +
               (key.italic ? "true" : "false") + ", " + std::to_string(engine->ascent()) + ", " +
               std::to_string(engine->descent()) + ", " +
               std::to_string(engine->ascent() + engine->descent() + engine->leading()) + ", " + var + "Glyphs, " +
               std::to_string(count) + ", " + var + "Bitmap};\n\n";
        fontNames.push_back("&" + var);
    }
    out += "const Qul::Private::FontData *const s_fonts[] = {" + args(fontNames) + "};\n\n";
    out += "struct Registrar\n{\n    Registrar()\n    {\n";
    if (!imageEntries.empty())
        out += "        Qul::Private::registerImages(s_images, " + std::to_string(imageEntries.size()) + ");\n";
    out += "        Qul::Private::registerFonts(s_fonts, " + std::to_string(fontNames.size()) + ");\n";
    out += "    }\n};\n\nconst Registrar s_registrar;\n\n} // namespace\n";
    if (!writeFile(g_outDir + "/qul_resources.cpp", out))
        return false;
    g_written.push_back("qul_resources.cpp");
    return true;
}

// A .qmlproject file: which documents, images, interfaces and fonts make up the application.
struct Project {
    std::vector<std::string> qml, images, interfaces, imports, fonts;
    std::string mainFile;
};

void readProject(const std::string &path, Project &project) {
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly))
        throw CompileError{path, 0, "cannot read the project"};
    ParseError error;
    std::shared_ptr<ProgramData> program =
        Parser::parseQml(QString::fromUtf8(file.readAll()), QString::fromStdString(path), &error);
    if (!program)
        throw CompileError{path, error.line, str(error.message)};
    const QString dir = QFileInfo(QString::fromStdString(path)).absolutePath();
    auto resolve = [&](const std::string &f) {
        return QDir(dir).absoluteFilePath(QString::fromStdString(f)).toStdString();
    };
    auto strings = [&](QmlBinding *b) {
        std::vector<std::string> out;
        if (!b->expression)
            return out;
        if (b->expression->kind == Node::Kind::String)
            out.push_back(str(b->expression->str));
        for (Node *e : b->expression->list) {
            if (e->kind == Node::Kind::String)
                out.push_back(str(e->str));
        }
        return out;
    };
    QmlObjectNode *root = program->qml.root;
    for (QmlBinding *b : root->bindings) {
        const std::string name = str(b->name);
        if (name == "mainFile") {
            for (const std::string &f : strings(b))
                project.mainFile = resolve(f);
        } else if (name == "importPaths") {
            for (const std::string &f : strings(b))
                project.imports.push_back(resolve(f));
        }
    }
    for (QmlObjectNode *group : root->children) {
        const std::string type = str(group->typeName);
        for (QmlBinding *b : group->bindings) {
            if (str(b->name) != "files")
                continue;
            for (const std::string &f : strings(b)) {
                if (type == "QmlFiles")
                    project.qml.push_back(resolve(f));
                else if (type == "ImageFiles")
                    project.images.push_back(f);
                else if (type == "InterfaceFiles")
                    project.interfaces.push_back(resolve(f));
                else if (type == "FontFiles")
                    project.fonts.push_back(resolve(f));
            }
        }
    }
    if (!project.mainFile.empty() &&
        std::find(project.qml.begin(), project.qml.end(), project.mainFile) == project.qml.end())
        project.qml.push_back(project.mainFile);
    project.imports.push_back(dir.toStdString());
}

void usage() {
    std::fprintf(stderr, "Usage: ntqmltocpp [options] <file.qml|file.qmlproject>...\n"
                         "Compiles QML documents to C++ classes for Nt Quick Ultralite.\n\n"
                         "  -o, --output-dir <dir>      where to write the classes (default: .)\n"
                         "  -I, --import-path <dir>     where to look for components and images\n"
                         "  --interface <file.h>        a C++ header with types for QML\n"
                         "  --image <name>              an image to bake, as QML names it\n"
                         "  --default-font-family <f>   the family of text that names none\n"
                         "  --default-font-size <px>    the pixel size of text that names none (16)\n"
                         "  --font-file <file>          a TrueType or OpenType font to bake text from\n"
                         "  --default-font-file <file>  the font of text that names none, unless a font file\n"
                         "                              or the default family is given\n"
                         "  --entrypoint <Name>         write main() for the component Name\n");
}

// Adds the font files to the fonts that text is baked from. Text that names no family takes the first family of the
// first file, or, with no files and no --default-font-family, of the --default-font-file, as Qt for MCUs takes the
// default font from the project's fonts. A default font file that cannot be read is skipped.
bool loadFontFiles() {
    std::vector<std::string> files = g_fontFiles;
    const bool fallback = files.empty() && g_defaultFamily.empty() && !g_defaultFontFile.empty();
    if (fallback)
        files.push_back(g_defaultFontFile);
    for (const std::string &f : files) {
        const int id = QFontDatabase::addApplicationFont(QString::fromStdString(f));
        if (id < 0) {
            // Nt GUI reads font files with FreeType. Without it the default font file is skipped, and text is baked
            // from the font that Nt GUI draws without one; a font that the application names is an error.
            if (fallback)
                return true;
            std::fprintf(stderr, "ntqmltocpp: cannot read the font %s (Nt GUI reads font files with FreeType)\n",
                         f.c_str());
            return false;
        }
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (g_defaultFamily.empty() && !families.isEmpty())
            g_defaultFamily = families.first().toStdString();
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> inputs;
    std::vector<std::string> interfaces;
    std::string entrypoint;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                usage();
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "-o" || a == "--output-dir")
            g_outDir = next();
        else if (a == "-I" || a == "--import-path")
            g_importPaths.push_back(QFileInfo(QString::fromStdString(next())).absoluteFilePath().toStdString());
        else if (a == "--interface")
            interfaces.push_back(next());
        else if (a == "--image")
            g_extraImages.push_back(next());
        else if (a == "--default-font-family")
            g_defaultFamily = next();
        else if (a == "--default-font-size")
            g_defaultFontSize = std::atoi(next().c_str());
        else if (a == "--font-file")
            g_fontFiles.push_back(next());
        else if (a == "--default-font-file")
            g_defaultFontFile = next();
        else if (a == "--entrypoint")
            entrypoint = next();
        else if (a == "-h" || a == "--help") {
            usage();
            return 0;
        } else if (!a.empty() && a[0] == '-') {
            usage();
            return 2;
        } else {
            inputs.push_back(a);
        }
    }
    if (inputs.empty()) {
        usage();
        return 2;
    }
    try {
        registerBuiltins();
        std::vector<std::string> documents;
        for (const std::string &in : inputs) {
            if (QFileInfo(QString::fromStdString(in)).suffix() == QLatin1String("qmlproject")) {
                Project project;
                readProject(in, project);
                documents.insert(documents.end(), project.qml.begin(), project.qml.end());
                interfaces.insert(interfaces.end(), project.interfaces.begin(), project.interfaces.end());
                g_extraImages.insert(g_extraImages.end(), project.images.begin(), project.images.end());
                g_importPaths.insert(g_importPaths.end(), project.imports.begin(), project.imports.end());
                g_fontFiles.insert(g_fontFiles.end(), project.fonts.begin(), project.fonts.end());
            } else {
                documents.push_back(QFileInfo(QString::fromStdString(in)).absoluteFilePath().toStdString());
            }
        }
        for (const std::string &d : documents)
            g_importPaths.push_back(QFileInfo(QString::fromStdString(d)).absolutePath().toStdString());
        QDir().mkpath(QString::fromStdString(g_outDir));
        for (const std::string &h : interfaces)
            readInterface(h);
        for (const std::string &d : documents) {
            const std::string name = QFileInfo(QString::fromStdString(d)).completeBaseName().toStdString();
            Doc &doc = g_docs[name];
            doc.name = name;
            doc.path = d;
        }
        for (const std::string &d : documents) {
            const std::string name = QFileInfo(QString::fromStdString(d)).completeBaseName().toStdString();
            processDoc(g_docs[name]);
        }
        if (!loadFontFiles())
            return 1;
        for (Doc *d : g_order)
            collectFonts(d->cls.get());
        if (!writeResources())
            return 1;
        if (!entrypoint.empty()) {
            if (!g_docs.count(entrypoint) || g_docs[entrypoint].state != 2) {
                std::fprintf(stderr, "ntqmltocpp: no component named %s\n", entrypoint.c_str());
                return 1;
            }
            const std::string main = "// Generated by ntqmltocpp. Do not edit.\n#include \"" + entrypoint +
                                     ".h\"\n\n#include <qul/application.h>\n#include <qul/qul.h>\n\n"
                                     "// A QML component named main makes a struct named main, as in Qt for MCUs.\n"
                                     "#if defined(__GNUC__)\n#pragma GCC diagnostic ignored \"-Wshadow\"\n#endif\n\n"
                                     "int main()\n{\n"
                                     "    Qul::initHardware();\n    Qul::initPlatform();\n"
                                     "    static Qul::Application app;\n    static struct ::" +
                                     entrypoint +
                                     " item;\n    app.setRootItem(&item);\n    app.exec();\n    return 0;\n}\n";
            if (!writeFile(g_outDir + "/qul_entrypoint.cpp", main))
                return 1;
            g_written.push_back("qul_entrypoint.cpp");
        }
        std::string unity =
            "// Generated by ntqmltocpp. Do not edit.\n// Every generated source, so that a build compiles one file.\n";
        for (const std::string &w : g_written)
            unity += "#include \"" + w + "\"\n";
        if (!writeFile(g_outDir + "/qul_generated.cpp", unity))
            return 1;
    } catch (const CompileError &e) {
        std::fprintf(stderr, "%s:%d: error: %s\n", e.file.c_str(), e.line, e.message.c_str());
        return 1;
    }
    return 0;
}
