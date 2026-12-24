# MIT License - see LICENSE
#
# Script mode: cmake -DNT_APK=... -DNT_LIBRARY=... -P NtAndroidApk.cmake
# Makes the signed APK of an application: its native library, loaded by org.nt.NtActivity (or a plain
# NativeActivity without a JDK), and any Java sources, permissions and <application> entries the application adds
# (NT_APP_CONFIG, written by nt_android_add_apk()), with its launcher icon if it has one (NT_ICON, or the resources of
# NT_APP_RESOURCES), its prebuilt libraries, its assets, and the Android libraries (AARs) and jars its Java uses. Run by the <target>_apk target of nt_android_add_apk().
# With NT_AAB it makes the Android App Bundle of the same application at that path instead (the <target>_aab target),
# signed with jarsigner rather than apksigner. NT_KEY_ALIAS names the key in NT_KEYSTORE to sign with, whose passwords
# are read from the environment (NT_ANDROID_KEYSTORE_PASSWORD, and NT_ANDROID_KEY_PASSWORD if the key has its own),
# never from the command line; without it the package is signed with the SDK's debug key.
#
# Included normally (by NtAndroid.cmake) it does nothing.

if(NOT CMAKE_SCRIPT_MODE_FILE)
    return()
endif()

foreach(var NT_APK NT_LIBRARY NT_LIBRARY_NAME NT_ABI NT_PACKAGE NT_LABEL NT_MIN_SDK NT_TARGET_SDK NT_BUILD_TOOLS
        NT_ANDROID_JAR NT_KEYSTORE NT_WORK)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "NtAndroidApk.cmake: ${var} is not set")
    endif()
endforeach()

set(NT_APP_ACTIVITY "")
set(NT_APP_PERMISSIONS "")
set(NT_APP_JAVA_SOURCES "")
set(NT_APP_MANIFEST_APPLICATION "")
set(NT_APP_EXTRA_LIBS "")
set(NT_APP_ASSETS "")
set(NT_APP_AARS "")
set(NT_APP_JARS "")
set(NT_APP_MANIFEST_REMOVE "")
if(DEFINED NT_APP_CONFIG AND EXISTS "${NT_APP_CONFIG}")
    include("${NT_APP_CONFIG}")
endif()

macro(_nt_run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "failed (${_result}): ${ARGN}\n${_out}")
    endif()
endmacro()

# The label and the version go into XML.
string(REPLACE "&" "&amp;" _label "${NT_LABEL}")
string(REPLACE "<" "&lt;" _label "${_label}")
string(REPLACE "\"" "&quot;" _label "${_label}")

# The Java part: org.nt.NtActivity, which gives the keyboard a view to type into. Without a JDK the application runs as a
# plain NativeActivity, which has no keyboard.
set(_nt_activity "android.app.NativeActivity")
set(_nt_has_code "false")
find_program(NT_JAVAC javac)
if(NT_JAVAC AND NT_ACTIVITY_SOURCE AND EXISTS "${NT_BUILD_TOOLS}/d8")
    set(_nt_java_ok TRUE)
else()
    set(_nt_java_ok FALSE)
    message(STATUS "No javac (or no source of NtActivity): ${NT_APK} has no on-screen keyboard")
endif()
# The application's own Java needs the compiler: without it the APK would start an activity it does not contain.
if(NOT _nt_java_ok AND (NT_APP_JAVA_SOURCES OR NT_APP_ACTIVITY OR NT_APP_AARS OR NT_APP_JARS))
    message(FATAL_ERROR "${NT_APK}: the application has Java sources, its own activity or Java libraries, which need "
        "javac and the d8 of the SDK build tools")
endif()
set(_nt_java_needed FALSE)
if(NT_APP_JAVA_SOURCES OR NT_APP_ACTIVITY OR NT_APP_AARS OR NT_APP_JARS)
    set(_nt_java_needed TRUE)
endif()

file(REMOVE_RECURSE "${NT_WORK}")
file(MAKE_DIRECTORY "${NT_WORK}/lib/${NT_ABI}")

