// MIT License - see LICENSE
// Registers the QtQuick and QtQuick.Window modules with every QML engine, and teaches the engine Nt Quick's
// value types: colors, fonts and easing curves.
#include "qjsbuiltins_p.h"
#include "qjsruntime_p.h"
#include "qqmlengine_p.h"
#include "qquickanchors_p.h"
#include "qquickanimation_p.h"
#include "qquickflickable_p.h"
#include "qquickimage_p.h"
#include "qquickitem_p.h"
#include "qquickitemview_p.h"
#include "qquickkeys_p.h"
#include "qqmlmodels_p.h"

#include <QtCore/qitemselectionmodel.h>
#include "qqmlworkerscript_p.h"
#include "qquicklistmodel_p.h"
#include "qquickmousearea_p.h"
#include "qquickpositioners_p.h"
#include "qquickrectangle_p.h"
#include "qquickrepeater_p.h"
#include "qquicksprite_p.h"
#include "qquickstate_p.h"
#include "qquicktext_p.h"
#include "qquickwindowmodule_p.h"

#include <QtCore/qeasingcurve.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qvalidator.h>
#include <QtGui/qvectornd.h>
#include <QtQml/qqml.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>

using QtJSPrivate::Object;
using QtJSPrivate::Runtime;
using QtJSPrivate::Value;
using QtJSPrivate::Values;

