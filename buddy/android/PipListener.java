package com.pip.buddy;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothManager;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanRecord;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.content.pm.PackageManager;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

// This phone as one more pair of ears for the house. Off until you link it to Pip on your PC (address and pairing
// code from Pip menu > Phone link). While the app is open and the phone is on the Wi-Fi it was linked on, it listens
// for gadgets and tells that PC what it heard, about three times a minute. It never contacts the gadgets.
// On any other network it doesn't listen for the house, and the pairing code isn't sent.
public class PipListener {
    static final int PORT = 4211;
    private static final long KEEP_MS = 3600000L, EVERY_MS = 20000L, RESTART_MS = 300000L;
    private static final int MOST = 40;   // what the PC reads from one listener

    private static class Heard { String mac, type, what, conf; boolean ble; int rssi; long first, last; }   // times: SystemClock.elapsedRealtime

    private final Activity act;
    private final PipGuard guard;   // knows what each gadget looks like over the air
    private final File file;        // the link; Android never backs this folder up
    private final Handler work;
    private final Map<String, Heard> heard = new HashMap<String, Heard>();   // kept in memory only
    private final Set<Integer> dull = new HashSet<Integer>();                // broadcasts already checked that aren't gadgets
    private JSONObject link;        // {address, code, wifi, id}, or null
    private volatile boolean open, home;
    private volatile String state = "off";
    private volatile long sentAt;
    private BluetoothLeScanner scanner;
    private long scanSince;

    PipListener(Activity a, PipGuard g) {
        act = a; guard = g;
        file = new File(a.getNoBackupFilesDir(), "pip-link.json");
        try { link = new JSONObject(new String(readAll(new FileInputStream(file), 4096), "UTF-8")); state = "starting"; } catch (Exception e) { link = null; }
        HandlerThread t = new HandlerThread("pip-listener"); t.start();
        work = new Handler(t.getLooper());
    }

    // ---------- the app opening and closing ----------
    void resume() { open = true; work.removeCallbacks(round); work.post(round); }
    void pause() { open = false; work.removeCallbacks(round); work.post(new Runnable() { public void run() { if (!open) stopScan(); } }); }
    void close() { pause(); work.getLooper().quitSafely(); }

    private final Runnable round = new Runnable() { public void run() {
        if (!open) return;
        if (link != null && !"code".equals(state)) {
            try { state = share(link); } catch (Exception e) { state = "away"; }
        } else stopScan();
        work.removeCallbacks(this);
        if (open) work.postDelayed(this, EVERY_MS);
    } };

    // ---------- called from Pip's page ----------
    @JavascriptInterface
    public String status() {
        JSONObject o = new JSONObject();
        try {
            JSONObject l = link;
            o.put("linked", l != null); o.put("state", state);
            if (l != null) o.put("address", l.optString("address"));
            if (sentAt > 0) o.put("ago", (SystemClock.elapsedRealtime() - sentAt) / 1000);
        } catch (JSONException ignored) {}
        return o.toString();
    }

    @JavascriptInterface
    public String link(String address, final String code) {   // "" if it's trying (then see status), or what's wrong
        final String at = homeAddress(address);
        if (at == null) return "address";
        if (code == null || !code.matches("\\d{6}")) return "digits";
        if (!permitted()) return "perm";
        final String wifi = wifiName();
        if (wifi == null) return "wifi";
        state = "linking";
        work.post(new Runnable() { public void run() {
            try {
                JSONObject l = new JSONObject();
                l.put("address", at); l.put("code", code); l.put("wifi", wifi);
                l.put("id", link != null ? link.optString("id") : UUID.randomUUID().toString().replace("-", ""));
                synchronized (heard) { heard.clear(); }
                String s = share(l);
                if (s.equals("ok") || s.equals("nobt")) { save(l); link = l; }
                else if (link == null) { stopScan(); home = false; }
                state = s;
            } catch (Exception e) { if (link == null) { stopScan(); home = false; } state = "away"; }
        } });
        return "";
    }

    @JavascriptInterface
    public void unlink() {
        work.post(new Runnable() { public void run() {
            file.delete(); link = null; home = false; state = "off"; sentAt = 0; stopScan();
            synchronized (heard) { heard.clear(); }
        } });
    }

