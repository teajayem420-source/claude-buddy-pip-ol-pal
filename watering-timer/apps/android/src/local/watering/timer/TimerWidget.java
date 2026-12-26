package local.watering.timer;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.widget.RemoteViews;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.text.DateFormat;
import java.util.Date;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Home-screen widget. Read only: it holds just the widget key. */
public class TimerWidget extends AppWidgetProvider {
    private static final String REFRESH = "local.watering.timer.REFRESH";

    static void refresh(Context c) {
        c.sendBroadcast(new Intent(c, TimerWidget.class).setAction(REFRESH));
    }

    @Override
    public void onReceive(Context c, Intent i) {
        String a = i.getAction();
        if (!REFRESH.equals(a) && !AppWidgetManager.ACTION_APPWIDGET_UPDATE.equals(a)) {
            super.onReceive(c, i);
            return;
        }
        Context app = c.getApplicationContext();
        PendingResult done = goAsync();
        new Thread(() -> {
            try {
                show(app, load(app));
            } finally {
                done.finish();
            }
        }).start();
    }

    private static String load(Context c) {
        String address = Store.address(c), key = Store.key(c);
        if (address.isEmpty() || key.isEmpty()) return "Open the app, then Setup, to enter the widget key";
        HttpURLConnection h = null;
        try {
            h = (HttpURLConnection) new URL(address + "/api/state").openConnection(java.net.Proxy.NO_PROXY);
            h.setInstanceFollowRedirects(false);
            h.setConnectTimeout(4000);
            h.setReadTimeout(4000);
            h.setRequestProperty("X-Widget-Key", key);
            int code = h.getResponseCode();
            if (code == 401) return "Widget key no longer valid";
            if (code != 200) return "Timer error " + code;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            try (InputStream in = h.getInputStream()) {
                byte[] b = new byte[4096];
                for (int n; (n = in.read(b)) > 0; ) {
                    out.write(b, 0, n);
                    if (out.size() > 200000) return "Unreadable answer";
                }
            }
            return describe(new JSONObject(out.toString("UTF-8")));
        } catch (JSONException e) {
            return "Unreadable answer";
        } catch (IOException e) {
            return "Not connected";
        } finally {
            if (h != null) h.disconnect();
        }
    }

    private static String describe(JSONObject s) throws JSONException {
        StringBuilder t = new StringBuilder();
        JSONArray zones = s.getJSONArray("zones");
        for (int i = 0; i < zones.length(); i++) {
            JSONObject z = zones.getJSONObject(i);
            int pct = z.getInt("pct");
            t.append(z.getString("name")).append("  ").append(pct >= 0 ? pct + "%" : "--")
                    .append("  ").append(status(z, s)).append('\n');
        }
        int lux = s.getInt("lux");
        t.append(lux < 0 ? "No light reading" : lux + " lux");
        if (s.getJSONObject("drought").getBoolean("on")) t.append(", drought rules on");
        return t.toString();
    }

    private static String status(JSONObject z, JSONObject s) throws JSONException {
        if (z.getBoolean("tripped")) return "Safety limit";
        if (z.getBoolean("open")) return "Watering";
        if (s.getBoolean("paused")) return "Paused";
        if (s.getJSONObject("drought").getBoolean("on") && z.getInt("block") != 0) return "Drought hold";
        if (!z.getBoolean("enabled")) return "Auto off";
        int mode = z.getInt("mode"), wait = z.getInt("wait");
        if (mode == 1 && z.getInt("pct") < 0) return "Probe not ready";
        boolean sun = !z.getBoolean("drip") && (s.getBoolean("harsh") || !s.getBoolean("evening"));
        if (wait == 1 || (sun && (mode == 0 || (mode == 1 && z.getBoolean("thirsty"))))) return "Waiting for sun";
        return wait != 0 ? "Waiting" : "Ready";
    }

    private static void show(Context c, String text) {
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.widget);
        v.setTextViewText(R.id.text, text);
        v.setTextViewText(R.id.refresh,
                "Refresh   checked " + DateFormat.getTimeInstance(DateFormat.SHORT).format(new Date()));
        v.setOnClickPendingIntent(R.id.root, PendingIntent.getActivity(
                c, 0, new Intent(c, MainActivity.class), PendingIntent.FLAG_IMMUTABLE));
        v.setOnClickPendingIntent(R.id.refresh, PendingIntent.getBroadcast(
                c, 0, new Intent(c, TimerWidget.class).setAction(REFRESH), PendingIntent.FLAG_IMMUTABLE));
        AppWidgetManager.getInstance(c).updateAppWidget(new ComponentName(c, TimerWidget.class), v);
    }
}