namespace {

const char *const quickUri = "QtQuick";

void registerQuickTypes() {
    qmlRegisterModule(quickUri, 2, 15);
    qmlRegisterType<QQuickItem>(quickUri, 2, 0, "Item");
    qmlRegisterType<QQuickRectangle>(quickUri, 2, 0, "Rectangle");
    qmlRegisterType<QQuickGradient>(quickUri, 2, 0, "Gradient");
    qmlRegisterType<QQuickGradientStop>(quickUri, 2, 0, "GradientStop");
    qmlRegisterAnonymousType<QQuickPen>(quickUri, 2);
    qmlRegisterType<QQuickText>(quickUri, 2, 0, "Text");
    qmlRegisterType<QQuickTextInput>(quickUri, 2, 0, "TextInput");
    qmlRegisterType<QQuickImage>(quickUri, 2, 0, "Image");
    qmlRegisterType<QQuickSprite>(quickUri, 2, 0, "Sprite");
    qmlRegisterType<QQuickAnimatedSprite>(quickUri, 2, 0, "AnimatedSprite");
    qmlRegisterType<QQuickSpriteSequence>(quickUri, 2, 0, "SpriteSequence");
    qmlRegisterType<QQuickMouseArea>(quickUri, 2, 0, "MouseArea");
    qmlRegisterAnonymousType<QQuickDrag>(quickUri, 2);
    qmlRegisterUncreatableType<QQuickMouseEvent>(quickUri, 2, 0, "MouseEvent",
                                                 QStringLiteral("MouseArea makes mouse events"));
    qmlRegisterUncreatableType<QQuickWheelEvent>(quickUri, 2, 0, "WheelEvent",
                                                 QStringLiteral("MouseArea makes wheel events"));
    qmlRegisterUncreatableType<QQuickKeyEvent>(quickUri, 2, 0, "KeyEvent", QStringLiteral("Keys makes key events"));
    qmlRegisterUncreatableType<QQuickKeysAttached>(quickUri, 2, 0, "Keys",
                                                   QStringLiteral("Keys is only available as an attached object"));
    qmlRegisterUncreatableType<QQuickKeyNavigationAttached>(
        quickUri, 2, 0, "KeyNavigation", QStringLiteral("KeyNavigation is only available as an attached object"));
    qmlRegisterType<QQuickFocusScope>(quickUri, 2, 0, "FocusScope");
    qmlRegisterType<QQuickColumn>(quickUri, 2, 0, "Column");
    qmlRegisterType<QQuickRow>(quickUri, 2, 0, "Row");
    qmlRegisterType<QQuickGrid>(quickUri, 2, 0, "Grid");
    qmlRegisterType<QQuickFlow>(quickUri, 2, 0, "Flow");
    qmlRegisterType<QQuickRepeater>(quickUri, 2, 0, "Repeater");
    qmlRegisterType<QQuickLoader>(quickUri, 2, 0, "Loader");
    qmlRegisterAnonymousType<QQuickAnchors>(quickUri, 2);
    qmlRegisterType<QQuickFlickable>(quickUri, 2, 0, "Flickable");
    qmlRegisterAnonymousType<QQuickFlickableVisibleArea>(quickUri, 2);
    qmlRegisterUncreatableType<QQuickItemView>(quickUri, 2, 0, "ItemView",
                                               QStringLiteral("ItemView is the base of ListView and GridView"));
    qmlRegisterAnonymousType<QQuickItemViewAttached>(quickUri, 2);
    qmlRegisterType<QQuickListView>(quickUri, 2, 0, "ListView");
    qmlRegisterType<QQuickGridView>(quickUri, 2, 0, "GridView");
    // ListModel and ListElement belong to QtQml.Models, which QtQuick brings along.
    for (const char *uri : {quickUri, "QtQml.Models"}) {
        qmlRegisterType<QQuickListModel>(uri, 2, 0, "ListModel");
        qmlRegisterType<QQuickListElement>(uri, 2, 0, "ListElement");
        qmlRegisterType<QQmlObjectModel>(uri, 2, 1, "ObjectModel");
        qmlRegisterType<QQmlDelegateModel>(uri, 2, 1, "DelegateModel");
        qmlRegisterType<QQmlInstantiator>(uri, 2, 1, "Instantiator");
        qmlRegisterType<QItemSelectionModel>(uri, 2, 2, "ItemSelectionModel");
    }
    qmlRegisterModule("QtQml.Models", 2, 15);
    qmlRegisterType<QQmlWorkerScript>(quickUri, 2, 0, "WorkerScript");

    qmlRegisterType<QQuickState>(quickUri, 2, 0, "State");
    qmlRegisterType<QQuickStateGroup>(quickUri, 2, 0, "StateGroup");
    qmlRegisterType<QQuickTransition>(quickUri, 2, 0, "Transition");
    qmlRegisterType<QQuickPropertyChanges>(quickUri, 2, 0, "PropertyChanges");
    qmlRegisterType<QQuickStateChangeScript>(quickUri, 2, 0, "StateChangeScript");
    qmlRegisterType<QQuickParentChange>(quickUri, 2, 0, "ParentChange");
    qmlRegisterType<QQuickAnchorChanges>(quickUri, 2, 0, "AnchorChanges");

    qmlRegisterUncreatableType<QQuickAbstractAnimation>(quickUri, 2, 0, "Animation",
                                                        QStringLiteral("Animation is an abstract type"));
    qmlRegisterType<QQuickPauseAnimation>(quickUri, 2, 0, "PauseAnimation");
    qmlRegisterType<QQuickPropertyAnimation>(quickUri, 2, 0, "PropertyAnimation");
    qmlRegisterType<QQuickNumberAnimation>(quickUri, 2, 0, "NumberAnimation");
    qmlRegisterType<QQuickColorAnimation>(quickUri, 2, 0, "ColorAnimation");
    qmlRegisterType<QQuickSequentialAnimation>(quickUri, 2, 0, "SequentialAnimation");
    qmlRegisterType<QQuickParallelAnimation>(quickUri, 2, 0, "ParallelAnimation");
    qmlRegisterType<QQuickScriptAction>(quickUri, 2, 0, "ScriptAction");
    qmlRegisterType<QQuickPropertyAction>(quickUri, 2, 0, "PropertyAction");
    qmlRegisterType<QQuickBehavior>(quickUri, 2, 0, "Behavior");
    qmlRegisterUncreatableType<QQuickEasingEnums>(quickUri, 2, 0, "Easing",
                                                  QStringLiteral("Easing holds the easing curve types"));

    qmlRegisterType<QIntValidator>(quickUri, 2, 0, "IntValidator");
    qmlRegisterType<QDoubleValidator>(quickUri, 2, 0, "DoubleValidator");
    qmlRegisterType<QRegularExpressionValidator>(quickUri, 2, 0, "RegularExpressionValidator");

    qmlRegisterModule("QtQuick.Window", 2, 15);
    qmlRegisterType<QQuickWindowQmlImpl>("QtQuick.Window", 2, 0, "Window");
    qmlRegisterUncreatableType<QQuickCloseEvent>("QtQuick.Window", 2, 0, "CloseEvent",
                                                 QStringLiteral("Window makes close events"));
}

int toByte(double unit) { return static_cast<int>(std::lround(std::clamp(unit, 0.0, 1.0) * 255.0)); }

// A color as QML sees it: its channels as numbers, and its name as its string.
Value colorValue(Runtime &rt, const QColor &color) {
    Object *o = rt.heap.make<Object>(rt.objectProto, Object::Class::Host);
    o->variant = QVariant::fromValue(color);
    o->setOwn(QStringLiteral("r"), Value::number(color.redF()));
    o->setOwn(QStringLiteral("g"), Value::number(color.greenF()));
    o->setOwn(QStringLiteral("b"), Value::number(color.blueF()));
    o->setOwn(QStringLiteral("a"), Value::number(color.alphaF()));
    o->setOwn(QStringLiteral("hslHue"), Value::number(color.hslHueF()));
    o->setOwn(QStringLiteral("hslSaturation"), Value::number(color.hslSaturationF()));
    o->setOwn(QStringLiteral("hslLightness"), Value::number(color.lightnessF()));
    o->setOwn(QStringLiteral("valid"), Value::boolean(color.isValid()));
    const QString name = color.alpha() == 255 ? color.name() : color.name(QColor::HexArgb);
    QtJSPrivate::addMethod(rt, o, QStringLiteral("toString"), 0,
                           [name](Runtime &, const Value &, const Values &, Object *) { return Value::string(name); });
    return Value::object(o);
}

// QML knows letter spacing in pixels only: a font spaced by a percentage, as fonts are by default, adds none.
Value letterSpacingInPixels(const QFont &font) {
    return Value::number(font.letterSpacingType() == QFont::AbsoluteSpacing ? font.letterSpacing() : 0);
}

// A font as QML sees it: an object with its fields.
Value fontValue(Runtime &rt, const QFont &font) {
    Object *o = rt.heap.make<Object>(rt.objectProto, Object::Class::Host);
    o->variant = QVariant::fromValue(font);
    o->setOwn(QStringLiteral("family"), Value::string(font.family()));
    o->setOwn(QStringLiteral("pixelSize"), Value::number(font.pixelSize()));
    o->setOwn(QStringLiteral("pointSize"), Value::number(font.pointSizeF()));
    o->setOwn(QStringLiteral("bold"), Value::boolean(font.bold()));
    o->setOwn(QStringLiteral("italic"), Value::boolean(font.italic()));
    o->setOwn(QStringLiteral("underline"), Value::boolean(font.underline()));
    o->setOwn(QStringLiteral("overline"), Value::boolean(font.overline()));
    o->setOwn(QStringLiteral("strikeout"), Value::boolean(font.strikeOut()));
    o->setOwn(QStringLiteral("weight"), Value::number(static_cast<int>(font.weight())));
    o->setOwn(QStringLiteral("letterSpacing"), letterSpacingInPixels(font));
    o->setOwn(QStringLiteral("wordSpacing"), Value::number(font.wordSpacing()));
    o->setOwn(QStringLiteral("kerning"), Value::boolean(font.kerning()));
    const QString text = font.toString();
    QtJSPrivate::addMethod(rt, o, QStringLiteral("toString"), 0,
                           [text](Runtime &, const Value &, const Values &, Object *) { return Value::string(text); });
    return Value::object(o);
}

// Writes one field of a font; false if the font has no such field.
bool setFontField(Runtime &rt, QFont *font, const QString &field, const Value &v) {
    if (field == QLatin1String("family")) {
        font->setFamily(rt.toString(v));
    } else if (field == QLatin1String("pixelSize")) {
        font->setPixelSize(static_cast<int>(rt.toNumber(v)));
    } else if (field == QLatin1String("pointSize")) {
        font->setPointSizeF(rt.toNumber(v));
    } else if (field == QLatin1String("bold")) {
        font->setBold(rt.toBoolean(v));
    } else if (field == QLatin1String("italic")) {
        font->setItalic(rt.toBoolean(v));
    } else if (field == QLatin1String("underline")) {
        font->setUnderline(rt.toBoolean(v));
    } else if (field == QLatin1String("overline")) {
        font->setOverline(rt.toBoolean(v));
    } else if (field == QLatin1String("strikeout")) {
        font->setStrikeOut(rt.toBoolean(v));
    } else if (field == QLatin1String("weight")) {
        font->setWeight(static_cast<QFont::Weight>(static_cast<int>(rt.toNumber(v))));
    } else if (field == QLatin1String("letterSpacing")) {
        font->setLetterSpacing(QFont::AbsoluteSpacing, rt.toNumber(v));
    } else if (field == QLatin1String("wordSpacing")) {
        font->setWordSpacing(rt.toNumber(v));
    } else if (field == QLatin1String("kerning")) {
        font->setKerning(rt.toBoolean(v));
    } else {
        return false;
    }
    return true;
}

bool setEasingField(Runtime &rt, QEasingCurve *curve, const QString &field, const Value &v) {
    if (field == QLatin1String("type"))
        curve->setType(static_cast<QEasingCurve::Type>(static_cast<int>(rt.toNumber(v))));
    else if (field == QLatin1String("amplitude"))
        curve->setAmplitude(rt.toNumber(v));
    else if (field == QLatin1String("period"))
        curve->setPeriod(rt.toNumber(v));
    else if (field == QLatin1String("overshoot"))
        curve->setOvershoot(rt.toNumber(v));
    else
        return false;
    return true;
}

// The color a value names: a color, or a string such as "red" or "#80ff0000".
bool toColor(const Value &value, QColor *out) {
    if (value.isString()) {
        const QColor color(value.asString());
        if (!color.isValid())
            return false;
        *out = color;
        return true;
    }
    if (value.isObject() && value.asObject()->cls == Object::Class::Host &&
        value.asObject()->variant.metaType().id() == QMetaType::QColor) {
        *out = value.asObject()->variant.value<QColor>();
        return true;
    }
    return false;
}

// Vectors: {x, y, z, w} objects in JavaScript, as Qt.vector2d() and its siblings make them, or "1,2,3" strings.
const char *const kVectorFields[] = {"x", "y", "z", "w"};

int vectorSize(int typeId) {
    switch (typeId) {
    case QMetaType::QVector2D:
        return 2;
    case QMetaType::QVector3D:
        return 3;
    case QMetaType::QVector4D:
        return 4;
    default:
        return 0;
    }
}

QVariant vectorVariant(int typeId, const float *c) {
    if (typeId == QMetaType::QVector2D)
        return QVariant::fromValue(QVector2D(c[0], c[1]));
    if (typeId == QMetaType::QVector3D)
        return QVariant::fromValue(QVector3D(c[0], c[1], c[2]));
    return QVariant::fromValue(QVector4D(c[0], c[1], c[2], c[3]));
}

void vectorComponents(const QVariant &value, float *c) {
    switch (value.metaType().id()) {
    case QMetaType::QVector2D: {
        const auto v = value.value<QVector2D>();
        c[0] = v.x();
        c[1] = v.y();
        break;
    }
    case QMetaType::QVector3D: {
        const auto v = value.value<QVector3D>();
        c[0] = v.x();
        c[1] = v.y();
        c[2] = v.z();
        break;
    }
    case QMetaType::QVector4D: {
        const auto v = value.value<QVector4D>();
        c[0] = v.x();
        c[1] = v.y();
        c[2] = v.z();
        c[3] = v.w();
        break;
    }
    default:
        break;
    }
}

Value vectorValue(Runtime &rt, const QVariant &value) {
    float c[4] = {0, 0, 0, 0};
    vectorComponents(value, c);
    Object *o = rt.newObject();
    for (int i = 0; i < vectorSize(value.metaType().id()); ++i)
        o->setOwn(QLatin1String(kVectorFields[i]), Value::number(static_cast<double>(c[i])));
    return Value::object(o);
}

bool toVector(Runtime &rt, const Value &value, int typeId, QVariant *out) {
    const int n = vectorSize(typeId);
    float c[4] = {0, 0, 0, 0};
    if (value.isString()) {
        const QStringList parts = value.asString().split(QLatin1Char(','));
        if (parts.size() != n)
            return false;
        for (int i = 0; i < n; ++i) {
            bool ok = false;
            c[i] = parts.at(i).trimmed().toFloat(&ok);
            if (!ok)
                return false;
        }
    } else if (value.isObject()) {
        Object *o = value.asObject();
        if (o->cls == Object::Class::Host && vectorSize(o->variant.metaType().id()) > 0) {
            vectorComponents(o->variant, c);
        } else {
            for (int i = 0; i < n; ++i)
                c[i] = static_cast<float>(rt.toNumber(rt.getFromObject(o, QLatin1String(kVectorFields[i]), value)));
        }
    } else {
        return false;
    }
    *out = vectorVariant(typeId, c);
    return true;
}

void installValueHooks(Runtime *rt) {
    auto previousFrom = rt->fromVariantHook;
    rt->fromVariantHook = [rt, previousFrom](const QVariant &variant, Value *out) {
        switch (variant.metaType().id()) {
        case QMetaType::QColor:
            *out = colorValue(*rt, variant.value<QColor>());
            return true;
        case QMetaType::QFont:
            *out = fontValue(*rt, variant.value<QFont>());
            return true;
        case QMetaType::QVector2D:
        case QMetaType::QVector3D:
        case QMetaType::QVector4D:
            *out = vectorValue(*rt, variant);
            return true;
        default:
            return previousFrom ? previousFrom(variant, out) : false;
        }
    };
    auto previousTo = rt->toVariantHook;
    rt->toVariantHook = [rt, previousTo](const Value &value, QMetaType target, QVariant *out) {
        switch (target.id()) {
        case QMetaType::QColor: {
            QColor color;
            if (toColor(value, &color)) {
                *out = QVariant::fromValue(color);
                return true;
            }
            if (value.isString()) {
                *out = QVariant::fromValue(QColor());
                return true;
            }
            break;
        }
        case QMetaType::QFont: {
            if (!value.isObject())
                break;
            Object *o = value.asObject();
            QFont font;
            if (o->cls == Object::Class::Host && o->variant.metaType().id() == QMetaType::QFont)
                font = o->variant.value<QFont>();
            for (const QString &key : o->enumerableKeys(*rt))
                setFontField(*rt, &font, key, rt->getFromObject(o, key, value));
            *out = QVariant::fromValue(font);
            return true;
        }
        case QMetaType::QVector2D:
        case QMetaType::QVector3D:
        case QMetaType::QVector4D:
            if (toVector(*rt, value, target.id(), out))
                return true;
            break;
        default:
            break;
        }
        return previousTo ? previousTo(value, target, out) : false;
    };
}

// Qt.rgba(), Qt.lighter() and the other helpers that make values of Nt Quick's types.
void installQtHelpers(Runtime *rt) {
    using QtJSPrivate::addMethod;
    using QtJSPrivate::argument;
    const Value qtValue = rt->getFromObject(rt->global, QStringLiteral("Qt"), Value::object(rt->global));
    if (!qtValue.isObject())
        return;
    Object *qt = qtValue.asObject();
    addMethod(*rt, qt, QStringLiteral("rgba"), 4, [](Runtime &r, const Value &, const Values &args, Object *) {
        const double a = args.size() > 3 ? r.toNumber(args[3]) : 1.0;
        return colorValue(r, QColor(toByte(r.toNumber(argument(args, 0))), toByte(r.toNumber(argument(args, 1))),
                                    toByte(r.toNumber(argument(args, 2))), toByte(a)));
    });
    addMethod(*rt, qt, QStringLiteral("hsla"), 4, [](Runtime &r, const Value &, const Values &args, Object *) {
        const double a = args.size() > 3 ? r.toNumber(args[3]) : 1.0;
        return colorValue(r,
                          QColor::fromHslF(static_cast<float>(r.toNumber(argument(args, 0))),
                                           static_cast<float>(r.toNumber(argument(args, 1))),
                                           static_cast<float>(r.toNumber(argument(args, 2))), static_cast<float>(a)));
    });
    addMethod(*rt, qt, QStringLiteral("hsva"), 4, [](Runtime &r, const Value &, const Values &args, Object *) {
        const double a = args.size() > 3 ? r.toNumber(args[3]) : 1.0;
        const double h = r.toNumber(argument(args, 0));
        return colorValue(r, QColor::fromHsv(h < 0 ? -1 : static_cast<int>(std::lround(h * 359.0)),
                                             toByte(r.toNumber(argument(args, 1))),
                                             toByte(r.toNumber(argument(args, 2))), toByte(a)));
    });
    addMethod(*rt, qt, QStringLiteral("lighter"), 2, [](Runtime &r, const Value &, const Values &args, Object *) {
        QColor color;
        if (!toColor(argument(args, 0), &color))
            return Value::null();
        const double factor = args.size() > 1 ? r.toNumber(args[1]) : 1.5;
        return colorValue(r, color.lighter(static_cast<int>(std::lround(factor * 100.0))));
    });
    addMethod(*rt, qt, QStringLiteral("darker"), 2, [](Runtime &r, const Value &, const Values &args, Object *) {
        QColor color;
        if (!toColor(argument(args, 0), &color))
            return Value::null();
        const double factor = args.size() > 1 ? r.toNumber(args[1]) : 2.0;
        return colorValue(r, color.darker(static_cast<int>(std::lround(factor * 100.0))));
    });
    addMethod(*rt, qt, QStringLiteral("alpha"), 2, [](Runtime &r, const Value &, const Values &args, Object *) {
        QColor color;
        if (!toColor(argument(args, 0), &color))
            return Value::null();
        color.setAlphaF(std::clamp(r.toNumber(argument(args, 1)), 0.0, 1.0));
        return colorValue(r, color);
    });
    addMethod(*rt, qt, QStringLiteral("tint"), 2, [](Runtime &r, const Value &, const Values &args, Object *) {
        QColor base;
        QColor tint;
        if (!toColor(argument(args, 0), &base) || !toColor(argument(args, 1), &tint))
            return Value::null();
        // The tint drawn over the base color, by the tint's own alpha.
        const double t = tint.alphaF();
        const auto mix = [t](double b, double c) { return b * (1.0 - t) + c * t; };
        return colorValue(r, QColor::fromRgbF(mix(base.redF(), tint.redF()), mix(base.greenF(), tint.greenF()),
                                              mix(base.blueF(), tint.blueF()), base.alphaF()));
    });
    addMethod(*rt, qt, QStringLiteral("colorEqual"), 2, [](Runtime &, const Value &, const Values &args, Object *) {
        QColor a;
        QColor b;
        return Value::boolean(toColor(argument(args, 0), &a) && toColor(argument(args, 1), &b) && a == b);
    });
    addMethod(*rt, qt, QStringLiteral("font"), 1, [](Runtime &r, const Value &, const Values &args, Object *) {
        QFont font;
        const Value spec = argument(args, 0);
        if (spec.isObject())
            for (const QString &key : spec.asObject()->enumerableKeys(r))
                setFontField(r, &font, key, r.getFromObject(spec.asObject(), key, spec));
        return fontValue(r, font);
    });
    const auto plain = [](Runtime &r, std::initializer_list<std::pair<const char *, Value>> fields) {
        Object *o = r.newObject();
        for (const auto &[key, value] : fields)
            o->setOwn(QString::fromLatin1(key), value);
        return Value::object(o);
    };
    addMethod(*rt, qt, QStringLiteral("point"), 2, [plain](Runtime &r, const Value &, const Values &args, Object *) {
        return plain(r, {{"x", Value::number(r.toNumber(argument(args, 0)))},
                         {"y", Value::number(r.toNumber(argument(args, 1)))}});
    });
    addMethod(*rt, qt, QStringLiteral("size"), 2, [plain](Runtime &r, const Value &, const Values &args, Object *) {
        return plain(r, {{"width", Value::number(r.toNumber(argument(args, 0)))},
                         {"height", Value::number(r.toNumber(argument(args, 1)))}});
    });
    for (int n = 2; n <= 4; ++n) {
        addMethod(*rt, qt, QStringLiteral("vector%1d").arg(n), n,
                  [n](Runtime &r, const Value &, const Values &args, Object *) {
                      Object *o = r.newObject();
                      for (int i = 0; i < n; ++i)
                          o->setOwn(QLatin1String(kVectorFields[i]),
                                    Value::number(r.toNumber(argument(args, static_cast<std::size_t>(i)))));
                      return Value::object(o);
                  });
    }
    addMethod(*rt, qt, QStringLiteral("rect"), 4, [plain](Runtime &r, const Value &, const Values &args, Object *) {
        return plain(r, {{"x", Value::number(r.toNumber(argument(args, 0)))},
                         {"y", Value::number(r.toNumber(argument(args, 1)))},
                         {"width", Value::number(r.toNumber(argument(args, 2)))},
                         {"height", Value::number(r.toNumber(argument(args, 3)))}});
    });
}

// Makes `parent` the visual parent of an item that a script made with createObject().
void setVisualParent(QObject *object, QObject *parent) {
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item || !parent)
        return;
    if (auto *parentItem = qobject_cast<QQuickItem *>(parent))
        item->setParentItem(parentItem);
    else if (auto *window = qobject_cast<QQuickWindow *>(parent))
        item->setParentItem(window->contentItem());
}

