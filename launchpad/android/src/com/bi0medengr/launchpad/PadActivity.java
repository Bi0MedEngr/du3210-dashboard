package com.bi0medengr.launchpad;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.net.Uri;
import android.os.BatteryManager;
import android.os.Bundle;
import android.os.Handler;
import android.provider.Settings;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.FileInputStream;
import org.json.JSONObject;

/** Full-screen launch pad: finds the Mac and shows its /pad page. */
public class PadActivity extends Activity {
    private final Handler ui = new Handler();
    private SharedPreferences prefs;
    private WebView web;
    private LinearLayout wait;
    private TextView text;
    private String host;       // the address the page is loaded from
    private boolean finding, resumed;

    private final BroadcastReceiver power = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) {
            boolean plugged = i.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0;
            if (plugged) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        }
    };

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SHOW_WHEN_LOCKED | WindowManager.LayoutParams.FLAG_DISMISS_KEYGUARD);
        prefs = getSharedPreferences("pad", MODE_PRIVATE);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.rgb(10, 15, 30));
        web = new WebView(this);
        web.setBackgroundColor(Color.rgb(10, 15, 30));
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setAllowFileAccess(false);
        web.getSettings().setAllowContentAccess(false);
        web.getSettings().setTextZoom(100);
        web.addJavascriptInterface(new Bridge(), "Pad");
        web.setWebViewClient(new WebViewClient() {
            @Override public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) { return true; }  // stay on the pad
            @Override public void onReceivedError(WebView v, WebResourceRequest r, WebResourceError e) {
                if (r.isForMainFrame()) { host = null; find(); }
            }
        });
        web.setVisibility(View.INVISIBLE);
        root.addView(web);

        wait = new LinearLayout(this);
        wait.setOrientation(LinearLayout.VERTICAL);
        wait.setGravity(Gravity.CENTER);
        text = new TextView(this);
        text.setTextSize(18);
        text.setTextColor(Color.rgb(129, 147, 184));
        text.setGravity(Gravity.CENTER);
        wait.addView(text);
        Button wifi = new Button(this);
        wifi.setText("Wi-Fi settings");
        wifi.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { startActivity(new Intent(Settings.ACTION_WIFI_SETTINGS)); }
        });
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-2, -2);
        p.topMargin = (int) (20 * getResources().getDisplayMetrics().density);
        wait.addView(wifi, p);
        root.addView(wait, new FrameLayout.LayoutParams(-1, -1));
        setContentView(root);
        registerReceiver(power, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
    }

    /** Takes in a pad.json ({"pad","key"}) left by adb, then deletes it. */
    private void importSetup() {
        File dir = getExternalFilesDir(null);
        File f = dir == null ? null : new File(dir, "pad.json");
        if (f == null || !f.exists()) return;
        try {
            JSONObject o = new JSONObject(read(f));
            prefs.edit().putString("pad", o.getString("pad")).putString("key", o.getString("key")).remove("host").apply();
            host = null;
        } catch (Exception e) {
            android.util.Log.w("elgringo", "bad pad.json", e);
        }
        f.delete();
    }

    private static String read(File f) throws java.io.IOException {
        byte[] b = new byte[(int) f.length()];
        try (java.io.DataInputStream in = new java.io.DataInputStream(new FileInputStream(f))) { in.readFully(b); }
        return new String(b, "UTF-8");
    }

    private void show(String s) {
        text.setText(s);
        wait.setVisibility(View.VISIBLE);
        web.setVisibility(View.INVISIBLE);
    }

    private void find() {
        final String pad = prefs.getString("pad", null), key = prefs.getString("key", null);
        if (key == null) { show("Not set up yet. Connect this phone to the Mac by USB."); return; }
        if (finding) return;
        finding = true;
        if (host == null) show("Looking for the Mac\u2026");
        final String last = prefs.getString("host", null);
        new Thread() {
            @Override public void run() {
                final String found = new Finder(pad, key).find(last);
                ui.post(new Runnable() { @Override public void run() { done(found, key); } });
            }
        }.start();
    }

    private void done(String found, String key) {
        finding = false;
        if (found != null) {
            wait.setVisibility(View.GONE);
            web.setVisibility(View.VISIBLE);
            if (!found.equals(host)) {
                host = found;
                prefs.edit().putString("host", found).apply();
                web.loadUrl("http://" + found + "/pad#k=" + Uri.encode(key));
            }
        } else if (host == null) {
            show("Can't find the Mac.\nCheck that this phone is on the same Wi-Fi and the Mac is awake.");
            ui.postDelayed(new Runnable() { @Override public void run() { if (resumed && host == null) find(); } }, 5000);
        }
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        importSetup();
        web.onResume();
        if (host == null) find();
    }

    @Override protected void onPause() { resumed = false; web.onPause(); super.onPause(); }

    @Override protected void onDestroy() { unregisterReceiver(power); web.destroy(); super.onDestroy(); }

    @Override public void onBackPressed() { }

    @Override public void onWindowFocusChanged(boolean on) {
        super.onWindowFocusChanged(on);
        if (on) getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }

    /** What the page can ask for; these run off the UI thread. */
    private final class Bridge {
        @JavascriptInterface public void tick() {
            ui.post(new Runnable() { @Override public void run() { web.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY); } });
        }
        @JavascriptInterface public void lost() {
            ui.post(new Runnable() { @Override public void run() { find(); } });
        }
        @JavascriptInterface public void dim(final boolean on) {
            ui.post(new Runnable() { @Override public void run() {
                WindowManager.LayoutParams a = getWindow().getAttributes();
                a.screenBrightness = on ? 0.01f : WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE;
                getWindow().setAttributes(a);
            } });
        }
    }
}
