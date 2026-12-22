// MIT License - see LICENSE
// Registers the QtMultimedia QML module with every QML engine: the C++ classes of Nt Multimedia under their QML
// names, VideoOutput, and the devices and formats as values that scripts read.
#include "qjsruntime_p.h"
#include "qqmlengine_p.h"
#include "qquickmultimedia_p.h"
#include "qquickvideooutput_p.h"

#include <QtMultimedia/qaudiodevice.h>
#include <QtMultimedia/qaudioinput.h>
#include <QtMultimedia/qaudiooutput.h>
#include <QtMultimedia/qcamera.h>
#include <QtMultimedia/qcameradevice.h>
#include <QtMultimedia/qmediacapturesession.h>
#include <QtMultimedia/qmediadevices.h>
#include <QtMultimedia/qmediarecorder.h>
#include <QtMultimedia/qsoundeffect.h>
#include <QtQml/qqml.h>

namespace {

using QtJSPrivate::Object;
using QtJSPrivate::Runtime;
using QtJSPrivate::Value;
using QtJSPrivate::Values;

// A value that scripts read field by field and that goes back to C++ as it came.
Object *hostValue(Runtime &rt, const QVariant &variant) {
    Object *o = rt.heap.make<Object>(rt.objectProto, Object::Class::Host);
    o->variant = variant;
    return o;
}

Value formatValue(Runtime &rt, const QCameraFormat &format) {
    Object *o = hostValue(rt, QVariant::fromValue(format));
    o->setOwn(QStringLiteral("resolution"), rt.fromVariant(QVariant::fromValue(format.resolution())));
    o->setOwn(QStringLiteral("pixelFormat"), Value::number(static_cast<int>(format.pixelFormat())));
    o->setOwn(QStringLiteral("minFrameRate"), Value::number(static_cast<double>(format.minFrameRate())));
    o->setOwn(QStringLiteral("maxFrameRate"), Value::number(static_cast<double>(format.maxFrameRate())));
    return Value::object(o);
}

Value cameraValue(Runtime &rt, const QCameraDevice &camera) {
    Object *o = hostValue(rt, QVariant::fromValue(camera));
    o->setOwn(QStringLiteral("id"), Value::string(QString::fromUtf8(camera.id())));
    o->setOwn(QStringLiteral("description"), Value::string(camera.description()));
    o->setOwn(QStringLiteral("isDefault"), Value::boolean(camera.isDefault()));
    o->setOwn(QStringLiteral("position"), Value::number(static_cast<int>(camera.position())));
    Values resolutions;
    for (const QSize &size : camera.photoResolutions())
        resolutions.push_back(rt.fromVariant(QVariant::fromValue(size)));
    o->setOwn(QStringLiteral("photoResolutions"), Value::object(rt.newArray(resolutions)));
    Values formats;
    for (const QCameraFormat &format : camera.videoFormats())
        formats.push_back(formatValue(rt, format));
    o->setOwn(QStringLiteral("videoFormats"), Value::object(rt.newArray(formats)));
    return Value::object(o);
}

Value audioValue(Runtime &rt, const QAudioDevice &device) {
    Object *o = hostValue(rt, QVariant::fromValue(device));
    o->setOwn(QStringLiteral("id"), Value::string(QString::fromUtf8(device.id())));
    o->setOwn(QStringLiteral("description"), Value::string(device.description()));
    o->setOwn(QStringLiteral("isDefault"), Value::boolean(device.isDefault()));
    o->setOwn(QStringLiteral("mode"), Value::number(static_cast<int>(device.mode())));
    return Value::object(o);
}

template <typename T, typename F> Value listValue(Runtime &rt, const QVariant &variant, F convert) {
    Values items;
    for (const T &item : variant.value<QList<T>>())
        items.push_back(convert(rt, item));
    return Value::object(rt.newArray(items));
}

void installValueHooks(Runtime *rt) {
    auto previous = rt->fromVariantHook;
    rt->fromVariantHook = [rt, previous](const QVariant &variant, Value *out) {
        const QMetaType type = variant.metaType();
        if (type == QMetaType::fromType<QCameraDevice>())
            *out = cameraValue(*rt, variant.value<QCameraDevice>());
        else if (type == QMetaType::fromType<QAudioDevice>())
            *out = audioValue(*rt, variant.value<QAudioDevice>());
        else if (type == QMetaType::fromType<QCameraFormat>())
            *out = formatValue(*rt, variant.value<QCameraFormat>());
        else if (type == QMetaType::fromType<QList<QCameraDevice>>())
            *out = listValue<QCameraDevice>(*rt, variant, cameraValue);
        else if (type == QMetaType::fromType<QList<QAudioDevice>>())
            *out = listValue<QAudioDevice>(*rt, variant, audioValue);
        else if (type == QMetaType::fromType<QList<QCameraFormat>>())
            *out = listValue<QCameraFormat>(*rt, variant, formatValue);
        else
            return previous ? previous(variant, out) : false;
        return true;
    };
}

void registerTypes() {
    const char *uri = "QtMultimedia";
    qmlRegisterModule(uri, 6, 10);
    qmlRegisterType<QQuickMediaPlayer>(uri, 6, 0, "MediaPlayer");
    qmlRegisterType<QQuickVideoOutput>(uri, 6, 0, "VideoOutput");
    qmlRegisterType<QAudioOutput>(uri, 6, 0, "AudioOutput");
    qmlRegisterType<QAudioInput>(uri, 6, 0, "AudioInput");
    qmlRegisterType<QMediaCaptureSession>(uri, 6, 0, "CaptureSession");
    qmlRegisterType<QCamera>(uri, 6, 0, "Camera");
    qmlRegisterType<QQuickImageCapture>(uri, 6, 0, "ImageCapture");
    qmlRegisterType<QMediaRecorder>(uri, 6, 0, "MediaRecorder");
    qmlRegisterType<QSoundEffect>(uri, 6, 0, "SoundEffect");
    qmlRegisterType<QMediaDevices>(uri, 6, 0, "MediaDevices");
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *data) {
            static const bool registered = [] {
                registerTypes();
                return true;
            }();
            (void)registered;
            installValueHooks(data->rt);
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_multimedia_qml_types; // NOLINT(readability-identifier-naming)
int nt_multimedia_qml_types = 1;        // NOLINT(readability-identifier-naming)