# The Android libraries: each unpacked, for its classes (classes.jar and libs/*.jar), its resources (compiled here,
# linked below as overlays of the application's), its package (whose R class is made for it), its manifest, its
# native libraries and its assets.
set(_nt_jars ${NT_APP_JARS})
set(_nt_lib_manifests)
set(_nt_lib_resources)
set(_nt_lib_packages)
set(_nt_lib_assets)
set(_nt_index 0)
foreach(_aar IN LISTS NT_APP_AARS)
    if(NOT EXISTS "${_aar}")
        message(FATAL_ERROR "${NT_APK}: the library ${_aar} does not exist")
    endif()
    math(EXPR _nt_index "${_nt_index} + 1")
    set(_dir "${NT_WORK}/aar/${_nt_index}")
    file(ARCHIVE_EXTRACT INPUT "${_aar}" DESTINATION "${_dir}")
    if(EXISTS "${_dir}/classes.jar")
        list(APPEND _nt_jars "${_dir}/classes.jar")
    endif()
    file(GLOB _nt_lib_jars "${_dir}/libs/*.jar")
    list(APPEND _nt_jars ${_nt_lib_jars})
    if(EXISTS "${_dir}/AndroidManifest.xml")
        list(APPEND _nt_lib_manifests "${_dir}/AndroidManifest.xml")
        file(READ "${_dir}/AndroidManifest.xml" _nt_lib_manifest)
        if(_nt_lib_manifest MATCHES "package=\"([^\"]+)\"")
            list(APPEND _nt_lib_packages "${CMAKE_MATCH_1}")
        endif()
    endif()
    file(GLOB_RECURSE _nt_lib_res "${_dir}/res/*")
    if(_nt_lib_res)
        _nt_run("${NT_BUILD_TOOLS}/aapt2" compile --dir "${_dir}/res" -o "${NT_WORK}/aar/${_nt_index}.zip")
        list(APPEND _nt_lib_resources "${NT_WORK}/aar/${_nt_index}.zip")
    endif()
    file(GLOB _nt_lib_so "${_dir}/jni/${NT_ABI}/*.so")
    list(APPEND NT_APP_EXTRA_LIBS ${_nt_lib_so})
    if(IS_DIRECTORY "${_dir}/assets")
        list(APPEND _nt_lib_assets "${_dir}/assets")
    endif()
endforeach()
list(REMOVE_DUPLICATES _nt_lib_packages)
foreach(_jar IN LISTS NT_APP_JARS)
    if(NOT EXISTS "${_jar}")
        message(FATAL_ERROR "${NT_APK}: the jar ${_jar} does not exist")
    endif()
endforeach()
# A library's assets join the application's in one directory.
if(_nt_lib_assets)
    file(MAKE_DIRECTORY "${NT_WORK}/assets")
    foreach(_assets IN LISTS NT_APP_ASSETS _nt_lib_assets)
        file(COPY "${_assets}/" DESTINATION "${NT_WORK}/assets")
    endforeach()
    set(NT_APP_ASSETS "${NT_WORK}/assets")
endif()

# The activity, if the Java compiles (below): the application's, or NtActivity.
if(_nt_java_ok)
    set(_nt_activity "org.nt.NtActivity")
    if(NT_APP_ACTIVITY)
        set(_nt_activity "${NT_APP_ACTIVITY}")
    endif()
    set(_nt_has_code "true")
endif()

# Permissions: the network ones every Nt application has, then the application's, each once.
set(_nt_permissions android.permission.INTERNET android.permission.ACCESS_NETWORK_STATE
    android.permission.CHANGE_WIFI_MULTICAST_STATE ${NT_APP_PERMISSIONS})
list(REMOVE_DUPLICATES _nt_permissions)
set(_nt_permission_xml "")
foreach(_permission IN LISTS _nt_permissions)
    string(APPEND _nt_permission_xml "    <uses-permission android:name=\"${_permission}\"/>\n")
endforeach()
set(_nt_application_xml "")
if(NT_APP_MANIFEST_APPLICATION)
    file(READ "${NT_APP_MANIFEST_APPLICATION}" _nt_application_xml)
endif()

