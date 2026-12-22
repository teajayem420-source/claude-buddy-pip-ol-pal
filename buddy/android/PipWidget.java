package com.pip.buddy;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.widget.RemoteViews;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.Calendar;
import java.util.HashSet;
import java.util.List;
import java.util.Random;
import java.util.Set;

// Pip on your home screen, like the Windows desktop widget: he bobs and blinks, shows the background
// and outfit you picked in the app, tells jokes right in the widget, and growls when Pip-Guard finds something.
// Frames are drawn by the app (same pixel art everywhere) and saved; the widget picks which set to show.
public class PipWidget extends AppWidgetProvider {
    static final String ACT_JOKE = "com.pip.buddy.WIDGET_JOKE";
    static final int[] FRAMES = { R.id.f0, R.id.f1, R.id.f2, R.id.f3 };

    static SharedPreferences prefs(Context c) { return c.getSharedPreferences("pipwidget", Context.MODE_PRIVATE); }
    static File frameFile(Context c, String set, int i) { return new File(new File(c.getFilesDir(), "widget"), set + i + ".png"); }

    @Override
    public void onUpdate(final Context ctx, AppWidgetManager mgr, int[] ids) {   // about every 30 minutes, and when added
        final PendingResult pr = goAsync();
        new Thread(new Runnable() { public void run() {
            try { checkGuard(ctx); draw(ctx); } catch (Exception ignored) {} finally { pr.finish(); }
        } }).start();
    }

    @Override
    public void onReceive(Context ctx, Intent intent) {
        if (ACT_JOKE.equals(intent.getAction())) { nextJoke(ctx); draw(ctx); return; }
        super.onReceive(ctx, intent);
    }

    // Pip-Guard from the widget: same read-only checks as the app
    static void checkGuard(Context ctx) {
        SharedPreferences p = prefs(ctx);
        if (!p.getBoolean("guardOn", true)) { p.edit().putString("guardSay", "").apply(); return; }
        try {
            JSONObject r = new JSONObject(new PipGuard(ctx, null).check());
            JSONArray issues = r.optJSONArray("issues");
            List<String> loud = new ArrayList<String>();
            if (issues != null) for (int i = 0; i < issues.length(); i++) {
                JSONObject o = issues.getJSONObject(i);
                if (!"info".equals(o.optString("level"))) loud.add(o.optString("say"));
            }
            p.edit().putString("guardSay", loud.isEmpty() ? "" : loud.get(0) + (loud.size() > 1 ? " (+" + (loud.size() - 1) + " more)" : "")).apply();
        } catch (Exception ignored) {}
    }

    // jokes: tap once for the setup, again for the punchline. Never repeats (shared with the app).
    static void nextJoke(Context ctx) {
        SharedPreferences p = prefs(ctx);
        long age = System.currentTimeMillis() - p.getLong("jokeTime", 0);
        if (p.getInt("jokeStage", 0) == 1 && age < 5 * 60000) { p.edit().putInt("jokeStage", 2).putLong("jokeTime", System.currentTimeMillis()).apply(); return; }
        Set<String> told = new HashSet<String>(p.getStringSet("told", new HashSet<String>()));
        List<String> fresh = new ArrayList<String>();
        try {
            BufferedReader br = new BufferedReader(new InputStreamReader(ctx.getAssets().open("pip-jokes.txt"), "UTF-8"));
            for (String line; (line = br.readLine()) != null; ) {
                String l = line.trim();
                if (l.contains("|") && !l.startsWith("#") && !told.contains(l)) fresh.add(l);
            }
            br.close();
        } catch (Exception ignored) {}
        String setup = "I'm out of new jokes!", punch = "Ask Claude to teach me more.";
        if (!fresh.isEmpty()) {
            String pick = fresh.get(new Random().nextInt(fresh.size()));
            told.add(pick);
            String[] parts = pick.split("\\|", 2);
            setup = parts[0].trim(); punch = parts[1].trim();
        }
        p.edit().putStringSet("told", told).putString("jokeSetup", setup).putString("jokePunch", punch)
            .putInt("jokeStage", 1).putLong("jokeTime", System.currentTimeMillis()).apply();
    }

    static PendingIntent openApp(Context ctx, String panel, int code) {
        Intent i = new Intent(ctx, MainActivity.class).setData(Uri.parse("pip://open/" + panel)).putExtra("open", panel)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return PendingIntent.getActivity(ctx, code, i, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    static void draw(Context ctx) {
        SharedPreferences p = prefs(ctx);
        AppWidgetManager mgr = AppWidgetManager.getInstance(ctx);
        int[] ids = mgr.getAppWidgetIds(new ComponentName(ctx, PipWidget.class));
        if (ids == null || ids.length == 0) return;

        boolean joking = p.getInt("jokeStage", 0) > 0 && System.currentTimeMillis() - p.getLong("jokeTime", 0) < 5 * 60000;
        String guardSay = p.getBoolean("guardOn", true) ? p.getString("guardSay", "") : "";
        int hour = Calendar.getInstance().get(Calendar.HOUR_OF_DAY);
        String set, say;
        if (joking) {
            boolean punch = p.getInt("jokeStage", 0) == 2;
            set = punch ? "big" : "day";
            say = punch ? p.getString("jokePunch", "") : p.getString("jokeSetup", "") + "  (tap Answer!)";
        } else if (!guardSay.isEmpty()) { set = "guard"; say = "Grrr! " + guardSay + " (tap Guard)";
        } else if (hour < 6) { set = "night"; say = "drifting off...";
        } else { set = "day"; say = p.getString("sayDay", "hi! just floating"); }

        RemoteViews v = new RemoteViews(ctx.getPackageName(), R.layout.pip_widget);
        boolean have = frameFile(ctx, set, 0).exists();
        for (int i = 0; i < FRAMES.length; i++) {
            Bitmap b = have ? BitmapFactory.decodeFile(frameFile(ctx, set, i).getPath()) : null;
            if (b != null) v.setImageViewBitmap(FRAMES[i], b); else v.setImageViewResource(FRAMES[i], R.drawable.ic_launcher);
        }
        if (!have) say = "Open Pip once so I can move in here!";
        v.setTextViewText(R.id.say, say);
        v.setTextViewText(R.id.bJoke, joking && p.getInt("jokeStage", 0) == 1 ? "Answer!" : "Joke");

        Intent joke = new Intent(ctx, PipWidget.class).setAction(ACT_JOKE);
        v.setOnClickPendingIntent(R.id.bJoke, PendingIntent.getBroadcast(ctx, 10, joke, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE));
        v.setOnClickPendingIntent(R.id.flip, openApp(ctx, "home", 11));
        v.setOnClickPendingIntent(R.id.say, openApp(ctx, "home", 11));
        v.setOnClickPendingIntent(R.id.bFood, openApp(ctx, "food", 12));
        v.setOnClickPendingIntent(R.id.bGas, openApp(ctx, "gas", 13));
        v.setOnClickPendingIntent(R.id.bGames, openApp(ctx, "games", 14));
        v.setOnClickPendingIntent(R.id.bGuard, openApp(ctx, "guard", 15));
        mgr.updateAppWidget(ids, v);
    }
}
