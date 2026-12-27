// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors

package org.q20.keys;

import android.content.Context;
import android.hardware.display.DisplayManager;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.os.Parcel;
import android.os.RemoteException;
import android.util.Log;
import android.view.Display;

import java.io.File;

/**
 * Screen brightness on a phone whose kernel has no light for the screen (/sys/class/leds/lcd-backlight).
 *
 * The Q10 has an OLED panel without a backlight. Until the kernel can set the panel's own brightness, this class
 * follows the brightness the framework has chosen (the slider and automatic brightness alike) and lets
 * SurfaceFlinger darken the picture by a colour matrix. On an OLED that also lowers the light and the power.
 * The brightest setting is the brightness the panel was left with at boot, and there no matrix is set.
 *
 * SurfaceFlinger has one such matrix. Night light and "extra dim" write it too: the last writer wins.
 * With the light in the kernel (the Classic) nothing here runs.
 */
final class Dimmer implements DisplayManager.DisplayListener, Runnable {
    private static final String TAG = "Q20Dimmer";
    private static final File KERNEL_LIGHT = new File("/sys/class/leds/lcd-backlight/brightness");
    /** DisplayManager.EVENT_FLAG_DISPLAY_BRIGHTNESS (hidden). */
    private static final long EVENT_BRIGHTNESS = 1L << 3;
    /** ISurfaceComposer: debug transaction that sets the client colour matrix; allowed for the system uid. */
    private static final int SET_COLOR_MATRIX = 1015;
    /** The share of the light left at the lowest setting: dark, but never black. */
    private static final float LOWEST = 0.02f;
    private static final int STEP_MS = 32;

    private static Dimmer sInstance;

    private final Handler mHandler;
    private final Display mDisplay;
    private final IBinder mFlinger;
    private float mShown = 1;
    private float mWanted = 1;

    static void start(Context context) {
        if (sInstance != null || KERNEL_LIGHT.exists()) {
            return;
        }
        try {
            sInstance = new Dimmer(context);
        } catch (ReflectiveOperationException | RuntimeException e) {
            Log.e(TAG, "no brightness control", e);
        }
    }

    private Dimmer(Context context) throws ReflectiveOperationException {
        HandlerThread thread = new HandlerThread(TAG);
        thread.start();
        mHandler = new Handler(thread.getLooper());
        DisplayManager displays = context.getSystemService(DisplayManager.class);
        mDisplay = displays.getDisplay(Display.DEFAULT_DISPLAY);
        mFlinger = (IBinder) Class.forName("android.os.ServiceManager")
                .getMethod("getService", String.class).invoke(null, "SurfaceFlinger");
        DisplayManager.class.getMethod("registerDisplayListener", DisplayManager.DisplayListener.class,
                Handler.class, long.class).invoke(displays, this, mHandler, EVENT_BRIGHTNESS);
        mHandler.post(() -> onDisplayChanged(Display.DEFAULT_DISPLAY));
    }

    /** The factor for the colour values: light is about the value to the power of 2.2. */
    static float factor(float brightness) {
        float light = LOWEST + (1 - LOWEST) * Math.max(0, Math.min(1, brightness));
        return (float) Math.pow(light, 1 / 2.2);
    }

    @Override
    public void onDisplayChanged(int id) {
        if (id != Display.DEFAULT_DISPLAY) {
            return;
        }
        try {
            Object info = Display.class.getMethod("getBrightnessInfo").invoke(mDisplay);
            if (info == null) {
                return;
            }
            float brightness = info.getClass().getField("brightness").getFloat(info);
            if (!(brightness >= 0)) {           // off or not known (NaN): keep what is shown
                return;
            }
            mWanted = factor(brightness);
        } catch (ReflectiveOperationException e) {
            Log.w(TAG, "brightness", e);
            return;
        }
        mHandler.removeCallbacks(this);
        run();
    }

    /** One step towards the wanted factor, so that a change is not a jump. */
    @Override
    public void run() {
        float rest = mWanted - mShown;
        mShown = Math.abs(rest) < 0.015f ? mWanted : mShown + rest * 0.4f;
        show(mShown);
        if (mShown != mWanted) {
            mHandler.postDelayed(this, STEP_MS);
        }
    }

    private void show(float f) {
        Parcel data = Parcel.obtain();
        try {
            data.writeInterfaceToken("android.ui.ISurfaceComposer");
            if (f > 0.995f) {
                data.writeInt(0);
            } else {
                data.writeInt(1);
                for (int i = 0; i < 16; i++) {
                    data.writeFloat(i == 15 ? 1 : i % 5 == 0 ? f : 0);
                }
            }
            mFlinger.transact(SET_COLOR_MATRIX, data, null, 0);
        } catch (RemoteException | RuntimeException e) {
            Log.w(TAG, "matrix", e);
        } finally {
            data.recycle();
        }
    }

    @Override
    public void onDisplayAdded(int id) {
    }

    @Override
    public void onDisplayRemoved(int id) {
    }
}
