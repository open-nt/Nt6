// MIT License - see LICENSE
//
// The activity of an Nt application on Android: a NativeActivity with a view that the on-screen keyboard can type
// into. NativeActivity's own view is not a text editor, so the system will not show a keyboard for it. The text and
// the keys that the keyboard produces go to the native code of Nt GUI.
package org.nt;

import android.app.Activity;
import android.app.NativeActivity;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.speech.RecognitionListener;
import android.speech.RecognizerIntent;
import android.speech.SpeechRecognizer;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import android.speech.tts.Voice;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.FrameLayout;

import java.util.ArrayList;
import java.util.Locale;
import java.util.Set;

public class NtActivity extends NativeActivity {
    // Registered by Nt GUI when the application starts.
    private static native void nativeText(String text);

    private static native void nativeKey(int action, int keyCode, int metaState);

    // The system bars or the keyboard changed the space that is left for the window.
    private static native void nativeInsetsChanged();

    // The answer to requestNtPermissions(); registered by Nt Core the first time the application asks for a permission.
    private static native void nativePermissionResult(int requestCode, String[] permissions, int[] grantResults);

    // A position from LocationManager for the Nt Positioning source with the given id; registered by Nt Positioning
    // when a source starts. Optional values are NaN when the fix lacks them.
    private static native void nativeLocation(long source, double latitude, double longitude, double altitude,
            float accuracy, float verticalAccuracy, float bearing, float speed, long time, boolean satellite);

    // What the text-to-speech engine with the given id of Nt TextToSpeech did (see NtTts); registered by Nt
    // TextToSpeech when an engine is made.
    private static native void nativeTtsEvent(long engine, int kind, String utterance, int start, int end);

    // What the speech recognizer with the given id of Nt TextToSpeech's QSpeechToText did (see NtStt); registered
    // when an engine is made.
    private static native void nativeSttEvent(long engine, int kind, String text, int code);

    // Nt Bluetooth: what NtBle's scan or GATT connection with the given id did (see NtBle).
    private static native void nativeBleEvent(long id, int kind, String a, String b, String c, byte[] value, int code);

    // The answer to openNtDocuments(): the content URIs that the user chose, or null if the picker was canceled or could
    // not be shown; registered by Nt GUI the first time a file dialog is shown.
    private static native void nativeDocumentsResult(int requestCode, String[] uris);

