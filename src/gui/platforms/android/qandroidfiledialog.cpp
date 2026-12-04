// MIT License - see LICENSE
//
// QFileDialog on Android: the document picker of the system (the Storage Access Framework), shown by
// org.nt.NtActivity.openNtDocuments(), whose onActivityResult() hands the chosen content URIs back to
// nativeDocumentsResult() below. Since Android 11 an application cannot list the shared storage itself, so a dialog of
// its own would see only the application's private files. QFile opens the content: URIs that the picker answers with;
// a directory comes back as a content: tree URI, which QDir cannot list.
#include "qandroidintegration_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qcoreapplication_platform.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qhash.h>
#include <QtCore/qjnienvironment.h>
#include <QtCore/qjniobject.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>

#include <jni.h>

namespace {

constexpr const char *kActivityClass = "org/nt/NtActivity";

// A picker that is showing, and the loop of the application thread that waits for it.
struct PendingPicker {
    QPointer<QEventLoop> loop;
    bool answered = false;
    bool accepted = false;
    QStringList uris;
};

struct PickerState {
    QMutex mutex;
    QHash<int, PendingPicker *> pending;
    // startActivityForResult() takes 16 bits; these stay clear of the codes of the permission requests.
    int nextRequestCode = 0x5000;
    bool nativesRegistered = false;
};

PickerState &pickerState() {
    static PickerState state;
    return state;
}

// Called by NtActivity.onActivityResult() on the UI thread, for every result the activity gets.
void nativeDocumentsResult(JNIEnv *env, jclass, jint requestCode, jobjectArray uris) {
    PickerState &state = pickerState();
    QMutexLocker locker(&state.mutex);
    PendingPicker *picker = state.pending.value(requestCode);
    if (!picker)
        return;
    picker->answered = true;
    picker->accepted = uris != nullptr;
    const jsize count = uris ? env->GetArrayLength(uris) : 0;
    for (jsize i = 0; i < count; ++i) {
        auto *uri = static_cast<jstring>(env->GetObjectArrayElement(uris, i));
        picker->uris.append(QJniObject(uri).toString());
        env->DeleteLocalRef(uri);
    }
    if (QEventLoop *loop = picker->loop.data())
        QMetaObject::invokeMethod(loop, [loop] { loop->quit(); }, Qt::QueuedConnection);
}

bool registerNatives() {
    PickerState &state = pickerState();
    {
        QMutexLocker locker(&state.mutex);
        if (state.nativesRegistered)
            return true;
    }
    QJniEnvironment env;
    const JNINativeMethod methods[] = {{"nativeDocumentsResult", "(I[Ljava/lang/String;)V",
                                        reinterpret_cast<void *>(&nativeDocumentsResult)}};
    // A plain NativeActivity (packaged without a JDK) has no picker to show.
    if (!env.findClass(kActivityClass) || !env.registerNativeMethods(kActivityClass, methods, 1))
        return false;
    QMutexLocker locker(&state.mutex);
    state.nativesRegistered = true;
    return true;
}

} // namespace

bool QAndroidIntegration::runFileDialog(const QPlatformFileDialogOptions &options, QPlatformFileDialogResult *result) {
    if (!registerNatives())
        return false;
    const QJniObject context(QNativeInterface::QAndroidApplication::context());
    QJniEnvironment env;
    jclass activityClass = env.findClass(kActivityClass);
    if (!context.isValid() || !activityClass || !env->IsInstanceOf(context.object(), activityClass))
        return false;

    const QString filter =
        options.selectedNameFilter.isEmpty() ? options.nameFilters.value(0) : options.selectedNameFilter;
    QStringList types = QtPrivate::nameFilterMimeTypes(filter);
    if (types == QStringList{QStringLiteral("*/*")})
        types.clear();
    jclass stringClass = env->FindClass("java/lang/String");
    jobjectArray array = env->NewObjectArray(static_cast<jsize>(types.size()), stringClass, nullptr);
    for (qsizetype i = 0; i < types.size(); ++i) {
        const QJniObject type = QJniObject::fromString(types.at(i));
        env->SetObjectArrayElement(array, static_cast<jsize>(i), type.object());
    }
    const QJniObject fileName = QJniObject::fromString(options.fileName);
    // A directory comes back as a content: tree URI, to which the application keeps access.
    const jint mode = options.mode == QPlatformFileDialogOptions::Directory   ? 3
                      : options.mode == QPlatformFileDialogOptions::SaveFile  ? 2
                      : options.mode == QPlatformFileDialogOptions::OpenFiles ? 1
                                                                              : 0;

    QEventLoop loop;
    PendingPicker picker;
    picker.loop = &loop;
    PickerState &state = pickerState();
    int code = 0;
    {
        QMutexLocker locker(&state.mutex);
        code = state.nextRequestCode;
        state.nextRequestCode = code >= 0x5fff ? 0x5000 : code + 1;
        state.pending.insert(code, &picker);
    }
    context.callMethod<void>("openNtDocuments", "(II[Ljava/lang/String;Ljava/lang/String;)V", static_cast<jint>(code),
                             mode, array, fileName.object<jstring>());
    env->DeleteLocalRef(array);
    env->DeleteLocalRef(stringClass);
    if (env.checkAndClearExceptions()) {
        QMutexLocker locker(&state.mutex);
        state.pending.remove(code);
        return false;
    }
    bool answered = false;
    {
        QMutexLocker locker(&state.mutex);
        answered = picker.answered;
    }
    // An answer that comes after this posts its quit to the loop, which handles it as it starts.
    if (!answered)
        loop.exec();
    QMutexLocker locker(&state.mutex);
    state.pending.remove(code);
    result->accepted = picker.accepted && !picker.uris.isEmpty();
    result->files = picker.uris;
    result->selectedNameFilter = filter;
    return true;
}
