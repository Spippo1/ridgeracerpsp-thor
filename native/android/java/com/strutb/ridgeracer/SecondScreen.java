/* SecondScreen.java: a window on the device's other screen (made for the AYN Thor's lower one). It is only a surface: the
 * game draws the race's display on it (src/race/Panel.c, "the second screen" in rdr_vulkan.c). It cannot have the focus,
 * so keys and controllers stay with the game's own window. */
package com.strutb.ridgeracer;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Point;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

final class SecondScreen extends Presentation implements SurfaceHolder.Callback {
    private SecondScreen(Context c, Display d) {
        super(c, d);
    }

    /* The screen the game is not on, or null. Of several (a television too) the smallest: the device's own. */
    @SuppressWarnings("deprecation")
    private static Display find(Activity a, Display mine) {
        Display best = null;
        long least = 0;
        for (Display d : a.getSystemService(DisplayManager.class).getDisplays()) {
            if (mine == null || d.getDisplayId() == mine.getDisplayId() || (d.getFlags() & Display.FLAG_PRIVATE) != 0)
                continue;
            Point p = new Point();
            d.getRealSize(p);
            long size = (long) p.x * p.y;
            if (best == null || size < least) {
                best = d;
                least = size;
            }
        }
        return best;
    }

    /* now, when it is still right for the screens there are; else a new one, or null without a second screen */
    static SecondScreen keep(SecondScreen now, Activity a, Display mine) {
        Display d = find(a, mine);
        if (now != null && d != null && now.isShowing() && now.getDisplay().getDisplayId() == d.getDisplayId())
            return now;
        close(now);
        if (d == null)
            return null;
        try {
            SecondScreen s = new SecondScreen(a, d);
            s.show();
            return s;
        } catch (RuntimeException e) {          /* it went away meanwhile */
            Log.w("ridgeracer", "second screen: " + e);
            return null;
        }
    }

    static void close(SecondScreen s) {
        if (s == null)
            return;
        try {
            s.dismiss();
        } catch (RuntimeException e) {
            Log.w("ridgeracer", "second screen: " + e);
        }
    }

    @Override
    @SuppressWarnings("deprecation")
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        /* (it takes touches, and does nothing with them: else they would reach what lies behind) */
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
            | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN
            | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        SurfaceView v = new SurfaceView(getContext());
        v.getHolder().addCallback(this);
        setContentView(v);
        setCancelable(false);
    }

    @Override
    public void surfaceCreated(SurfaceHolder h) {
    }

    @Override
    public void surfaceChanged(SurfaceHolder h, int format, int w, int height) {
        GameActivity.nativePanel(h.getSurface(), w, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder h) {
        GameActivity.nativePanel(null, 0, 0);   /* back when the renderer has let go of it */
    }
}
