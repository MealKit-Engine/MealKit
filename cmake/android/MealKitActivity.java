// The one Java class of a MealKit APK (cmake/AndroidApk.cmake compiles it with the JDK's javac and d8). It is a NativeActivity
// that can ask the person for text: a native game has no keyboard, so while a text input widget is edited the engine
// (platform/android/Window.cpp) calls showTextInput, which shows a dialog with an EditText (the system keyboard and the IME,
// Korean included) and gives the answer back through nativeTextAnswer. It also asks for the microphone and has the voice that reads menus.
package com.mealkit;

import android.Manifest;
import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.DialogInterface;
import android.content.Context;
import android.content.pm.PackageManager;
import android.os.Build;
import android.speech.tts.TextToSpeech;
import android.text.InputFilter;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.TextView;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Locale;

public class MealKitActivity extends NativeActivity {
    // utf8: the text typed (ok) or empty (cancelled)
    private static native void nativeTextAnswer(byte[] utf8, boolean ok);

    // granted: the person's answer to the RECORD_AUDIO prompt (voice chat)
    private static native void nativeMicAnswer(boolean granted);

    private static final int MIC_REQUEST = 7301;
    private boolean answered;

    // current: the field's text (UTF-8); maxChars: its character limit (0 = none). Called from the game thread
    public void showTextInput(final byte[] current, final int maxChars) {
        final String initial = new String(current, StandardCharsets.UTF_8);
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final EditText edit = new EditText(MealKitActivity.this);
                edit.setSingleLine(true);
                edit.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
                if (maxChars > 0) edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(maxChars)});
                edit.setText(initial);
                edit.setSelection(initial.length());
                answered = false;
                final AlertDialog dialog = new AlertDialog.Builder(MealKitActivity.this)
                        .setView(edit)
                        .setPositiveButton(android.R.string.ok, new DialogInterface.OnClickListener() {
                            @Override
                            public void onClick(DialogInterface d, int which) {
                                answer(edit.getText().toString(), true);
                            }
                        })
                        .setNegativeButton(android.R.string.cancel, new DialogInterface.OnClickListener() {
                            @Override
                            public void onClick(DialogInterface d, int which) {
                                answer("", false);
                            }
                        })
                        .create();
                dialog.setOnCancelListener(new DialogInterface.OnCancelListener() { // back button, tap outside
                    @Override
                    public void onCancel(DialogInterface d) {
                        answer("", false);
                    }
                });
                edit.setOnEditorActionListener(new TextView.OnEditorActionListener() { // the keyboard's Done key
                    @Override
                    public boolean onEditorAction(TextView v, int actionId, KeyEvent event) {
                        if (actionId != EditorInfo.IME_ACTION_DONE) return false;
                        answer(edit.getText().toString(), true);
                        dialog.dismiss();
                        return true;
                    }
                });
                dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE);
                dialog.show();
                edit.requestFocus();
            }
        });
    }

    // The voice chat microphone (platform/android/Window.cpp microphonePermission). Before Android 6 the manifest alone grants it
    public boolean hasMicrophonePermission() {
        return Build.VERSION.SDK_INT < 23 || checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED;
    }

    // Shows the system prompt once; the answer arrives in onRequestPermissionsResult
    public void requestMicrophonePermission() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (hasMicrophonePermission()) nativeMicAnswer(true);
                else requestPermissions(new String[] {Manifest.permission.RECORD_AUDIO}, MIC_REQUEST);
            }
        });
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == MIC_REQUEST) nativeMicAnswer(grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED);
    }

    // The voice that reads the menus aloud (platform/android/Speech.cpp). It takes a moment to start: what is said until then waits
    private static final int VOICE_STARTING = 0, VOICE_READY = 1, VOICE_NONE = 2;
    private TextToSpeech voice;
    private int voiceState = VOICE_STARTING;
    private String voiceLanguage = "";
    private final ArrayList<String> waiting = new ArrayList<String>();

    // Called from the game thread. false: the phone has no voice
    public synchronized boolean speak(byte[] utf8, boolean now, String language, float rate) {
        final String text = new String(utf8, StandardCharsets.UTF_8);
        if (voice == null) {
            voice = new TextToSpeech(getApplicationContext(), new TextToSpeech.OnInitListener() {
                @Override
                public void onInit(int status) {
                    voiceStarted(status == TextToSpeech.SUCCESS);
                }
            });
        }
        if (voiceState == VOICE_NONE) return false;
        voice.setSpeechRate(rate);
        if (voiceState == VOICE_STARTING) {
            if (now) waiting.clear();
            waiting.add(text);
            voiceLanguage = language;
            return true;
        }
        if (!language.equals(voiceLanguage)) useLanguage(language);
        voice.speak(text, now ? TextToSpeech.QUEUE_FLUSH : TextToSpeech.QUEUE_ADD, null, "menu");
        return true;
    }

    private synchronized void voiceStarted(boolean ok) {
        voiceState = ok ? VOICE_READY : VOICE_NONE;
        if (ok) {
            useLanguage(voiceLanguage);
            for (String text : waiting) voice.speak(text, TextToSpeech.QUEUE_ADD, null, "menu");
        }
        waiting.clear();
    }

    private void useLanguage(String language) {
        voiceLanguage = language;
        final Locale locale = language.isEmpty() ? Locale.getDefault() : Locale.forLanguageTag(language);
        if (voice.isLanguageAvailable(locale) >= TextToSpeech.LANG_AVAILABLE) voice.setLanguage(locale);
    }

    public synchronized void stopSpeaking() {
        waiting.clear();
        if (voice != null && voiceState == VOICE_READY) voice.stop();
    }

    // TalkBack or another reader that explores by touch
    public boolean systemScreenReader() {
        final AccessibilityManager manager = (AccessibilityManager) getSystemService(Context.ACCESSIBILITY_SERVICE);
        return manager != null && manager.isEnabled() && manager.isTouchExplorationEnabled();
    }

    @Override
    protected void onDestroy() {
        synchronized (this) {
            if (voice != null) voice.shutdown();
            voice = null;
            voiceState = VOICE_STARTING;
        }
        super.onDestroy();
    }

    // Once per dialog: Done, OK, Cancel and dismissing can each arrive
    private void answer(String text, boolean ok) {
        if (answered) return;
        answered = true;
        nativeTextAnswer(text.getBytes(StandardCharsets.UTF_8), ok);
    }
}