# The launcher icon, if the application has one: a PNG, compiled as the resource @mipmap/ic_launcher. It is filed
# as extra-extra-extra-high density, so that it is scaled down rather than up.
set(_nt_icon_attribute "")
set(_nt_resources)
if(NT_ICON)
    if(NOT EXISTS "${NT_ICON}")
        message(FATAL_ERROR "${NT_APK}: the icon ${NT_ICON} does not exist")
    endif()
    file(MAKE_DIRECTORY "${NT_WORK}/res/mipmap-xxxhdpi" "${NT_WORK}/compiled")
    configure_file("${NT_ICON}" "${NT_WORK}/res/mipmap-xxxhdpi/ic_launcher.png" COPYONLY)
    _nt_run("${NT_BUILD_TOOLS}/aapt2" compile -o "${NT_WORK}/compiled"
        "${NT_WORK}/res/mipmap-xxxhdpi/ic_launcher.png")
    file(GLOB _nt_resources "${NT_WORK}/compiled/*.flat")
    set(_nt_icon_attribute " android:icon=\"@mipmap/ic_launcher\"")
endif()

# The application's own res/ directory, if it has one, compiled into one archive of flat resources. Its launcher
# icon, round icon included, comes from mipmap*/ic_launcher.* and mipmap*/ic_launcher_round.*.
if(NT_APP_RESOURCES)
    file(REMOVE "${NT_WORK}/resources.zip")
    _nt_run("${NT_BUILD_TOOLS}/aapt2" compile --dir "${NT_APP_RESOURCES}" -o "${NT_WORK}/resources.zip")
    list(APPEND _nt_resources "${NT_WORK}/resources.zip")
    file(GLOB _nt_launcher RELATIVE "${NT_APP_RESOURCES}" "${NT_APP_RESOURCES}/mipmap*/ic_launcher.*")
    file(GLOB _nt_launcher_round RELATIVE "${NT_APP_RESOURCES}" "${NT_APP_RESOURCES}/mipmap*/ic_launcher_round.*")
    if(_nt_launcher)
        string(APPEND _nt_icon_attribute " android:icon=\"@mipmap/ic_launcher\"")
    endif()
    if(_nt_launcher_round)
        string(APPEND _nt_icon_attribute " android:roundIcon=\"@mipmap/ic_launcher_round\"")
    endif()
endif()

