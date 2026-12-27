/* StickLights.java: the lights round the sticks of the AYN handhelds (the Thor, the Odin 2).
 *
 * They are files of the kernel that only the system may write. The firmware has a service for its own tools,
 * PServerBinder, that runs a command for whoever asks; the commands here are made of numbers and of fixed text only. A
 * stick has two zones, and a zone takes "zone-red:green:blue:255". That much is known from Bifrost
 * (github.com/Pollux-MoonBench/Bifrost) and balatro-dualscreen; how the system keeps its own colours from command-panel
 * and StickLed. The code is this project's own.
 *
 * What the lights show cannot be read back. What they should show can: the system keeps it in its settings. It is read
 * before the first change, and a device that does not tell is left alone. How exactly the system makes the light of its
 * settings is its own affair, and in the dark the difference can be seen; so once the game is left, the system is asked to
 * switch its lights off and on, as its quick settings' tile does, and shows them itself. (The request is known from
 * better-dual-screen-assistant and command-panel.) */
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
    private static final String REQUEST = "com.ro.external.request.light.adj.action";   /* of the system: isShow */
    private static final int NONE = 0, READY = 1, UNTOLD = 2, COARSE = 3;       /* os_int.h, os_lights_can; lights.c */
    private static final int FEW = 16;          /* steps, of 255: too few to fade */
    private static final long SETTLE = 2500;    /* ms the system is given for its lights */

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
    private boolean ours, away = true, gone = true;
    private boolean touched;                            /* since the system last showed them itself */
    private long asked;                                 /* when it was asked to, ms; 0 never */
    private int wantLeft = -1, wantRight = -1;          /* the game's last word */
    private int shownLeft, shownRight;                  /* what is on them while they are ours, 0xRRGGBB */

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
        long wait;
        synchronized (this) {
            gone = false;
            wait = asked == 0 ? 0 : Math.max(asked + SETTLE - now(), 0);
        }
        work.postDelayed(this::learn, wait);
    }

    /* On the main thread, as it goes: the system's colours are on their way when this returns. */
    synchronized void leave() {
        gone = away = true;
        wantLeft = wantRight = -1;
        giveBack();
        askSystem();
    }

    private static long now() {
        return System.nanoTime() / 1000000 + 1;
    }

    int can() {
        return can;
    }

    /* From the game's thread. */
    void show(int left, int right) {
        if (service != null)
            work.post(() -> put(left, right));
    }

    private synchronized void put(int left, int right) {
        wantLeft = left;
        wantRight = right;
        if (left < 0) {
            giveBack();
            return;
        }
        if (away || can != READY && can != COARSE)
            return;
        left = steps(left);
        right = steps(right);
        boolean first = !ours;
        if (first) {
            ours = touched = true;
            for (int i = 0; i < 2; i++)
                if (off[i])
                    run("echo 1 > " + STICK[i] + "enable");
        }
        String command = (first || left != shownLeft ? light(0, left) : "") +
                         (first || right != shownRight ? light(1, right) : "");
        shownLeft = left;
        shownRight = right;
        if (!command.isEmpty())
            run(command);
    }

    /* The steps of a colour at full strength, at a part of it and at the system's level. Few steps turn an orange into a
       red; so a light is rather a little stronger than of another colour. */
    private int steps(int ssrrggbb) {
        int strength = ssrrggbb >> 24, most = Math.round(level * 255);
        if (strength == 0 || most == 0)
            return 0;
        int peak = Math.max(Math.round(strength * level * 2.55f), 1);
        while (peak < most && !(near(Color.red(ssrrggbb), peak) && near(Color.green(ssrrggbb), peak) &&
                                near(Color.blue(ssrrggbb), peak)))
            peak++;
        return at(Color.red(ssrrggbb), peak) << 16 | at(Color.green(ssrrggbb), peak) << 8 | at(Color.blue(ssrrggbb), peak);
    }

    private static int at(int part, int peak) {
        return Math.round(part * peak / 255f);
    }

    private static boolean near(int part, int peak) {
        return Math.abs(part * peak / 255f - at(part, peak)) <= 0.12f * peak;
    }

    private void giveBack() {
        if (!ours)
            return;
        ours = false;
        understand();                           /* they may have been changed over the game */
        run(light(0, system(0)) + light(1, system(1)));
        for (int i = 0; i < 2; i++)
            if (off[i])
                run("echo 0 > " + STICK[i] + "enable");
    }

    /* What the system should be showing, as near as its settings tell. */
    private int system(int i) {
        if (!lit[i])
            return 0;
        return (int)(Color.red(colour[i]) * level) << 16 | (int)(Color.green(colour[i]) * level) << 8 |
               (int)(Color.blue(colour[i]) * level);
    }

    /* Off and on again, by a program of the service's, which outlives the game. Only where all of them are on: else there
       is nothing to see, or the system might forget which one was not. */
    private void askSystem() {
        if (!touched)
            return;
        touched = false;
        if (!lit[0] || !lit[1] || !"1".equals(shown) && !"true".equals(shown))
            return;
        asked = now();
        String to = "cmd activity broadcast -f 0x10000000 -a " + REQUEST + " --ez isShow ", quiet = " >/dev/null 2>&1; ";
        String told = "case \"$(getprop " + SHOWN + ")\" in 1|true) ";
        run(told + to + "false" + quiet + "sleep 0.3; " + to + "true" + quiet + "sleep 0.4; " +
            told + ";; *) " + to + "true" + quiet + ";; esac;; " +
            "*) " + light(0, 0) + light(1, 0) + ";; esac");                 /* switched off over the game */
    }

    /* A stick's two zones. The level is in the colour; the fourth number does not dim. Several in one command, because
       each command starts a program. */
    private static String light(int stick, int rgb) {
        String colour = Color.red(rgb) + ":" + Color.green(rgb) + ":" + Color.blue(rgb) + ":255 > " + STICK[stick] +
                        "brightness; ";
        return "echo 1-" + colour + "echo 2-" + colour;
    }

    /* ---- what the system shows ---- */
    private void learn() {
        String c = ask(COLOURS), l = ask(LEVEL), e = ask(ENABLED), s = answer("getprop " + SHOWN);
        synchronized (this) {
            colours = c;
            levels = l;
            enabled = e;
            shown = s;
            if (gone)                           /* in the meantime: it comes again with the game */
                return;
            boolean told = understand();
            can = !told ? UNTOLD : Math.round(level * 255) < FEW ? COARSE : READY;
            away = false;
            Log.i(TAG, "stick lights: colours " + colours + ", level " + levels + ", enabled " + enabled + ", shown " +
                       shown + (told ? "" : ": not understood, they are left alone"));
            if (wantLeft >= 0)                  /* it has been driving already */
                put(wantLeft, wantRight);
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
