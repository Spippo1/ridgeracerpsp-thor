/* StickLights.java: the lights round the sticks of the AYN handhelds (the Thor, the Odin 2).
 *
 * They are files of the kernel that only the system may write. The firmware has a service for its own tools,
 * PServerBinder, that runs a command for whoever asks; the commands here are made of numbers and of fixed text only. A
 * stick has two zones, and a zone takes "zone-red:green:blue:255". That much is known from Bifrost
 * (github.com/Pollux-MoonBench/Bifrost) and balatro-dualscreen; how the system keeps its own colours from command-panel
 * and StickLed. The code is this project's own.
 *
 * What the lights show cannot be read back. What they should show can: the system keeps it in its settings. It is read
 * before the first change, and a device that does not tell is left alone. */
package com.strutb.ridgeracer;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Color;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.os.Parcel;
import android.provider.Settings;
import android.util.Log;
import java.nio.charset.StandardCharsets;

final class StickLights {
    private static final String TAG = "ridgeracer";
    private static final String[] STICK = { "/sys/class/sn3112l/led/", "/sys/class/sn3112r/led/" };
    private static final String COLOURS = "joystick_led_light_picker_color";    /* "#AARRGGBB,#AARRGGBB" */
    private static final String LEVEL = "led_light_brightness_percent";         /* 0 to 1 */
    private static final String ENABLED = "joystick_light_enabled";             /* "1,1" */
    private static final String SHOWN = "sys.light.curr.is.show";               /* a property: all of them on or off */
    private static final int NONE = 0, READY = 1, UNTOLD = 2;                   /* os_int.h, os_lights_can */

    private final Context context;
    private final IBinder service;
    private final Handler work;                 /* the service can take its time to answer */
    private volatile int can = NONE;

    /* the system's, under this object's lock; per stick */
    private final int[] colour = new int[2];
    private final boolean[] lit = new boolean[2];
    private final boolean[] off = new boolean[2];       /* by the settings, which turn the stick's enable file off with it */
    private float level;
    private String colours, levels, enabled, shown;     /* as last told */
    private boolean ours, away = true;

    StickLights(Context c) {
        context = c;
        service = find();
        if (service == null) {
            work = null;
            return;
        }
        HandlerThread t = new HandlerThread("lights");
        t.start();
        work = new Handler(t.getLooper());
    }

    /* On the main thread, as the game comes to the front. */
    void back() {
        if (service == null)
            return;
        synchronized (this) {
            away = false;
        }
        work.post(this::learn);
    }

    /* On the main thread, as it goes: the system's colours are on their way when this returns. */
    synchronized void leave() {
        away = true;
        giveBack();
    }

    int can() {
        return can;
    }

    /* From the game's thread. */
    void show(int rgb) {
        if (service != null)
            work.post(() -> put(rgb));
    }

    private synchronized void put(int rgb) {
        if (rgb < 0) {
            giveBack();
            return;
        }
        if (away || can != READY)
            return;
        if (!ours) {
            ours = true;
            for (int i = 0; i < 2; i++)
                if (off[i])
                    run("echo 1 > " + STICK[i] + "enable");
        }
        write(rgb, rgb);
    }

    private void giveBack() {
        if (!ours)
            return;
        ours = false;
        understand();                           /* they may have been changed over the game */
        write(lit[0] ? colour[0] : 0, lit[1] ? colour[1] : 0);
        for (int i = 0; i < 2; i++)
            if (off[i])
                run("echo 0 > " + STICK[i] + "enable");
    }

    /* Both sticks in one command: each starts a program. The level is in the colour; the fourth number does not dim. */
    private void write(int left, int right) {
        StringBuilder s = new StringBuilder(260);
        int[] rgb = { left, right };
        for (int i = 0; i < 2; i++)
            for (int zone = 1; zone <= 2; zone++)
                s.append(s.length() > 0 ? " && " : "").append("echo ").append(zone).append('-')
                    .append(at(Color.red(rgb[i]))).append(':').append(at(Color.green(rgb[i]))).append(':')
                    .append(at(Color.blue(rgb[i]))).append(":255 > ").append(STICK[i]).append("brightness");
        run(s.toString());
    }

    private int at(int part) {
        return Math.round(part * level);
    }

    /* ---- what the system shows ---- */
    private void learn() {
        String c = ask(COLOURS), l = ask(LEVEL), e = ask(ENABLED), s = answer("getprop " + SHOWN);
        synchronized (this) {
            colours = c;
            levels = l;
            enabled = e;
            shown = s;
            boolean told = understand();
            can = told ? READY : UNTOLD;
            Log.i(TAG, "stick lights: colours " + colours + ", level " + levels + ", enabled " + enabled + ", shown " +
                       shown + (told ? "" : ": not understood, they are left alone"));
        }
    }

    private String ask(String key) {
        String s = setting(key);
        return s != null ? s : answer("settings get system " + key);
    }

    private String setting(String key) {
        try {
            return Settings.System.getString(context.getContentResolver(), key);
        } catch (RuntimeException e) {          /* not for apps */
            return null;
        }
    }

    /* Makes colour, level and lit of the settings; those that apps may read are read anew. */
    private boolean understand() {
        String c = setting(COLOURS), l = setting(LEVEL), e = setting(ENABLED);
        if (c != null)
            colours = c;
        if (l != null)
            levels = l;
        if (e != null)
            enabled = e;
        if (colours == null || levels == null)
            return false;
        try {
            String[] each = colours.split(",");
            int first = parse(each[0]), second = each.length > 1 ? parse(each[1]) : first;
            float f = Float.parseFloat(levels.trim());
            if (!(f >= 0))
                return false;
            colour[0] = first;
            colour[1] = second;
            level = Math.min(f > 1 ? f / 100 : f, 1);
        } catch (IllegalArgumentException x) {
            return false;
        }
        String[] on = (enabled != null ? enabled : "1").split(",");
        boolean all = !"0".equals(shown) && !"false".equals(shown);
        for (int i = 0; i < 2; i++) {
            off[i] = "0".equals(on[Math.min(i, on.length - 1)].trim());
            lit[i] = all && !off[i];
        }
        return true;
    }

    private static int parse(String s) {
        s = s.trim();
        return s.startsWith("#") ? Color.parseColor(s) : (int)Long.parseLong(s);
    }

    /* ---- the service ---- */
    @SuppressLint({ "PrivateApi", "DiscouragedPrivateApi" })
    private static IBinder find() {
        try {
            return (IBinder)Class.forName("android.os.ServiceManager").getDeclaredMethod("getService", String.class)
                .invoke(null, "PServerBinder");
        } catch (ReflectiveOperationException | RuntimeException e) {
            return null;
        }
    }

    /* One after the other, without waiting. */
    private void run(String command) {
        Parcel in = Parcel.obtain();
        try {
            in.writeStringArray(new String[] { command, "1" });
            service.transact(0, in, null, IBinder.FLAG_ONEWAY);
        } catch (Exception e) {
            Log.w(TAG, "stick lights: " + e);
        } finally {
            in.recycle();
        }
    }

    /* What a command says, or null. */
    private String answer(String command) {
        Parcel in = Parcel.obtain(), out = Parcel.obtain();
        try {
            in.writeStringArray(new String[] { command, "1" });
            if (!service.transact(0, in, out, 0))
                return null;
            byte[] b = out.createByteArray();
            String s = b != null ? new String(b, StandardCharsets.UTF_8).trim() : "";
            return s.isEmpty() || s.equals("null") ? null : s;
        } catch (Exception e) {
            return null;
        } finally {
            in.recycle();
            out.recycle();
        }
    }
}
