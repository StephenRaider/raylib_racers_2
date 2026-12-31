package com.raylibracers.go;

import android.app.NativeActivity;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.PowerManager;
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

    /** The screen's fastest refresh at the size it has now, in Hz (called from the game). */
    public int bestHz() {
        Display d = getWindowManager().getDefaultDisplay();
        Display.Mode now = d.getMode();
        float best = now.getRefreshRate();
        for (Display.Mode m : d.getSupportedModes())
            if (m.getPhysicalWidth() == now.getPhysicalWidth() && m.getPhysicalHeight() == now.getPhysicalHeight()) best = Math.max(best, m.getRefreshRate());
        return Math.round(best);
    }

    private void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }
}