    @JavascriptInterface
    public void stayAwake(final boolean on) {   // the screen stays on while you walk around with the Gadgets page open
        act.runOnUiThread(new Runnable() { public void run() {
            if (on) act.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            else act.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        } });
    }

    // ---------- listening ----------
    private final ScanCallback cb = new ScanCallback() {
        @Override public void onScanResult(int type, ScanResult r) {
            ScanRecord rec = r.getScanRecord();
            if (rec == null || !home) return;
            byte[] bytes = rec.getBytes(); String mac = r.getDevice().getAddress();
            int id = 31 * mac.hashCode() + java.util.Arrays.hashCode(bytes);
            synchronized (heard) { if (dull.contains(id)) return; }
            String[] g = guard.bleGadget(bytes, rec.getDeviceName(), mac, false);
            if (g == null) { synchronized (heard) { dull.add(id); } return; }
            add(mac, g, true, r.getRssi(), r.getTimestampNanos() / 1000000L);
        }
    };

    private void add(String mac, String[] g, boolean ble, int rssi, long at) {
        if (PipGuard.isQuiet(g[0]) || rssi < -127 || rssi > 20) return;   // shop beacons and speakers aren't listed for the house
        synchronized (heard) {
            String id = g[0] + " " + mac;
            Heard h = heard.get(id);
            if (h == null) { h = new Heard(); h.mac = mac; h.type = g[0]; h.ble = ble; h.first = at; heard.put(id, h); }
            else if (at < h.last) return;
            h.what = g[1]; h.conf = g[2]; h.rssi = rssi; h.last = at;
        }
    }