    private InputView inputView;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        inputView = new InputView(this);
        addContentView(inputView, new FrameLayout.LayoutParams(1, 1));
        getWindow().getDecorView().setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View view, WindowInsets insets) {
                nativeInsetsChanged();
                return view.onApplyWindowInsets(insets);
            }
        });
    }

    // Asks the user for Android permissions (QCoreApplication::requestPermission()); called from the application
    // thread through JNI. The answer comes to onRequestPermissionsResult().
    public void requestNtPermissions(final String[] permissions, final int requestCode) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                requestPermissions(permissions, requestCode);
            }
        });
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        try {
            nativePermissionResult(requestCode, permissions, grantResults);
        } catch (UnsatisfiedLinkError e) {
            // A request the application made itself, before Nt Core asked for anything: not Nt's to answer.
        }
    }

    // Shows the document picker of the system (the Storage Access Framework) for QFileDialog; called from the
    // application thread through JNI. mode 0 opens one document, 1 opens several and 2 creates one named fileName. An
    // empty mimeTypes allows any type. mode 3 chooses a directory, as a tree URI to which the application keeps access.
    // The answer comes to onActivityResult().
    public void openNtDocuments(final int requestCode, final int mode, final String[] mimeTypes, final String fileName) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (mode == 3) {
                    Intent tree = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                    tree.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                            | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                    try {
                        startActivityForResult(tree, requestCode);
                    } catch (ActivityNotFoundException e) {
                        deliverNtDocuments(requestCode, null);
                    }
                    return;
                }
                Intent intent = new Intent(mode == 2 ? Intent.ACTION_CREATE_DOCUMENT : Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                if (mimeTypes == null || mimeTypes.length == 0) {
                    intent.setType("*/*");
                } else if (mimeTypes.length == 1) {
                    intent.setType(mimeTypes[0]);
                } else {
                    intent.setType("*/*");
                    intent.putExtra(Intent.EXTRA_MIME_TYPES, mimeTypes);
                }
                if (mode == 1)
                    intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                if (mode == 2 && fileName != null && !fileName.isEmpty())
                    intent.putExtra(Intent.EXTRA_TITLE, fileName);
                try {
                    startActivityForResult(intent, requestCode);
                } catch (ActivityNotFoundException e) {
                    deliverNtDocuments(requestCode, null);
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        String[] uris = null;
        if (resultCode == Activity.RESULT_OK && data != null) {
            ClipData clip = data.getClipData();
            if (clip != null && clip.getItemCount() > 0) {
                uris = new String[clip.getItemCount()];
                for (int i = 0; i < uris.length; ++i)
                    uris[i] = clip.getItemAt(i).getUri().toString();
            } else if (data.getData() != null) {
                uris = new String[] {data.getData().toString()};
                if (DocumentsContract.isTreeUri(data.getData())) {
                    // A directory: keep access to it after the application restarts, as a stored path would.
                    try {
                        getContentResolver().takePersistableUriPermission(data.getData(),
                                Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                    } catch (SecurityException e) {
                        // The provider grants no lasting access; the URI works until the application stops.
                    }
                }
            }
        }
        deliverNtDocuments(requestCode, uris);
    }

    private static void deliverNtDocuments(int requestCode, String[] uris) {
        try {
            nativeDocumentsResult(requestCode, uris);
        } catch (UnsatisfiedLinkError e) {
            // A request the application made itself, before Nt GUI showed a file dialog: not Nt's to answer.
        }
    }

    // Starts location updates from the GPS and network providers for the Nt Positioning source with the given id, at
    // most every intervalMs, on the main looper; called from the application thread through JNI. Returns the listener
    // to give to stopNtLocation(), or null when no provider asked for is enabled or the permission is missing.
    public Object startNtLocation(final long source, long intervalMs, boolean satellite, boolean network) {
        LocationManager manager = (LocationManager) getSystemService(Context.LOCATION_SERVICE);
        if (manager == null)
            return null;
        LocationListener listener = new LocationListener() {
            @Override
            public void onLocationChanged(Location l) {
                deliverNtLocation(source, l);
            }

            @Override
            public void onStatusChanged(String provider, int status, Bundle extras) {
            }

            @Override
            public void onProviderEnabled(String provider) {
            }

            @Override
            public void onProviderDisabled(String provider) {
            }
        };
        boolean started = false;
        try {
            if (satellite && manager.isProviderEnabled(LocationManager.GPS_PROVIDER)) {
                manager.requestLocationUpdates(LocationManager.GPS_PROVIDER, intervalMs, 0.0f, listener,
                        Looper.getMainLooper());
                started = true;
            }
            if (network && manager.isProviderEnabled(LocationManager.NETWORK_PROVIDER)) {
                manager.requestLocationUpdates(LocationManager.NETWORK_PROVIDER, intervalMs, 0.0f, listener,
                        Looper.getMainLooper());
                started = true;
            }
        } catch (SecurityException e) {
            manager.removeUpdates(listener);
            return null;
        }
        return started ? listener : null;
    }

    // Stops the updates of a listener that startNtLocation() returned.
    public void stopNtLocation(Object listener) {
        LocationManager manager = (LocationManager) getSystemService(Context.LOCATION_SERVICE);
        if (manager != null && listener instanceof LocationListener)
            manager.removeUpdates((LocationListener) listener);
    }

    // Hands the newest fix that a provider kept to the source, as if it had just come; false when there is none.
    public boolean lastNtLocation(long source, boolean satelliteOnly) {
        LocationManager manager = (LocationManager) getSystemService(Context.LOCATION_SERVICE);
        if (manager == null)
            return false;
        Location best = null;
        try {
            for (String provider : manager.getProviders(true)) {
                if (satelliteOnly && !LocationManager.GPS_PROVIDER.equals(provider))
                    continue;
                Location l = manager.getLastKnownLocation(provider);
                if (l != null && (best == null || l.getTime() > best.getTime()))
                    best = l;
            }
        } catch (SecurityException e) {
            return false;
        }
        if (best == null)
            return false;
        deliverNtLocation(source, best);
        return true;
    }

    private static void deliverNtLocation(long source, Location l) {
        float verticalAccuracy = Float.NaN;
        if (android.os.Build.VERSION.SDK_INT >= 26 && l.hasVerticalAccuracy())
            verticalAccuracy = l.getVerticalAccuracyMeters();
        try {
            nativeLocation(source, l.getLatitude(), l.getLongitude(), l.hasAltitude() ? l.getAltitude() : Double.NaN,
                    l.hasAccuracy() ? l.getAccuracy() : Float.NaN, verticalAccuracy,
                    l.hasBearing() ? l.getBearing() : Float.NaN, l.hasSpeed() ? l.getSpeed() : Float.NaN, l.getTime(),
                    LocationManager.GPS_PROVIDER.equals(l.getProvider()));
        } catch (UnsatisfiedLinkError e) {
            // Nt Positioning is not in the application.
        }
    }

    // Makes the text-to-speech engine of Nt TextToSpeech with the given id; called from the application thread
    // through JNI. The engine starts in the background and says when it is ready with nativeTtsEvent().
    public Object createNtTts(long engine) {
        return new NtTts(this, engine);
    }

    // android.speech.tts.TextToSpeech for one QTextToSpeech. Its methods are called from the application thread;
    // the events come on threads of Android and go to nativeTtsEvent(): kind 0 when the engine is ready, 1 when it
    // failed to start (start is the status), 2 when a word from start to end is spoken, 3 when an utterance is done
    // and 4 when it failed (start is the error code).
    static final class NtTts extends UtteranceProgressListener implements TextToSpeech.OnInitListener {
        private final long engine;
        private final TextToSpeech tts;

        NtTts(Context context, long engine) {
            this.engine = engine;
            tts = new TextToSpeech(context, this);
            tts.setOnUtteranceProgressListener(this);
        }

        @Override
        public void onInit(int status) {
            event(status == TextToSpeech.SUCCESS ? 0 : 1, null, status, 0);
        }

        // The installed voices, one a line: name, BCP 47 language tag, and "network" or "local", by tabs.
        public String voices() {
            StringBuilder lines = new StringBuilder();
            try {
                Set<Voice> voices = tts.getVoices();
                if (voices == null)
                    return "";
                for (Voice v : voices) {
                    Set<String> features = v.getFeatures();
                    if (features != null && features.contains(TextToSpeech.Engine.KEY_FEATURE_NOT_INSTALLED))
                        continue;
                    lines.append(v.getName()).append('\t').append(v.getLocale().toLanguageTag()).append('\t')
                            .append(v.isNetworkConnectionRequired() ? "network" : "local").append('\n');
                }
            } catch (RuntimeException e) {
                // A broken engine: no voices.
            }
            return lines.toString();
        }

        // The name of the voice that speaks, or of the default voice, or "".
        public String voice() {
            try {
                Voice v = tts.getVoice();
                if (v == null)
                    v = tts.getDefaultVoice();
                return v == null ? "" : v.getName();
            } catch (RuntimeException e) {
                return "";
            }
        }

        public boolean setVoice(String name) {
            try {
                Set<Voice> voices = tts.getVoices();
                if (voices != null) {
                    for (Voice v : voices) {
                        if (v.getName().equals(name))
                            return tts.setVoice(v) == TextToSpeech.SUCCESS;
                    }
                }
            } catch (RuntimeException e) {
                // A broken engine: the voice is not set.
            }
            return false;
        }

        public boolean setLanguage(String tag) {
            return tts.setLanguage(Locale.forLanguageTag(tag)) >= TextToSpeech.LANG_AVAILABLE;
        }

        // Speaks text at once, dropping what was being spoken; rate and pitch are factors (1 is normal), volume is 0-1.
        public boolean speak(String text, String utterance, float rate, float pitch, float volume) {
            tts.setSpeechRate(rate);
            tts.setPitch(pitch);
            Bundle params = new Bundle();
            params.putFloat(TextToSpeech.Engine.KEY_PARAM_VOLUME, volume);
            return tts.speak(text, TextToSpeech.QUEUE_FLUSH, params, utterance) == TextToSpeech.SUCCESS;
        }

        public void stop() {
            tts.stop();
        }

        public void shutdown() {
            tts.shutdown();
        }

        @Override
        public void onStart(String utterance) {
        }

        @Override
        public void onDone(String utterance) {
            event(3, utterance, 0, 0);
        }

        @Override
        @SuppressWarnings("deprecation")
        public void onError(String utterance) {
            event(4, utterance, TextToSpeech.ERROR, 0);
        }

        @Override
        public void onError(String utterance, int errorCode) {
            event(4, utterance, errorCode, 0);
        }

        @Override
        public void onRangeStart(String utterance, int start, int end, int frame) {
            event(2, utterance, start, end);
        }

        private void event(int kind, String utterance, int start, int end) {
            try {
                nativeTtsEvent(engine, kind, utterance, start, end);
            } catch (UnsatisfiedLinkError e) {
                // Nt TextToSpeech is not in the application.
            }
        }
    }

    // Whether the system has a speech recognizer (android.speech.SpeechRecognizer); called through JNI.
    public boolean ntSpeechRecognitionAvailable() {
        return SpeechRecognizer.isRecognitionAvailable(this);
    }

    // Makes the speech recognizer of Nt TextToSpeech's QSpeechToText with the given id; called from the application
    // thread through JNI.
    public Object createNtStt(long engine) {
        return new NtStt(this, engine);
    }

    // android.speech.SpeechRecognizer for one QSpeechToText. SpeechRecognizer must be used on the main thread, so the
    // methods, called from the application thread, post there. The events go to nativeSttEvent(): kind 0 when the
    // recognizer listens, 1 when the speaker stopped, 2 with a partial result, 3 with the result ("" when nothing
    // was understood) and 4 when it failed (code is SpeechRecognizer's error).
    static final class NtStt implements RecognitionListener {
        private final long engine;
        private final Context context;
        private final Handler main = new Handler(Looper.getMainLooper());
        private SpeechRecognizer recognizer;
        private volatile String language = "";

        NtStt(Context context, long engine) {
            this.context = context;
            this.engine = engine;
        }

        public void setLanguage(String tag) {
            language = tag;
        }

        public void start() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    try {
                        if (recognizer == null) {
                            recognizer = SpeechRecognizer.createSpeechRecognizer(context);
                            recognizer.setRecognitionListener(NtStt.this);
                        }
                        Intent intent = new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH);
                        intent.putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL,
                                RecognizerIntent.LANGUAGE_MODEL_FREE_FORM);
                        intent.putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, true);
                        intent.putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1);
                        if (!language.isEmpty())
                            intent.putExtra(RecognizerIntent.EXTRA_LANGUAGE, language);
                        recognizer.startListening(intent);
                    } catch (RuntimeException e) {
                        event(4, e.toString(), SpeechRecognizer.ERROR_CLIENT);
                    }
                }
            });
        }

        public void stop() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    if (recognizer != null)
                        recognizer.stopListening();
                }
            });
        }

        public void cancel() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    if (recognizer != null)
                        recognizer.cancel();
                }
            });
        }

        public void destroy() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    if (recognizer != null) {
                        recognizer.destroy();
                        recognizer = null;
                    }
                }
            });
        }

        private static String first(Bundle results) {
            if (results == null)
                return "";
            ArrayList<String> words = results.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION);
            return words == null || words.isEmpty() || words.get(0) == null ? "" : words.get(0);
        }

        @Override
        public void onReadyForSpeech(Bundle params) {
            event(0, null, 0);
        }

        @Override
        public void onBeginningOfSpeech() {
        }

        @Override
        public void onRmsChanged(float rmsdB) {
        }

        @Override
        public void onBufferReceived(byte[] buffer) {
        }

        @Override
        public void onEndOfSpeech() {
            event(1, null, 0);
        }

        @Override
        public void onError(int error) {
            // Nothing said, or nothing understood: an empty result, not a failure.
            if (error == SpeechRecognizer.ERROR_NO_MATCH || error == SpeechRecognizer.ERROR_SPEECH_TIMEOUT)
                event(3, "", 0);
            else
                event(4, null, error);
        }

        @Override
        public void onResults(Bundle results) {
            event(3, first(results), 0);
        }

        @Override
        public void onPartialResults(Bundle partialResults) {
            String text = first(partialResults);
            if (!text.isEmpty())
                event(2, text, 0);
        }

        @Override
        public void onEvent(int eventType, Bundle params) {
        }

        private void event(int kind, String text, int code) {
            try {
                nativeSttEvent(engine, kind, text, code);
            } catch (UnsatisfiedLinkError e) {
                // Nt TextToSpeech is not in the application.
            }
        }
    }

    // Shows or hides the keyboard; called from the application thread through JNI.
    public void showNtInput(final boolean show) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
                if (imm == null)
                    return;
                if (show) {
                    inputView.requestFocus();
                    imm.showSoftInput(inputView, 0);
                } else {
                    imm.hideSoftInputFromWindow(inputView.getWindowToken(), 0);
                }
            }
        });
    }

    // What the widget with the focus takes, as Qt::InputMethodHints; called from the application thread through JNI.
    public void setNtInputHints(final int hints) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (inputView == null)
                    return;
                boolean other = inputTypeFor(hints) != inputTypeFor(inputView.hints);
                inputView.hints = hints;
                InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
                // A keyboard that is up asks again, and changes its keys.
                if (other && imm != null)
                    imm.restartInput(inputView);
            }
        });
    }

    // The kind of keyboard for the hints, the values of Qt::InputMethodHint, mapped as Qt does.
    private static int inputTypeFor(int hints) {
        final int hiddenText = 0x1;
        final int preferNumbers = 0x8;
        final int date = 0x80;
        final int time = 0x100;
        final int digitsOnly = 0x10000;
        final int formattedNumbersOnly = 0x20000;
        final int dialableCharactersOnly = 0x100000;
        final int emailCharactersOnly = 0x200000;
        final int urlCharactersOnly = 0x400000;
        final boolean hidden = (hints & hiddenText) != 0;
        if ((hints & dialableCharactersOnly) != 0)
            return InputType.TYPE_CLASS_PHONE;
        if ((hints & (preferNumbers | digitsOnly | formattedNumbersOnly)) != 0) {
            int type = InputType.TYPE_CLASS_NUMBER;
            if ((hints & formattedNumbersOnly) != 0)
                type |= InputType.TYPE_NUMBER_FLAG_SIGNED | InputType.TYPE_NUMBER_FLAG_DECIMAL;
            return hidden ? type | InputType.TYPE_NUMBER_VARIATION_PASSWORD : type;
        }
        if ((hints & (date | time)) != 0)
            return InputType.TYPE_CLASS_DATETIME
                    | ((hints & date) == 0 ? InputType.TYPE_DATETIME_VARIATION_TIME
                            : (hints & time) == 0 ? InputType.TYPE_DATETIME_VARIATION_DATE : 0);
        // Text, without suggestions or composing: the keyboard commits each character at once, which is what a widget
        // that has no input method events can take.
        final int text = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        if (hidden)
            return text | InputType.TYPE_TEXT_VARIATION_PASSWORD;
        if ((hints & emailCharactersOnly) != 0)
            return text | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS;
        if ((hints & urlCharactersOnly) != 0)
            return text | InputType.TYPE_TEXT_VARIATION_URI;
        return text | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD;
    }

    private static class InputView extends View {
        int hints; // read and written on the thread of the UI

        InputView(Context context) {
            super(context);
            setFocusable(true);
            setFocusableInTouchMode(true);
        }

        @Override
        public boolean onCheckIsTextEditor() {
            return true;
        }

        @Override
        public InputConnection onCreateInputConnection(EditorInfo info) {
            info.inputType = inputTypeFor(hints);
            info.imeOptions = EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI
                    | EditorInfo.IME_ACTION_NONE;
            return new BaseInputConnection(this, false) {
                @Override
                public boolean commitText(CharSequence text, int newCursorPosition) {
                    nativeText(text.toString());
                    return true;
                }

                @Override
                public boolean setComposingText(CharSequence text, int newCursorPosition) {
                    nativeText(text.toString());
                    return true;
                }

                @Override
                public boolean finishComposingText() {
                    return true;
                }

                @Override
                public boolean deleteSurroundingText(int before, int after) {
                    for (int i = 0; i < before; ++i) {
                        nativeKey(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL, 0);
                        nativeKey(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL, 0);
                    }
                    for (int i = 0; i < after; ++i) {
                        nativeKey(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_FORWARD_DEL, 0);
                        nativeKey(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_FORWARD_DEL, 0);
                    }
                    return true;
                }

                @Override
                public boolean sendKeyEvent(KeyEvent event) {
                    nativeKey(event.getAction(), event.getKeyCode(), event.getMetaState());
                    return true;
                }
            };
        }
    }
    // Makes the Bluetooth Low Energy helper of Nt Bluetooth with the given id; called from the application thread.
    public Object createNtBle(long id) {
        return new NtBle(this, id);
    }

    // android.bluetooth for one scan or one GATT connection of Nt Bluetooth. Calls come from the application thread;
    // the events go to nativeBleEvent(): 0 a device found (a address, b name, c service UUIDs, code RSSI), 1 the scan
    // failed (code: -1 Bluetooth off, -2 no adapter, -3 no permission, else ScanCallback's error), 10 connected,
    // 11 disconnected, 12 the connection failed (code: the GATT status, -1 off, -2 unknown device, -3 no permission),
    // 13 the services (a: lines "S uuid id primary", "C uuid id properties", "D uuid id"), 14 written, 15 read,
    // 16 changed, 17 notifications set (a characteristic, value the configuration), 18 descriptor written,
    // 19 descriptor read (a id, value, code the GATT status), 20 the MTU (code). Android runs one GATT request at a
    // time, so they wait in a queue.
    static final class NtBle {
        private static final java.util.UUID CCCD = java.util.UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
        private final long id;
        private final Context context;
        private final Handler main = new Handler(Looper.getMainLooper());
        private android.bluetooth.le.ScanCallback scanCallback;
        private android.bluetooth.BluetoothGatt gatt;
        private final ArrayList<android.bluetooth.BluetoothGattCharacteristic> characteristics = new ArrayList<>();
        private final ArrayList<android.bluetooth.BluetoothGattDescriptor> descriptors = new ArrayList<>();
        private final java.util.ArrayDeque<Runnable> queue = new java.util.ArrayDeque<>();
        private boolean busy;
        private String notifyId;
        private byte[] notifyValue;
        private boolean connected;

        NtBle(Context context, long id) {
            this.context = context;
            this.id = id;
        }

        private android.bluetooth.BluetoothAdapter adapter() {
            android.bluetooth.BluetoothManager manager =
                    (android.bluetooth.BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
            return manager == null ? null : manager.getAdapter();
        }

        public void startScan() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothAdapter a = adapter();
                    if (a == null) {
                        nativeBleEvent(id, 1, null, null, null, null, -2);
                        return;
                    }
                    try {
                        if (!a.isEnabled()) {
                            nativeBleEvent(id, 1, null, null, null, null, -1);
                            return;
                        }
                        android.bluetooth.le.BluetoothLeScanner scanner = a.getBluetoothLeScanner();
                        if (scanner == null) {
                            nativeBleEvent(id, 1, null, null, null, null, -1);
                            return;
                        }
                        scanCallback = new android.bluetooth.le.ScanCallback() {
                            @Override
                            public void onScanResult(int type, android.bluetooth.le.ScanResult result) {
                                found(result);
                            }

                            @Override
                            public void onBatchScanResults(java.util.List<android.bluetooth.le.ScanResult> results) {
                                for (android.bluetooth.le.ScanResult r : results)
                                    found(r);
                            }

                            @Override
                            public void onScanFailed(int errorCode) {
                                nativeBleEvent(id, 1, null, null, null, null, errorCode);
                            }
                        };
                        android.bluetooth.le.ScanSettings settings = new android.bluetooth.le.ScanSettings.Builder()
                                .setScanMode(android.bluetooth.le.ScanSettings.SCAN_MODE_LOW_LATENCY).build();
                        scanner.startScan(null, settings, scanCallback);
                    } catch (SecurityException e) {
                        nativeBleEvent(id, 1, null, null, null, null, -3);
                    }
                }
            });
        }

        private void found(android.bluetooth.le.ScanResult result) {
            String name = null;
            StringBuilder uuids = new StringBuilder();
            android.bluetooth.le.ScanRecord record = result.getScanRecord();
            if (record != null) {
                name = record.getDeviceName();
                java.util.List<android.os.ParcelUuid> list = record.getServiceUuids();
                if (list != null)
                    for (android.os.ParcelUuid u : list)
                        uuids.append(uuids.length() == 0 ? "" : ",").append(u.toString());
            }
            if (name == null) {
                try {
                    name = result.getDevice().getName();
                } catch (SecurityException e) {
                    name = null;
                }
            }
            nativeBleEvent(id, 0, result.getDevice().getAddress(), name, uuids.toString(), null, result.getRssi());
        }

        public void stopScan() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothAdapter a = adapter();
                    if (scanCallback == null || a == null)
                        return;
                    try {
                        android.bluetooth.le.BluetoothLeScanner scanner = a.getBluetoothLeScanner();
                        if (scanner != null)
                            scanner.stopScan(scanCallback);
                    } catch (SecurityException | IllegalStateException e) {
                        // Bluetooth went off or the permission went: the scan has stopped anyway.
                    }
                    scanCallback = null;
                }
            });
        }

        private final android.bluetooth.BluetoothGattCallback callback = new android.bluetooth.BluetoothGattCallback() {
            @Override
            public void onConnectionStateChange(android.bluetooth.BluetoothGatt g, int status, int state) {
                if (state == android.bluetooth.BluetoothProfile.STATE_CONNECTED) {
                    try {
                        if (g.requestMtu(247))
                            return;
                    } catch (SecurityException e) {
                        // No MTU then: report the connection.
                    }
                    connected = true;
                    nativeBleEvent(id, 10, null, null, null, null, 0);
                    return;
                }
                if (state == android.bluetooth.BluetoothProfile.STATE_DISCONNECTED) {
                    final boolean was = connected;
                    connected = false;
                    close();
                    nativeBleEvent(id, was ? 11 : 12, null, null, null, null, status);
                }
            }

            @Override
            public void onMtuChanged(android.bluetooth.BluetoothGatt g, int mtu, int status) {
                if (status == android.bluetooth.BluetoothGatt.GATT_SUCCESS)
                    nativeBleEvent(id, 20, null, null, null, null, mtu);
                if (!connected) {
                    connected = true;
                    nativeBleEvent(id, 10, null, null, null, null, 0);
                }
            }

            @Override
            public void onServicesDiscovered(android.bluetooth.BluetoothGatt g, int status) {
                StringBuilder tree = new StringBuilder();
                characteristics.clear();
                descriptors.clear();
                if (status == android.bluetooth.BluetoothGatt.GATT_SUCCESS) {
                    int s = 0;
                    for (android.bluetooth.BluetoothGattService service : g.getServices()) {
                        boolean primary = service.getType() == android.bluetooth.BluetoothGattService.SERVICE_TYPE_PRIMARY;
                        tree.append("S ").append(service.getUuid()).append(" s").append(s++).append(' ')
                                .append(primary ? 1 : 0).append('\n');
                        for (android.bluetooth.BluetoothGattCharacteristic c : service.getCharacteristics()) {
                            tree.append("C ").append(c.getUuid()).append(" c").append(characteristics.size()).append(' ')
                                    .append(c.getProperties()).append('\n');
                            characteristics.add(c);
                            for (android.bluetooth.BluetoothGattDescriptor d : c.getDescriptors()) {
                                tree.append("D ").append(d.getUuid()).append(" d").append(descriptors.size()).append('\n');
                                descriptors.add(d);
                            }
                        }
                    }
                }
                nativeBleEvent(id, 13, tree.toString(), null, null, null, status);
                next();
            }

            @Override
            public void onCharacteristicWrite(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattCharacteristic c, int status) {
                nativeBleEvent(id, 14, "c" + characteristics.indexOf(c), null, null, null, status);
                next();
            }

            @Override
            public void onCharacteristicRead(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattCharacteristic c, byte[] value, int status) {
                nativeBleEvent(id, 15, "c" + characteristics.indexOf(c), null, null, value, status);
                next();
            }

            @Override
            @SuppressWarnings("deprecation")
            public void onCharacteristicRead(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattCharacteristic c, int status) {
                onCharacteristicRead(g, c, c.getValue(), status);
            }

            @Override
            public void onCharacteristicChanged(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattCharacteristic c, byte[] value) {
                nativeBleEvent(id, 16, "c" + characteristics.indexOf(c), null, null, value, 0);
            }

            @Override
            @SuppressWarnings("deprecation")
            public void onCharacteristicChanged(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattCharacteristic c) {
                if (android.os.Build.VERSION.SDK_INT < 33)
                    onCharacteristicChanged(g, c, c.getValue());
            }

            @Override
            public void onDescriptorWrite(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattDescriptor d, int status) {
                if (notifyId != null && d.getUuid().equals(CCCD)) {
                    nativeBleEvent(id, 17, notifyId, null, null, notifyValue, status);
                    notifyId = null;
                } else {
                    nativeBleEvent(id, 18, "d" + descriptors.indexOf(d), null, null, null, status);
                }
                next();
            }

            @Override
            public void onDescriptorRead(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattDescriptor d, int status, byte[] value) {
                nativeBleEvent(id, 19, "d" + descriptors.indexOf(d), null, null, value, status);
                next();
            }

            @Override
            @SuppressWarnings("deprecation")
            public void onDescriptorRead(android.bluetooth.BluetoothGatt g,
                    android.bluetooth.BluetoothGattDescriptor d, int status) {
                onDescriptorRead(g, d, status, d.getValue());
            }
        };

        public void connect(final String address) {
            main.post(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothAdapter a = adapter();
                    if (a == null || !a.isEnabled()) {
                        nativeBleEvent(id, 12, null, null, null, null, -1);
                        return;
                    }
                    try {
                        android.bluetooth.BluetoothDevice device = a.getRemoteDevice(address);
                        gatt = device.connectGatt(context, false, callback,
                                android.bluetooth.BluetoothDevice.TRANSPORT_LE);
                        if (gatt == null)
                            nativeBleEvent(id, 12, null, null, null, null, -2);
                    } catch (IllegalArgumentException e) {
                        nativeBleEvent(id, 12, null, null, null, null, -2);
                    } catch (SecurityException e) {
                        nativeBleEvent(id, 12, null, null, null, null, -3);
                    }
                }
            });
        }

        public void disconnect() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    if (gatt == null)
                        return;
                    try {
                        gatt.disconnect();
                    } catch (SecurityException e) {
                        close();
                    }
                }
            });
        }

        // Closes the connection without telling the native side (it has gone).
        public void destroy() {
            main.post(new Runnable() {
                @Override
                public void run() {
                    stopScanNow();
                    if (gatt != null) {
                        try {
                            gatt.disconnect();
                        } catch (SecurityException e) {
                            // Closed below.
                        }
                    }
                    close();
                }
            });
        }

        private void stopScanNow() {
            android.bluetooth.BluetoothAdapter a = adapter();
            if (scanCallback == null || a == null)
                return;
            try {
                android.bluetooth.le.BluetoothLeScanner scanner = a.getBluetoothLeScanner();
                if (scanner != null)
                    scanner.stopScan(scanCallback);
            } catch (SecurityException | IllegalStateException e) {
                // Stopped anyway.
            }
            scanCallback = null;
        }

        private void close() {
            if (gatt != null) {
                try {
                    gatt.close();
                } catch (SecurityException e) {
                    // Nothing more to do.
                }
                gatt = null;
            }
            queue.clear();
            busy = false;
        }

        private void enqueue(Runnable op) {
            main.post(new Runnable() {
                @Override
                public void run() {
                    queue.add(op);
                    if (!busy)
                        next();
                }
            });
        }

        private void next() {
            busy = false;
            while (!queue.isEmpty() && !busy) {
                Runnable op = queue.poll();
                busy = true;
                op.run();
            }
        }

        private android.bluetooth.BluetoothGattCharacteristic characteristic(String cid) {
            int i = Integer.parseInt(cid.substring(1));
            return i >= 0 && i < characteristics.size() ? characteristics.get(i) : null;
        }

        private android.bluetooth.BluetoothGattDescriptor descriptor(String did) {
            int i = Integer.parseInt(did.substring(1));
            return i >= 0 && i < descriptors.size() ? descriptors.get(i) : null;
        }

        public void discoverServices() {
            enqueue(new Runnable() {
                @Override
                public void run() {
                    boolean ok = false;
                    try {
                        ok = gatt != null && gatt.discoverServices();
                    } catch (SecurityException e) {
                        ok = false;
                    }
                    if (!ok) {
                        nativeBleEvent(id, 13, "", null, null, null, -1);
                        busy = false;
                    }
                }
            });
        }

        @SuppressWarnings("deprecation")
        public void write(final String cid, final byte[] value, final boolean withResponse) {
            enqueue(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothGattCharacteristic c = characteristic(cid);
                    int type = withResponse ? android.bluetooth.BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                                            : android.bluetooth.BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE;
                    boolean ok = false;
                    try {
                        if (gatt != null && c != null) {
                            if (android.os.Build.VERSION.SDK_INT >= 33) {
                                ok = gatt.writeCharacteristic(c, value, type)
                                        == android.bluetooth.BluetoothStatusCodes.SUCCESS;
                            } else {
                                c.setWriteType(type);
                                c.setValue(value);
                                ok = gatt.writeCharacteristic(c);
                            }
                        }
                    } catch (SecurityException e) {
                        ok = false;
                    }
                    if (!ok) {
                        nativeBleEvent(id, 14, cid, null, null, null, -1);
                        busy = false;
                    }
                }
            });
        }

        public void read(final String cid) {
            enqueue(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothGattCharacteristic c = characteristic(cid);
                    boolean ok = false;
                    try {
                        ok = gatt != null && c != null && gatt.readCharacteristic(c);
                    } catch (SecurityException e) {
                        ok = false;
                    }
                    if (!ok) {
                        nativeBleEvent(id, 15, cid, null, null, null, -1);
                        busy = false;
                    }
                }
            });
        }

        @SuppressWarnings("deprecation")
        private boolean writeDescriptorNow(android.bluetooth.BluetoothGattDescriptor d, byte[] value) {
            if (android.os.Build.VERSION.SDK_INT >= 33)
                return gatt.writeDescriptor(d, value) == android.bluetooth.BluetoothStatusCodes.SUCCESS;
            d.setValue(value);
            return gatt.writeDescriptor(d);
        }

        public void setNotify(final String cid, final byte[] cccd) {
            enqueue(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothGattCharacteristic c = characteristic(cid);
                    boolean on = cccd.length > 0 && (cccd[0] & 0x03) != 0;
                    boolean ok = false;
                    try {
                        if (gatt != null && c != null && gatt.setCharacteristicNotification(c, on)) {
                            android.bluetooth.BluetoothGattDescriptor d = c.getDescriptor(CCCD);
                            if (d == null) {
                                nativeBleEvent(id, 17, cid, null, null, cccd, 0);
                                busy = false;
                                return;
                            }
                            notifyId = cid;
                            notifyValue = cccd;
                            ok = writeDescriptorNow(d, cccd);
                        }
                    } catch (SecurityException e) {
                        ok = false;
                    }
                    if (!ok) {
                        notifyId = null;
                        nativeBleEvent(id, 17, cid, null, null, cccd, -1);
                        busy = false;
                    }
                }
            });
        }

        public void writeDescriptor(final String did, final byte[] value) {
            enqueue(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothGattDescriptor d = descriptor(did);
                    boolean ok = false;
                    try {
                        ok = gatt != null && d != null && writeDescriptorNow(d, value);
                    } catch (SecurityException e) {
                        ok = false;
                    }
                    if (!ok) {
                        nativeBleEvent(id, 18, did, null, null, null, -1);
                        busy = false;
                    }
                }
            });
        }

        public void readDescriptor(final String did) {
            enqueue(new Runnable() {
                @Override
                public void run() {
                    android.bluetooth.BluetoothGattDescriptor d = descriptor(did);
                    boolean ok = false;
                    try {
                        ok = gatt != null && d != null && gatt.readDescriptor(d);
                    } catch (SecurityException e) {
                        ok = false;
                    }
                    if (!ok) {
                        nativeBleEvent(id, 19, did, null, null, null, -1);
                        busy = false;
                    }
                }
            });
        }
    }

    // Makes the Bluetooth Classic (RFCOMM) socket helper of Nt Bluetooth with the given id; called from the
    // application thread.
    public Object createNtRfcomm(long id) {
        return new NtRfcomm(this, id);
    }

    // One RFCOMM socket of Nt Bluetooth's QBluetoothSocket. Connecting and reading run on a thread of their own and
    // writes on another, in order. The events go to nativeBleEvent(): 30 connected, 31 data (value), 32 closed by the
    // other side, 33 the connection failed (code: -1 Bluetooth off, -2 unknown device, -3 no permission, -4 no such
    // service, -5 no answer; a the message), 34 written (code the bytes), 35 a write failed (a the message).
    static final class NtRfcomm {
        private final long id;
        private final Context context;
        private final java.util.concurrent.ExecutorService writer =
                java.util.concurrent.Executors.newSingleThreadExecutor();
        private volatile android.bluetooth.BluetoothSocket socket;
        private volatile boolean closed;

        NtRfcomm(Context context, long id) {
            this.context = context;
            this.id = id;
        }

        // Connects to the service with the given UUID, or to the channel when uuid is null.
        public void connect(final String address, final String uuid, final int channel) {
            new Thread(new Runnable() {
                @Override
                public void run() {
                    open(address, uuid, channel);
                }
            }, "NtRfcomm").start();
        }

        private void open(String address, String uuid, int channel) {
            android.bluetooth.BluetoothManager manager =
                    (android.bluetooth.BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
            android.bluetooth.BluetoothAdapter adapter = manager == null ? null : manager.getAdapter();
            android.bluetooth.BluetoothSocket s;
            try {
                if (adapter == null || !adapter.isEnabled()) {
                    failed(-1, null);
                    return;
                }
                android.bluetooth.BluetoothDevice device = adapter.getRemoteDevice(address);
                try {
                    adapter.cancelDiscovery(); // discovery slows connecting down
                } catch (SecurityException e) {
                    // Not allowed to scan: nothing to cancel.
                }
                if (uuid != null) {
                    s = device.createRfcommSocketToServiceRecord(java.util.UUID.fromString(uuid));
                } else {
                    // There is no public API for a channel without a service record.
                    s = (android.bluetooth.BluetoothSocket) device.getClass()
                            .getMethod("createRfcommSocket", int.class).invoke(device, channel);
                }
            } catch (IllegalArgumentException e) {
                failed(-2, e.getMessage());
                return;
            } catch (SecurityException e) {
                failed(-3, e.getMessage());
                return;
            } catch (Exception e) {
                failed(-5, e.getMessage());
                return;
            }
            socket = s;
            if (closed) {
                closeQuietly(s);
                return;
            }
            java.io.InputStream in;
            try {
                s.connect();
                in = s.getInputStream();
            } catch (SecurityException e) {
                closeQuietly(s);
                failed(-3, e.getMessage());
                return;
            } catch (java.io.IOException e) {
                closeQuietly(s);
                failed(uuid != null ? -4 : -5, e.getMessage());
                return;
            }
            if (closed)
                return;
            nativeBleEvent(id, 30, null, null, null, null, channel);
            byte[] buffer = new byte[1024];
            try {
                for (;;) {
                    int n = in.read(buffer);
                    if (n < 0)
                        break;
                    if (n > 0)
                        nativeBleEvent(id, 31, null, null, null, java.util.Arrays.copyOf(buffer, n), 0);
                }
            } catch (java.io.IOException e) {
                // Closed: below.
            }
            closeQuietly(s);
            if (!closed)
                nativeBleEvent(id, 32, null, null, null, null, 0);
        }

        public void write(final byte[] data) {
            final android.bluetooth.BluetoothSocket s = socket;
            if (s == null || closed)
                return;
            writer.execute(new Runnable() {
                @Override
                public void run() {
                    if (closed)
                        return;
                    try {
                        java.io.OutputStream out = s.getOutputStream();
                        out.write(data);
                        out.flush();
                        nativeBleEvent(id, 34, null, null, null, null, data.length);
                    } catch (java.io.IOException e) {
                        if (!closed)
                            nativeBleEvent(id, 35, e.getMessage(), null, null, null, 0);
                    }
                }
            });
        }

        // Closes the socket without telling the native side (it has gone, or closed it itself).
        public void destroy() {
            closed = true;
            writer.shutdownNow();
            android.bluetooth.BluetoothSocket s = socket;
            if (s != null)
                closeQuietly(s);
        }

        private void failed(int code, String message) {
            if (!closed)
                nativeBleEvent(id, 33, message, null, null, null, code);
        }

        private static void closeQuietly(android.bluetooth.BluetoothSocket s) {
            try {
                s.close();
            } catch (java.io.IOException e) {
                // Closed anyway.
            }
        }
    }
}
