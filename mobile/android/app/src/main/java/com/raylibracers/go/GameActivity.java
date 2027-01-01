package com.raylibracers.go;

import android.app.ActivityManager;
import android.app.NativeActivity;
import android.content.Intent;
import android.content.IntentFilter;
import android.media.AudioAttributes;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.view.Display;
import android.view.View;
import android.view.WindowManager;

/** The game itself is native (libmain.so); this hides the system's bars, keeps the screen on and reads the temperature. */
public class GameActivity extends NativeActivity {
    @Override
    protected void onCreate(Bundle state) {
        hideBars();
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) hideBars();
    }

    /** The battery's temperature in tenths of a degree C, 0 if unknown (called from the game). */
    public int batteryTenths() {
        Intent i = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        return i == null ? 0 : i.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0);
    }

    /** Android's thermal status, 0 none .. 6 shutdown, -1 if unknown (called from the game). */
    public int thermalStatus() {
        if (Build.VERSION.SDK_INT < 29) return -1;
        PowerManager p = (PowerManager) getSystemService(POWER_SERVICE);
        return p == null ? -1 : p.getCurrentThermalStatus();
    }

    private Handler motorThread;
    private volatile Vibrator motor;
    private AudioAttributes asGame;

    /** A push of the phone's motor: milliseconds, strength 1..255 (called from the game, some times a second). */
    public void vibrate(final int ms, final int strength) {
        if (motorThread == null) {
            HandlerThread t = new HandlerThread("motor");
            t.start();
            motorThread = new Handler(t.getLooper());
            motor = (Vibrator) getSystemService(VIBRATOR_SERVICE);
            asGame = new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build();
        }
        if (motor == null) return;
        motorThread.post(new Runnable() {
            @Override
            public void run() {
                final Vibrator motor = GameActivity.this.motor;
                if (motor == null) return;
                try {
                    if (!motor.hasVibrator()) return;
                    if (Build.VERSION.SDK_INT >= 26) {
                        int s = motor.hasAmplitudeControl() ? Math.max(1, Math.min(255, strength)) : VibrationEffect.DEFAULT_AMPLITUDE;
                        motor.vibrate(VibrationEffect.createOneShot(Math.max(1, ms), s), asGame);
                    } else motor.vibrate(Math.max(1, ms), asGame);
                } catch (RuntimeException e) {
                    GameActivity.this.motor = null;  // (a phone that will not: the game goes on without)
                }
            }
        });
    }

    /** The screen's fastest refresh at the size it has now, in Hz (called from the game). */
    public int bestHz() {
        Display d = getWindowManager().getDefaultDisplay();
        Display.Mode now = d.getMode();
        float best = now.getRefreshRate();
        for (Display.Mode m : d.getSupportedModes())
            if (m.getPhysicalWidth() == now.getPhysicalWidth() && m.getPhysicalHeight() == now.getPhysicalHeight()) best = Math.max(best, m.getRefreshRate());
        return Math.round(best);
    }

    /** Maker and model, Android's version, memory, and whether it is charging (called from the game). No names or numbers of the owner's. */
    public String deviceInfo() {
        String maker = Build.MANUFACTURER, model = Build.MODEL;
        String s = (model.toLowerCase().startsWith(maker.toLowerCase()) ? model : maker.substring(0, 1).toUpperCase() + maker.substring(1) + " " + model)
            + ", Android " + Build.VERSION.RELEASE;
        ActivityManager.MemoryInfo m = new ActivityManager.MemoryInfo();
        ((ActivityManager) getSystemService(ACTIVITY_SERVICE)).getMemoryInfo(m);
        s += ", " + Math.round(Math.ceil(m.totalMem / 1073741824.0)) + " GB";
        Intent i = registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (i != null && i.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0) s += ", charging";
        return s;
    }

    /** Android's own sheet for sending a text on, by whatever the player picks there (called from the game). */
    public void shareText(final String text) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent i = new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text);
                startActivity(Intent.createChooser(i, null));
            }
        });
    }

    /** Ends the game and starts it again (called from the game). */
    public int restart() {
        startActivity(new Intent(this, RestartActivity.class).putExtra("pid", android.os.Process.myPid()).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        return 1;
    }

    private void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }
}
