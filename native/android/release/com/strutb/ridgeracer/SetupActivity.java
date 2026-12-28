/* SetupActivity.java: the first launch's screens on Android; the work is setup/setup.c (setup_android.c).
 *
 *   1 the image of the player's disc, chosen in the system's file browser, checked by MD5
 *   2 the data made from it, with progress
 *   3 ready: the image can be put away; Play
 *
 * After an update there is only 2, and the game starts by itself. This is a process of its own (the manifest), and the
 * game starts in a fresh one. */
package com.strutb.ridgeracer;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public final class SetupActivity extends Activity {
    private static final int ASK_TITLE = 0, ASK_TEXT = 1, WORK_TITLE = 2, AGAIN_TITLE = 3, DONE_TITLE = 4, DONE_TEXT = 5, FAIL_TITLE = 6,
            DISC_TITLE = 7, DISC_MD5 = 8;           /* words() */
    private static final int STACK = 16 << 20;      /* setup.h: SETUP_STACK */

    private static SetupActivity shown;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private Uri uri;                                /* the disc image chosen */
    private ParcelFileDescriptor file;
    private String name = "", said = "No file chosen";
    private boolean checking, ok;
    private int asked;                              /* which choice the check under way is of */
    private TextView line;
    private Button go, stop;
    private ProgressBar bar;
    private TextView status;
    private boolean working, stopping;
    private int why;                                /* LaunchActivity.look */
    private String[] words;

    static { System.loadLibrary("ridgeracer"); }

    /* setup_android.c */
    private static native String[] words();
    /* { "1" when it can be used, "1" when its MD5 is the one expected, that MD5, a note } */
    private static native String[] check(String path);
    private static native void drop(boolean on);
    /* null when done, else why not */
    private static native String run(int why, String disc);
    private static native void cancel();

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        shown = this;
        words = words();
        why = LaunchActivity.look(this);
        if (why == LaunchActivity.READY) {
            play();
            return;
        }
        if (why != LaunchActivity.ASK) {                /* another version of the app made it */
            work();
            return;
        }
        files();
        String u = state == null ? null : state.getString("file");
        if (u != null)
            choose(Uri.parse(u));
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        if (uri != null)
            out.putString("file", uri.toString());
    }

    @Override
    protected void onDestroy() {
        if (shown == this)
            shown = null;
        super.onDestroy();
    }

    /* ---- the page ---- */
    private int dp(float v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    @SuppressWarnings("deprecation")                    /* (the insets before Android 11) */
    private LinearLayout page() {
        LinearLayout l = new LinearLayout(this);
        ScrollView s = new ScrollView(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setPadding(dp(24), dp(24), dp(24), dp(24));
        s.setFillViewport(true);
        s.addView(l);
        s.setOnApplyWindowInsetsListener((v, in) -> {   /* (clear of the bars and the camera) */
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets b = in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                v.setPadding(b.left, b.top, b.right, b.bottom);
            } else {
                v.setPadding(in.getSystemWindowInsetLeft(), in.getSystemWindowInsetTop(), in.getSystemWindowInsetRight(),
                        in.getSystemWindowInsetBottom());
            }
            return in;
        });
        setContentView(s);
        return l;
    }

    private TextView text(ViewGroup to, String s, float size, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(size);
        if (bold)
            t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, dp(6), 0, dp(6));
        to.addView(t);
        return t;
    }

    private Button button(ViewGroup to, String s, View.OnClickListener on) {
        Button b = new Button(this);
        b.setText(s);
        b.setAllCaps(false);
        b.setOnClickListener(on);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        p.gravity = Gravity.END;
        to.addView(b, p);
        return b;
    }

    /* ---- 1: the player's disc ---- */
    private void files() {
        LinearLayout l = page();
        text(l, words[ASK_TITLE], 22, true);
        text(l, words[ASK_TEXT], 15, false);
        LinearLayout h = new LinearLayout(this);
        h.setGravity(Gravity.CENTER_VERTICAL);
        TextView t = text(h, words[DISC_TITLE], 15, true);
        t.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        button(h, "Choose...", v -> pick());
        l.addView(h);
        text(l, "Expected MD5\n" + words[DISC_MD5], 12, false).setTypeface(Typeface.MONOSPACE);
        line = text(l, "", 12, false);
        line.setTypeface(Typeface.MONOSPACE);
        go = button(l, "Set Up", v -> work());
        show();
    }

    private void show() {
        line.setText(said);
        line.setTextColor(uri == null || checking ? 0xFF808080 : ok ? 0xFF30A050 : 0xFFE04040);
        go.setEnabled(ok && !checking);
    }

    private void pick() {
        Intent p = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        try {
            startActivityForResult(p, 0);
        } catch (ActivityNotFoundException e) {
            said = "This device has no file browser to choose a file with";
            show();
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent d) {
        super.onActivityResult(request, result, d);
        if (result == RESULT_OK && d != null && d.getData() != null && !working)
            choose(d.getData());
    }

    private void choose(Uri u) {
        int mine = ++asked;
        drop(true);                                 /* (the check before this one) */
        uri = u;
        checking = true;
        ok = false;
        name = name(u);
        said = name + "\nChecking";
        show();
        new Thread(null, () -> {
            synchronized (SetupActivity.class) {    /* one after another */
                if (asked == mine) {
                    drop(false);
                    look(u, mine);
                }
            }
        }, "check", STACK).start();
    }

    private void look(Uri u, int mine) {
        ParcelFileDescriptor f = null;
        String s;
        boolean good = false;
        try {
            f = open(u);
            String[] c = check("fd:" + f.getFd());
            good = c[0].equals("1");
            s = name + "\nYour file's MD5\n" + c[2] + "\n" + (c[1].equals("1") ? "✓ matches" : "✗ does not match") + "\n" + c[3];
        } catch (IOException | RuntimeException e) {
            s = name + "\nIt cannot be read: " + e.getMessage();
        }
        ParcelFileDescriptor opened = f;
        String text = s;
        boolean right = good;
        ui.post(() -> {
            if (asked != mine || working) {         /* (another was chosen since) */
                close(opened);
                return;
            }
            close(file);
            file = opened;
            if (opened == null)
                uri = null;
            checking = false;
            ok = right;
            said = text;
            show();
        });
    }

    /* called by setup_android.c, on the check's thread */
    static void checking(int percent) {
        SetupActivity a = shown;
        if (a != null)
            a.ui.post(() -> {
                if (a.checking && !a.working) {
                    a.said = a.name + "\nChecking, " + percent + "%";
                    a.show();
                }
            });
    }

    private static void close(ParcelFileDescriptor f) {
        try {
            if (f != null)
                f.close();
        } catch (IOException e) {
            /* it was only read */
        }
    }

    private String name(Uri u) {
        try (Cursor c = getContentResolver().query(u, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0))
                return c.getString(0);
        } catch (RuntimeException e) {
            /* it has no name to show */
        }
        return "Your file";
    }

    /* The file as it is, read in place. One that comes as a stream (from a cloud drive, say) is kept
     * in the app's cache until the setup is done */
    private ParcelFileDescriptor open(Uri u) throws IOException {
        ParcelFileDescriptor f = getContentResolver().openFileDescriptor(u, "r");
        if (f == null)
            throw new IOException("the file is gone");
        try {
            Os.lseek(f.getFileDescriptor(), 0, OsConstants.SEEK_SET);
            if (OsConstants.S_ISREG(Os.fstat(f.getFileDescriptor()).st_mode))
                return f;
        } catch (ErrnoException e) {
            /* a stream */
        }
        File to = new File(getCacheDir(), "chosen");
        byte[] b = new byte[1 << 20];
        try (InputStream in = new ParcelFileDescriptor.AutoCloseInputStream(f); OutputStream o = new FileOutputStream(to)) {
            for (int n; (n = in.read(b)) > 0; )
                o.write(b, 0, n);
        }
        return ParcelFileDescriptor.open(to, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    /* ---- 2: the data ---- */
    private void work() {
        LinearLayout l = page();
        working = true;
        stopping = false;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        text(l, words[why == LaunchActivity.ASK ? WORK_TITLE : AGAIN_TITLE], 22, true);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        l.addView(bar);
        status = text(l, "Starting", 15, false);
        text(l, "Keep the app open until this is done.", 15, false);
        stop = why != LaunchActivity.ASK ? null : button(l, "Cancel", v -> {
            stopping = true;
            stop.setEnabled(false);
            status.setText("Stopping...");
            cancel();
        });
        String disc = file == null ? "" : "fd:" + file.getFd();
        new Thread(null, () -> {
            String e = run(why, disc);
            ui.post(() -> done(e));
        }, "setup", STACK).start();
    }

    /* called by setup_android.c, on the setup's thread; s null: the same as before */
    static void progress(double f, String s) {
        SetupActivity a = shown;
        if (a != null)
            a.ui.post(() -> {
                if (!a.working)
                    return;
                a.bar.setProgress((int) (f * 1000));
                if (s != null && !a.stopping)
                    a.status.setText(s);
            });
    }

    /* ---- 3: the result ---- */
    private void done(String err) {
        working = false;
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (err != null && stopping) {
            files();
            return;
        }
        if (err != null) {
            LinearLayout l = page();
            text(l, words[FAIL_TITLE], 22, true);
            text(l, err, 15, false).setTextColor(0xFFE04040);
            button(l, why == LaunchActivity.ASK ? "Back" : "Choose Disc Image", v -> {
                why = LaunchActivity.ASK;
                files();
            });
            return;
        }
        close(file);
        new File(getCacheDir(), "chosen").delete();
        if (why != LaunchActivity.ASK) {
            play();
            return;
        }
        LinearLayout l = page();
        text(l, words[DONE_TITLE], 22, true);
        text(l, words[DONE_TEXT], 15, true);
        text(l, "Updates of the app do not need it either. Keep a copy somewhere: the game's data and your saves are inside the app, so "
                + "uninstalling the app deletes them, and you would need the disc image again.", 15, false);
        button(l, "Play", v -> play());
    }

    private void play() {
        startActivity(new Intent(this, GameActivity.class).putExtra("args", getIntent().getStringExtra("args")));
        finish();
    }

    @Override
    public void onConfigurationChanged(Configuration c) {
        super.onConfigurationChanged(c);                /* (the page fits itself to the screen) */
    }
}