struct Installer {
    Installer() {
        QtQmlPrivate::registerValueTypeWriter(QMetaType::QFont,
                                              [](Runtime *rt, QVariant *value, const QString &field, const Value &v) {
                                                  QFont font = value->value<QFont>();
                                                  if (!setFontField(*rt, &font, field, v))
                                                      return false;
                                                  *value = QVariant::fromValue(font);
                                                  return true;
                                              });
        QtQmlPrivate::registerValueTypeWriter(QMetaType::QEasingCurve,
                                              [](Runtime *rt, QVariant *value, const QString &field, const Value &v) {
                                                  QEasingCurve curve = value->value<QEasingCurve>();
                                                  if (!setEasingField(*rt, &curve, field, v))
                                                      return false;
                                                  *value = QVariant::fromValue(curve);
                                                  return true;
                                              });
        for (int typeId : {int(QMetaType::QVector2D), int(QMetaType::QVector3D), int(QMetaType::QVector4D)}) {
            QtQmlPrivate::registerValueTypeWriter(
                typeId, [typeId](Runtime *rt, QVariant *value, const QString &field, const Value &v) {
                    float c[4] = {0, 0, 0, 0};
                    vectorComponents(*value, c);
                    for (int i = 0; i < vectorSize(typeId); ++i) {
                        if (field == QLatin1String(kVectorFields[i])) {
                            c[i] = static_cast<float>(rt->toNumber(v));
                            *value = vectorVariant(typeId, c);
                            return true;
                        }
                    }
                    return false;
                });
        }
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *data) {
            static const bool registered = [] {
                registerQuickTypes();
                return true;
            }();
            (void)registered;
            installValueHooks(data->rt);
            installQtHelpers(data->rt);
            data->setVisualParent = setVisualParent;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_qml_types = 1;        // NOLINT(readability-identifier-naming)