# The <queries> entries let Nt TextToSpeech see the text-to-speech engines and the speech recognizers (QSpeechToText),
# which Android 11 and later hide otherwise.
# The manifest, written again if the Java does not compile after all; the libraries' manifests are merged into it.
macro(_nt_write_manifest)
file(WRITE "${NT_WORK}/AndroidManifest.base.xml" "<?xml version=\"1.0\" encoding=\"utf-8\"?>
<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\"
    package=\"${NT_PACKAGE}\"
    android:versionCode=\"${NT_VERSION_CODE}\"
    android:versionName=\"${NT_VERSION_NAME}\">
    <uses-sdk android:minSdkVersion=\"${NT_MIN_SDK}\" android:targetSdkVersion=\"${NT_TARGET_SDK}\"/>
${_nt_permission_xml}    <queries>
        <intent>
            <action android:name=\"android.intent.action.TTS_SERVICE\"/>
        </intent>
        <intent>
            <action android:name=\"android.speech.RecognitionService\"/>
        </intent>
    </queries>
    <application android:label=\"${_label}\"${_nt_icon_attribute} android:hasCode=\"${_nt_has_code}\" android:extractNativeLibs=\"true\">
        <activity android:name=\"${_nt_activity}\"
            android:label=\"${_label}\"
            android:exported=\"true\"
            android:launchMode=\"singleTask\"
            android:configChanges=\"orientation|keyboardHidden|keyboard|screenSize|smallestScreenSize|screenLayout|density|uiMode|navigation\">
            <meta-data android:name=\"android.app.lib_name\" android:value=\"${NT_LIBRARY_NAME}\"/>
            <intent-filter>
                <action android:name=\"android.intent.action.MAIN\"/>
                <category android:name=\"android.intent.category.LAUNCHER\"/>
            </intent-filter>
        </activity>
${_nt_application_xml}    </application>
</manifest>
")
    if(_nt_lib_manifests OR NT_APP_MANIFEST_REMOVE)
        get_filename_component(_nt_jdk_bin "${NT_JAVAC}" DIRECTORY)
        set(_nt_remove_args)
        foreach(_name IN LISTS NT_APP_MANIFEST_REMOVE)
            list(APPEND _nt_remove_args --remove "${_name}")
        endforeach()
        _nt_run("${_nt_jdk_bin}/java" "${NT_MANIFEST_MERGE}" "${NT_WORK}/AndroidManifest.xml"
            "${NT_WORK}/AndroidManifest.base.xml" "${NT_PACKAGE}" ${_nt_remove_args} ${_nt_lib_manifests})
    else()
        file(RENAME "${NT_WORK}/AndroidManifest.base.xml" "${NT_WORK}/AndroidManifest.xml")
    endif()
endmacro()
_nt_write_manifest()
file(COPY "${NT_LIBRARY}" DESTINATION "${NT_WORK}/lib/${NT_ABI}")
# Outside a Debug build the library goes in without its debugging information, which can be most of its size.
if(NT_STRIP)
    get_filename_component(_nt_library_copy "${NT_LIBRARY}" NAME)
    _nt_run("${NT_STRIP}" --strip-unneeded "${NT_WORK}/lib/${NT_ABI}/${_nt_library_copy}")
endif()

set(_aapt2 "${NT_BUILD_TOOLS}/aapt2")
set(_aapt "${NT_BUILD_TOOLS}/aapt")
# Assets are stored uncompressed, so that QFile maps them rather than inflating them into memory.
set(_nt_asset_options)
if(NT_APP_ASSETS)
    set(_nt_asset_options -A "${NT_APP_ASSETS}" --no-compress)
endif()
# The libraries' resources are overlays, so the application's own win; with libraries, the R class of the
# application and of each library is made for the Java.
set(_nt_link_options)
foreach(_res IN LISTS _nt_lib_resources)
    list(APPEND _nt_link_options -R "${_res}")
endforeach()
if(_nt_lib_resources)
    list(APPEND _nt_link_options --auto-add-overlay)
endif()
if(NT_APP_AARS)
    file(MAKE_DIRECTORY "${NT_WORK}/gen")
    list(APPEND _nt_link_options --java "${NT_WORK}/gen")
    if(_nt_lib_packages)
        list(JOIN _nt_lib_packages ":" _nt_extra_packages)
        list(APPEND _nt_link_options --extra-packages "${_nt_extra_packages}")
    endif()
endif()
macro(_nt_link)
    file(REMOVE "${NT_WORK}/base.apk")
    _nt_run("${_aapt2}" link -o "${NT_WORK}/base.apk" -I "${NT_ANDROID_JAR}" --manifest "${NT_WORK}/AndroidManifest.xml"
        --min-sdk-version ${NT_MIN_SDK} --target-sdk-version ${NT_TARGET_SDK} ${_nt_asset_options} ${_nt_resources}
        ${_nt_link_options})
endmacro()
_nt_link()

# The Java: NtActivity, the application's sources and the R classes, compiled against android.jar and the libraries,
# then dexed with the libraries (into classes.dex, classes2.dex, ... as the methods need).
if(_nt_java_ok)
    file(MAKE_DIRECTORY "${NT_WORK}/classes" "${NT_WORK}/dex")
    file(GLOB_RECURSE _nt_generated "${NT_WORK}/gen/*.java")
    set(_nt_classpath "${NT_ANDROID_JAR}" ${_nt_jars})
    if(CMAKE_HOST_WIN32)
        list(JOIN _nt_classpath ";" _nt_classpath)
    else()
        list(JOIN _nt_classpath ":" _nt_classpath)
    endif()
    execute_process(COMMAND "${NT_JAVAC}" -source 8 -target 8 -Xlint:-options -classpath "${_nt_classpath}"
            -d "${NT_WORK}/classes" "${NT_ACTIVITY_SOURCE}" ${NT_APP_JAVA_SOURCES} ${_nt_generated}
        RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    if(_result EQUAL 0)
        file(GLOB_RECURSE _nt_classes "${NT_WORK}/classes/*.class")
        execute_process(COMMAND "${NT_BUILD_TOOLS}/d8" --min-api ${NT_MIN_SDK} --lib "${NT_ANDROID_JAR}"
                --output "${NT_WORK}/dex" ${_nt_classes} ${_nt_jars}
            RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    endif()
    if(NOT _result EQUAL 0 OR NOT EXISTS "${NT_WORK}/dex/classes.dex")
        if(_nt_java_needed)
            message(FATAL_ERROR "The Java of ${NT_APK} could not be compiled:\n${_out}")
        endif()
        message(WARNING "NtActivity could not be compiled; ${NT_APK} has no on-screen keyboard:\n${_out}")
        set(_nt_activity "android.app.NativeActivity")
        set(_nt_has_code "false")
        _nt_write_manifest()
        _nt_link()
    endif()
endif()
get_filename_component(_library_file "${NT_LIBRARY}" NAME)
set(_nt_library_entries "lib/${NT_ABI}/${_library_file}")
foreach(_extra IN LISTS NT_APP_EXTRA_LIBS)
    if(NOT EXISTS "${_extra}")
        message(FATAL_ERROR "${NT_APK}: the extra library ${_extra} does not exist")
    endif()
    # The library goes in under its SONAME, which is what the application's library names as needed: a prebuilt
    # libtensorflowlite_c.so, for one, calls itself libtensorflowlite_jni.so.
    get_filename_component(_extra_file "${_extra}" NAME)
    if(NT_READELF)
        execute_process(COMMAND "${NT_READELF}" -d "${_extra}" OUTPUT_VARIABLE _nt_dynamic ERROR_QUIET)
        if(_nt_dynamic MATCHES "\\(SONAME\\)[^[]*\\[([^]]+)\\]")
            set(_extra_file "${CMAKE_MATCH_1}")
        endif()
    endif()
    configure_file("${_extra}" "${NT_WORK}/lib/${NT_ABI}/${_extra_file}" COPYONLY)
    list(APPEND _nt_library_entries "lib/${NT_ABI}/${_extra_file}")
endforeach()
execute_process(COMMAND "${_aapt}" add base.apk ${_nt_library_entries}
    WORKING_DIRECTORY "${NT_WORK}" RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
if(NOT _result EQUAL 0)
    message(FATAL_ERROR "aapt add failed:\n${_out}")
endif()
if(_nt_has_code)
    file(GLOB _nt_dex RELATIVE "${NT_WORK}/dex" "${NT_WORK}/dex/classes*.dex")
    execute_process(COMMAND "${_aapt}" add "${NT_WORK}/base.apk" ${_nt_dex}
        WORKING_DIRECTORY "${NT_WORK}/dex" RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "aapt add ${_nt_dex} failed:\n${_out}")
    endif()
endif()
# The bundle: the manifest, the resource table and the resources linked again in protocol buffer form, then put with
# the dex files and the native libraries into the layout of a bundle's base module by NtBundle.java.
if(NT_AAB)
    file(REMOVE "${NT_WORK}/proto.zip")
    _nt_run("${_aapt2}" link --proto-format -o "${NT_WORK}/proto.zip" -I "${NT_ANDROID_JAR}"
        --manifest "${NT_WORK}/AndroidManifest.xml" --min-sdk-version ${NT_MIN_SDK} --target-sdk-version ${NT_TARGET_SDK}
        ${_nt_asset_options} ${_nt_resources} ${_nt_link_options})
    if(NT_JAVAC)
        get_filename_component(_nt_jdk_bin "${NT_JAVAC}" DIRECTORY)
        set(_nt_java "${_nt_jdk_bin}/java")
    else()
        find_program(_nt_java java)
    endif()
    if(NOT _nt_java OR NOT EXISTS "${NT_BUNDLE_TOOL}")
        message(FATAL_ERROR "${NT_AAB}: a bundle needs java (a JDK) and NtBundle.java (NT_BUNDLE_TOOL)")
    endif()
    _nt_run("${_nt_java}" "${NT_BUNDLE_TOOL}" "${NT_WORK}/unsigned.aab" "${NT_WORK}/proto.zip" "${NT_WORK}/dex"
        "${NT_WORK}/lib")
else()
    file(REMOVE "${NT_WORK}/aligned.apk")
    _nt_run("${NT_BUILD_TOOLS}/zipalign" -f -p 4 "${NT_WORK}/base.apk" "${NT_WORK}/aligned.apk")
endif()

# The application's own key (NT_KEY_ALIAS). Its passwords come from the environment, so that they are in no command
# line, cache or log.
if(NT_KEY_ALIAS)
    if(NOT EXISTS "${NT_KEYSTORE}")
        message(FATAL_ERROR "The keystore ${NT_KEYSTORE} does not exist")
    endif()
    if("$ENV{NT_ANDROID_KEYSTORE_PASSWORD}" STREQUAL "")
        message(FATAL_ERROR "Signing with ${NT_KEY_ALIAS} of ${NT_KEYSTORE}: set NT_ANDROID_KEYSTORE_PASSWORD (and "
            "NT_ANDROID_KEY_PASSWORD if the key has a password of its own) in the environment of the build")
    endif()
    set(_nt_key_env NT_ANDROID_KEYSTORE_PASSWORD)
    if(NOT "$ENV{NT_ANDROID_KEY_PASSWORD}" STREQUAL "")
        set(_nt_key_env NT_ANDROID_KEY_PASSWORD)
    endif()
    if(NT_AAB)
        find_program(NT_JARSIGNER jarsigner REQUIRED)
        file(REMOVE "${NT_AAB}")
        _nt_run("${NT_JARSIGNER}" -keystore "${NT_KEYSTORE}" -storepass:env NT_ANDROID_KEYSTORE_PASSWORD
            -keypass:env ${_nt_key_env} -sigalg SHA256withRSA -digestalg SHA-256 -signedjar "${NT_AAB}"
            "${NT_WORK}/unsigned.aab" "${NT_KEY_ALIAS}")
        message(STATUS "Made ${NT_AAB}")
    else()
        file(REMOVE "${NT_APK}")
        _nt_run("${NT_BUILD_TOOLS}/apksigner" sign --ks "${NT_KEYSTORE}" --ks-pass env:NT_ANDROID_KEYSTORE_PASSWORD
            --key-pass env:${_nt_key_env} --ks-key-alias "${NT_KEY_ALIAS}" --out "${NT_APK}" "${NT_WORK}/aligned.apk")
        message(STATUS "Made ${NT_APK}")
    endif()
    return()
endif()


# The debug key of the SDK, made on first use. Packages built at once take turns: keytool writes the keystore in place,
# so one that only waited for the file to exist could sign with half of it. It is made under a temporary name and
# renamed into place, so that nothing else that reads it meanwhile sees half of it either.
get_filename_component(_key_dir "${NT_KEYSTORE}" DIRECTORY)
file(MAKE_DIRECTORY "${_key_dir}")
file(LOCK "${NT_KEYSTORE}.lock" GUARD PROCESS TIMEOUT 300 RESULT_VARIABLE _locked)
if(NOT _locked EQUAL 0)
    message(FATAL_ERROR "cannot lock ${NT_KEYSTORE}.lock: ${_locked}")
endif()
if(NOT EXISTS "${NT_KEYSTORE}")
    find_program(NT_KEYTOOL keytool REQUIRED)
    string(RANDOM LENGTH 8 _suffix)
    set(_new_key "${NT_KEYSTORE}.${_suffix}.tmp")
    execute_process(COMMAND "${NT_KEYTOOL}" -genkeypair -keystore "${_new_key}" -storetype PKCS12 -storepass android
        -keypass android -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000
        -dname "CN=Android Debug,O=Android,C=US"
        RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    if(NOT _result EQUAL 0)
        file(REMOVE "${_new_key}")
        file(LOCK "${NT_KEYSTORE}.lock" RELEASE)
        message(FATAL_ERROR "failed (${_result}): keytool -genkeypair\n${_out}")
    endif()
    file(RENAME "${_new_key}" "${NT_KEYSTORE}")
endif()
file(LOCK "${NT_KEYSTORE}.lock" RELEASE)
if(NT_AAB)
    # Google Play refuses a bundle signed with a debug key: this one is for bundletool and testing.
    find_program(NT_JARSIGNER jarsigner REQUIRED)
    file(REMOVE "${NT_AAB}")
    _nt_run("${NT_JARSIGNER}" -keystore "${NT_KEYSTORE}" -storepass android -keypass android -sigalg SHA256withRSA
        -digestalg SHA-256 -signedjar "${NT_AAB}" "${NT_WORK}/unsigned.aab" androiddebugkey)
    message(STATUS "Made ${NT_AAB}, signed with the debug key; Google Play takes only a bundle signed with the "
        "application's upload key (KEYSTORE and KEY_ALIAS of nt_android_add_apk())")
else()
    file(REMOVE "${NT_APK}")
    _nt_run("${NT_BUILD_TOOLS}/apksigner" sign --ks "${NT_KEYSTORE}" --ks-pass pass:android --key-pass pass:android
        --ks-key-alias androiddebugkey --out "${NT_APK}" "${NT_WORK}/aligned.apk")
    message(STATUS "Made ${NT_APK}")
endif()
