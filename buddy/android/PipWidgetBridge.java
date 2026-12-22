package com.pip.buddy;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.Base64;
import android.webkit.JavascriptInterface;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.util.HashSet;
import java.util.Set;

// The app hands the home-screen widget fresh pictures of Pip (and what he's saying) whenever his look changes.
public class PipWidgetBridge {
    private final Context ctx;
    PipWidgetBridge(Context c) { ctx = c.getApplicationContext(); }

    @JavascriptInterface
    public void push(String json) {
        try {
            JSONObject o = new JSONObject(json);
            JSONObject frames = o.getJSONObject("frames");
            File dir = new File(ctx.getFilesDir(), "widget"); dir.mkdirs();
            for (String set : new String[] { "day", "night", "guard", "big" }) {
                JSONArray a = frames.optJSONArray(set);
                if (a == null) continue;
                for (int i = 0; i < a.length() && i < 4; i++) {
                    String b64 = a.getString(i); int comma = b64.indexOf(',');
                    byte[] png = Base64.decode(comma >= 0 ? b64.substring(comma + 1) : b64, Base64.DEFAULT);
                    FileOutputStream out = new FileOutputStream(PipWidget.frameFile(ctx, set, i)); out.write(png); out.close();
                }
            }
            PipWidget.prefs(ctx).edit()
                .putString("sayDay", o.optString("sayDay", "hi! just floating"))
                .putBoolean("guardOn", o.optBoolean("guardOn", true))
                .putString("guardSay", o.optString("guardSay", ""))
                .apply();
            PipWidget.draw(ctx);
        } catch (Exception ignored) {}
    }

    @JavascriptInterface
    public String told() {   // jokes the widget already told, so the app doesn't repeat them
        return new JSONArray(PipWidget.prefs(ctx).getStringSet("told", new HashSet<String>())).toString();
    }

    @JavascriptInterface
    public void markTold(String line) {
        SharedPreferences p = PipWidget.prefs(ctx);
        Set<String> told = new HashSet<String>(p.getStringSet("told", new HashSet<String>()));
        told.add(line.trim());
        p.edit().putStringSet("told", told).apply();
    }
}
