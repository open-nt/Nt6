// MIT License - see LICENSE
#pragma once

#include <jni.h>

namespace QtAndroidPrivate {

// Called by the entry point of the activity, on the UI thread, before main() runs: gives Nt Core the Java VM, the
// activity and the API level.
void initJni(JavaVM *vm, JNIEnv *env, jobject activity, int sdkVersion);

// Called on the UI thread when the application goes on without an activity (activity is null: context() becomes
// the application context) or a new activity takes over the running application.
void setActivity(JNIEnv *env, jobject activity);

} // namespace QtAndroidPrivate