    // Android quietly turns down a scan that has run for long, so it's restarted every 5 minutes
    private boolean startScan() {
        long now = SystemClock.elapsedRealtime();
        BluetoothManager bm = (BluetoothManager) act.getSystemService(Context.BLUETOOTH_SERVICE);
        BluetoothAdapter ad = bm == null ? null : bm.getAdapter();
        try {
            if (ad == null || !ad.isEnabled()) { scanner = null; return false; }
            if (scanner != null && now - scanSince < RESTART_MS) return true;
            stopScan();
            scanner = ad.getBluetoothLeScanner();
            if (scanner == null) return false;
            scanner.startScan(null, new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_BALANCED).build(), cb);
            scanSince = now;
            return true;
        } catch (RuntimeException e) { scanner = null; return false; }
    }

    private void stopScan() {
        if (scanner != null) try { scanner.stopScan(cb); } catch (RuntimeException e) { /* Bluetooth was switched off */ }
        scanner = null;
    }

    // ---------- telling the PC ----------
    // Listens (if this is the home Wi-Fi) and sends the last hour. Returns the new state.
    private String share(JSONObject l) throws Exception {
        if (!permitted()) { home = false; stopScan(); return "perm"; }
        Network net = wifiNetwork();
        home = net != null && l.getString("wifi").equals(wifiName());
        if (!home) { stopScan(); return "elsewhere"; }
        boolean bt = startScan();
        long now = SystemClock.elapsedRealtime();
        for (Map.Entry<String, String[]> e : guard.wifiGadgets().entrySet()) {
            String[] g = e.getValue();
            add(e.getKey(), g, false, Integer.parseInt(g[3]), now - Math.max(0, System.currentTimeMillis() - Long.parseLong(g[4])));
        }
        JSONObject o = new JSONObject();
        o.put("id", l.getString("id")); o.put("name", Build.MODEL); o.put("gadgets", rows(now));
        int code = post(net, "http://" + l.getString("address") + "/api/gadgets/phone", l.getString("code"), o.toString().getBytes("UTF-8"));
        if (code == 200) { sentAt = SystemClock.elapsedRealtime(); return bt ? "ok" : "nobt"; }
        return code == 401 ? "code" : code == 429 ? "wait" : code == 404 ? "old" : "away";
    }

    private JSONArray rows(long now) throws JSONException {
        List<Heard> l = new ArrayList<Heard>();
        synchronized (heard) {
            dull.clear();
            for (Iterator<Heard> it = heard.values().iterator(); it.hasNext();) { Heard h = it.next(); if (now - h.last > KEEP_MS) it.remove(); else l.add(h); }
            Collections.sort(l, new Comparator<Heard>() { public int compare(Heard a, Heard b) { return Long.compare(b.last, a.last); } });
            JSONArray out = new JSONArray();
            for (Heard h : l.subList(0, Math.min(MOST, l.size()))) {
                JSONObject o = new JSONObject();
                long age = Math.max(0, now - h.last) / 1000;
                o.put("mac", h.mac); o.put("type", h.type); o.put("what", h.what.length() > 60 ? h.what.substring(0, 60) : h.what); o.put("conf", h.conf);
                o.put("ble", h.ble); o.put("rssi", h.rssi); o.put("age", age); o.put("first", Math.max(age, (now - h.first) / 1000));
                out.put(o);
            }
            return out;
        }
    }

    private static int post(Network net, String url, String code, byte[] body) throws IOException {
        HttpURLConnection c = (HttpURLConnection) net.openConnection(new URL(url), java.net.Proxy.NO_PROXY);
        try {
            c.setConnectTimeout(4000); c.setReadTimeout(6000); c.setInstanceFollowRedirects(false); c.setUseCaches(false);
            c.setRequestMethod("POST"); c.setDoOutput(true); c.setFixedLengthStreamingMode(body.length);
            c.setRequestProperty("Content-Type", "application/json"); c.setRequestProperty("X-Pip-Key", code);
            OutputStream out = c.getOutputStream(); out.write(body); out.close();
            return c.getResponseCode();
        } finally { c.disconnect(); }
    }

    // ---------- helpers ----------
    // "http://192.168.1.20:4211/" -> "192.168.1.20:4211", or null. Home addresses only, so the code can't go to the internet.
    static String homeAddress(String s) {
        if (s == null) return null;
        Matcher m = Pattern.compile("(?:http://)?(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})(?::(\\d{1,5}))?/?").matcher(s.trim());
        if (!m.matches()) return null;
        int[] b = new int[4];
        for (int i = 0; i < 4; i++) { b[i] = Integer.parseInt(m.group(i + 1)); if (b[i] > 255) return null; }
        int port = m.group(5) == null ? PORT : Integer.parseInt(m.group(5));
        boolean ours = b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] <= 31) || (b[0] == 192 && b[1] == 168);
        return ours && port > 0 && port < 65536 ? b[0] + "." + b[1] + "." + b[2] + "." + b[3] + ":" + port : null;
    }

    private Network wifiNetwork() {   // the Wi-Fi itself, even if a VPN or mobile data is on too
        ConnectivityManager cm = (ConnectivityManager) act.getSystemService(Context.CONNECTIVITY_SERVICE);
        if (cm != null) for (Network n : cm.getAllNetworks()) {
            NetworkCapabilities c = cm.getNetworkCapabilities(n);
            if (c != null && c.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) && !c.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) return n;
        }
        return null;
    }

    private String wifiName() {   // null when not on Wi-Fi, or when Location is off (Android hides the name)
        WifiManager wm = (WifiManager) act.getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        WifiInfo wi = wm == null || wifiNetwork() == null ? null : wm.getConnectionInfo();
        String s = wi == null ? null : wi.getSSID();
        return s == null || s.isEmpty() || s.equals("<unknown ssid>") ? null : s;
    }

    private boolean permitted() {
        return act.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
            && (Build.VERSION.SDK_INT < 31 || (act.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED
                && act.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED));
    }

    private void save(JSONObject l) throws IOException {
        FileOutputStream out = new FileOutputStream(file);
        try { out.write(l.toString().getBytes("UTF-8")); } finally { out.close(); }
    }

    private static byte[] readAll(InputStream in, int most) throws IOException {
        try {
            ByteArrayOutputStream b = new ByteArrayOutputStream(); byte[] buf = new byte[1024]; int n;
            while (b.size() < most && (n = in.read(buf)) > 0) b.write(buf, 0, n);
            return b.toByteArray();
        } finally { in.close(); }
    }
}
