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
}
