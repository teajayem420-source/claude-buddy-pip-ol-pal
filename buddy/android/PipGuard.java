package com.pip.buddy;

import android.Manifest;
import android.app.Activity;
import android.app.KeyguardManager;
import android.app.admin.DevicePolicyManager;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.content.ComponentName;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.net.wifi.ScanResult;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.provider.Settings;
import android.webkit.JavascriptInterface;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

// Pip-Guard for Android: read-only checks of this phone's safety settings.
// It only looks; it never changes anything. "Mark changes as safe" just remembers what's there now.
public class PipGuard {
    private static final Set<String> STORES = new HashSet<String>(Arrays.asList(
        "com.android.vending", "com.sec.android.app.samsungapps", "com.amazon.venezia", "com.huawei.appmarket",
        "com.xiaomi.market", "com.oppo.market", "com.heytap.market", "com.google.android.packageinstaller.store"));

    private final Context ctx;      // checks work from the app or the home-screen widget
    private final Activity act;     // null when the widget runs the checks
    private final SharedPreferences prefs;
    private JSONArray issues, ok;

    PipGuard(Context c, Activity a) { ctx = c.getApplicationContext(); act = a; prefs = ctx.getSharedPreferences("pipguard", Context.MODE_PRIVATE); }

    // ---------- called from Pip's page ----------
    @JavascriptInterface
    public String check() {
        try { return run(false).toString(); }
        catch (Exception e) { return "{\"error\":" + JSONObject.quote(String.valueOf(e)) + "}"; }
    }

    @JavascriptInterface
    public String accept() {   // "Mark changes as safe": what's on the phone now becomes normal
        try { return run(true).toString(); }
        catch (Exception e) { return "{\"error\":" + JSONObject.quote(String.valueOf(e)) + "}"; }
    }

    @JavascriptInterface
    public boolean hasPerms() { return locationOk() && bluetoothOk() && scanOk(); }

    @JavascriptInterface
    public void askPerms() {
        final String[] want = Build.VERSION.SDK_INT >= 31
            ? new String[] { Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION, Manifest.permission.BLUETOOTH_CONNECT, Manifest.permission.BLUETOOTH_SCAN }
            : new String[] { Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION };
        if (act == null) return;
        act.runOnUiThread(new Runnable() { public void run() { act.requestPermissions(want, 2); } });
    }

    @JavascriptInterface
    public void openSettings(String which) {
        Intent i;
        if (which == null) which = "";
        if (which.startsWith("app:")) {
            i = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:" + which.substring(4)));
        } else if (which.equals("lock")) { i = new Intent(DevicePolicyManager.ACTION_SET_NEW_PASSWORD);
        } else if (which.equals("update")) { i = new Intent("android.settings.SYSTEM_UPDATE_SETTINGS");
        } else if (which.equals("developer")) { i = new Intent(Settings.ACTION_APPLICATION_DEVELOPMENT_SETTINGS);
        } else if (which.equals("a11y")) { i = new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS);
        } else if (which.equals("notif")) { i = new Intent("android.settings.ACTION_NOTIFICATION_LISTENER_SETTINGS");
        } else if (which.equals("wifi")) { i = new Intent(Settings.ACTION_WIFI_SETTINGS);
        } else if (which.equals("bluetooth")) { i = new Intent(Settings.ACTION_BLUETOOTH_SETTINGS);
        } else { i = new Intent(Settings.ACTION_SECURITY_SETTINGS); }
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try { ctx.startActivity(i); }
        catch (Exception e) {
            try { ctx.startActivity(new Intent(Settings.ACTION_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)); } catch (Exception ignored) {}
        }
    }

    // ---------- the checks ----------
    private void issue(String level, String say, String detail, String fix) throws JSONException {
        JSONObject o = new JSONObject();
        o.put("level", level); o.put("say", say); o.put("detail", detail); o.put("fix", fix);
        issues.put(o);
    }

    private JSONObject run(boolean acceptAll) throws JSONException {
        issues = new JSONArray(); ok = new JSONArray();
        ContentResolver cr = ctx.getContentResolver();
        PackageManager pm = ctx.getPackageManager();

        // screen lock
        KeyguardManager km = (KeyguardManager) ctx.getSystemService(Context.KEYGUARD_SERVICE);
        if (km != null && !km.isDeviceSecure())   // never "safe": anyone could open the phone
            issue("high", "no screen lock", "Anyone who picks up this phone can open it. Set a PIN, pattern or password (fingerprint or face unlock too, if you like).", "lock");
        else ok.put("Screen lock is on");

        // security updates
        try {
            Date patch = new SimpleDateFormat("yyyy-MM-dd", Locale.US).parse(Build.VERSION.SECURITY_PATCH);
            long days = (System.currentTimeMillis() - patch.getTime()) / 86400000L;
            // "Mark changes as safe" lasts until the date changes, or until the updates turn a year old
            boolean fine = settled("okPatch", days > 90, Build.VERSION.SECURITY_PATCH + (days > 365 ? " old" : ""), acceptAll);
            if (fine) ok.put("Security updates are from " + Build.VERSION.SECURITY_PATCH + " (you marked that as safe)");
            else if (days > 365) issue("high", "security updates are " + (days / 30) + " months old",
                "This phone's last security fix is from " + Build.VERSION.SECURITY_PATCH + ". Check for a system update. If none comes, the maker may have stopped updating this phone, so be extra careful what you install and tap. If the phone says it's up to date, choose 'Mark changes as safe' and he'll stop mentioning it.", "update");
            else if (days > 90) issue("warn", "security updates are " + (days / 30) + " months old",
                "This phone's last security fix is from " + Build.VERSION.SECURITY_PATCH + ". Check Settings for a system update. If the phone says it's up to date, choose 'Mark changes as safe' and he'll stop mentioning it.", "update");
            else ok.put("Security updates are recent (" + Build.VERSION.SECURITY_PATCH + ")");
        } catch (Exception e) { ok.put("Couldn't read the security update date"); }

        // USB debugging
        boolean usb = Settings.Global.getInt(cr, Settings.Global.ADB_ENABLED, 0) == 1;
        if (settled("okUsb", usb, "on", acceptAll)) ok.put("USB debugging is on (you marked that as safe)");
        else if (usb)
            issue("warn", "USB debugging is on", "A computer plugged into this phone can install apps and read data once you allow it. If you're not developing apps, turn off USB debugging in Developer options.", "developer");
        else ok.put("USB debugging is off");

        // rooted?
        boolean rooted = Build.TAGS != null && Build.TAGS.contains("test-keys");
        for (String p : new String[] { "/system/bin/su", "/system/xbin/su", "/sbin/su", "/su/bin/su", "/system/app/Superuser.apk", "/data/local/xbin/su", "/data/local/bin/su" })
            if (new File(p).exists()) rooted = true;
        if (settled("okRoot", rooted, "rooted", acceptAll)) ok.put("This phone looks rooted (you marked that as safe)");
        else if (rooted) issue("warn", "this phone looks rooted", "Pip found signs of root access (a 'su' tool or a test build). Rooted phones let apps get around Android's protections. If you didn't root it yourself, that's a worry: get it checked or reset.", "security");
        else ok.put("No signs of root");

        // apps that can control the screen, run the phone, or read your notifications
        watchList("a11y", splitComponents(Settings.Secure.getString(cr, "enabled_accessibility_services")), pm, acceptAll,
            "high", "new app can control your screen: ", "can see everything on your screen and tap for you (accessibility). Banking scams use this. If you didn't turn it on, switch it off in Accessibility settings and uninstall the app.",
            "a11y", "app(s) can control your screen, same as before");
        Set<String> admins = new HashSet<String>();
        DevicePolicyManager dpm = (DevicePolicyManager) ctx.getSystemService(Context.DEVICE_POLICY_SERVICE);
        List<ComponentName> active = dpm == null ? null : dpm.getActiveAdmins();
        if (active != null) for (ComponentName c : active) admins.add(c.getPackageName());
        watchList("admins", admins, pm, acceptAll,
            "high", "new device admin app: ", "is a device admin, so it can lock or wipe the phone and is hard to uninstall. If you didn't set this up (work apps and Find My Device do), remove it in Security > Device admin apps.",
            "security", "device admin app(s), same as before");
        watchList("notif", splitComponents(Settings.Secure.getString(cr, "enabled_notification_listeners")), pm, acceptAll,
            "warn", "new app can read your notifications: ", "can read every notification, including sign-in codes. If you didn't allow this, turn it off in Notification access settings.",
            "notif", "app(s) can read notifications, same as before");

        // newly installed apps (sideloaded ones are louder)
        Set<String> apps = new HashSet<String>();
        for (PackageInfo pi : pm.getInstalledPackages(0)) {
            ApplicationInfo ai = pi.applicationInfo;
            if (ai == null || (ai.flags & ApplicationInfo.FLAG_SYSTEM) != 0 || pi.packageName.equals(ctx.getPackageName())) continue;
            apps.add(pi.packageName);
        }
        Set<String> knownApps = baseline("apps", apps, acceptAll);
        int fresh = 0;
        for (String pkg : apps) {
            if (knownApps.contains(pkg)) continue;
            fresh++;
            String from = installer(pm, pkg), name = label(pm, pkg);
            if (from == null || !STORES.contains(from))
                issue("warn", "new app from outside the app store: " + name, "'" + name + "' (" + pkg + ") was installed from " + (from == null ? "a downloaded file" : from) + ", not an app store. Apps like that skip the store's safety checks. If you didn't mean to install it, uninstall it.", "app:" + pkg);
            else
                issue("info", "new app: " + name, "'" + name + "' was installed from the app store. Nothing wrong, Pip's just letting you know. Choose 'Mark changes as safe' and he'll stop mentioning it.", "app:" + pkg);
        }
        if (fresh == 0) ok.put(apps.size() + " apps you installed, no new ones");

        wifi(acceptAll);
        bluetooth(acceptAll);
        gadgets(acceptAll);

        JSONObject r = new JSONObject();
        r.put("checked", new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss", Locale.US).format(new Date()));
        r.put("issues", issues); r.put("ok", ok); r.put("nearby", nearby);
        JSONObject perms = new JSONObject(); perms.put("wifi", locationOk()); perms.put("bt", bluetoothOk()); r.put("perms", perms);
        r.put("android", Build.VERSION.RELEASE); r.put("model", Build.MANUFACTURER + " " + Build.MODEL);
        return r;
    }

    private void watchList(String key, Set<String> now, PackageManager pm, boolean acceptAll, String level, String sayPrefix, String detail, String fix, String okText) throws JSONException {
        Set<String> known = baseline(key, now, acceptAll);
        int same = 0;
        for (String pkg : now) {
            if (known.contains(pkg)) { same++; continue; }
            String name = label(pm, pkg);
            issue(level, sayPrefix + name, "'" + name + "' " + detail, fix);
        }
        if (same > 0) ok.put(same + " " + okText);
    }

    private void wifi(boolean acceptAll) throws JSONException {
        ConnectivityManager cm = (ConnectivityManager) ctx.getSystemService(Context.CONNECTIVITY_SERVICE);
        Network net = cm == null ? null : cm.getActiveNetwork();
        NetworkCapabilities caps = net == null ? null : cm.getNetworkCapabilities(net);
        if (caps == null || !caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) { ok.put("Not on Wi-Fi right now"); return; }
        WifiManager wm = (WifiManager) ctx.getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        if (wm == null) return;
        WifiInfo wi = wm.getConnectionInfo();
        String ssid = wi == null ? null : wi.getSSID();
        if (ssid != null) ssid = ssid.replaceAll("^\"|\"$", "");
        if (ssid == null || ssid.equals("<unknown ssid>") || ssid.isEmpty()) ssid = null;
        String bssid = wi == null ? null : wi.getBSSID();

        Boolean open = null;
        if (Build.VERSION.SDK_INT >= 31 && wi != null) {
            int t = wi.getCurrentSecurityType();
            if (t == WifiInfo.SECURITY_TYPE_OPEN || t == WifiInfo.SECURITY_TYPE_WEP) open = true;
            else if (t >= 0) open = false;
        }
        List<ScanResult> scan = null;
        try { scan = wm.getScanResults(); } catch (Exception e) {}
        if (open == null && scan != null && bssid != null)
            for (ScanResult s : scan) if (bssid.equalsIgnoreCase(s.BSSID)) open = isOpen(s.capabilities);

        String shown = ssid == null ? "this Wi-Fi" : "'" + ssid + "'";
        if (Boolean.TRUE.equals(open))
            issue("high", "open Wi-Fi" + (ssid == null ? "" : ": " + ssid), "You're on " + shown + ", which has no password or only old WEP security, so others nearby may be able to see your traffic. Avoid signing in to anything important, or use mobile data or a VPN.", "wifi");
        else if (Boolean.FALSE.equals(open)) ok.put("Wi-Fi " + (ssid == null ? "" : ssid + " ") + "is password protected");

        // evil twin: an open network with the same name as your locked one
        if (ssid != null && scan != null && !Boolean.TRUE.equals(open)) {
            Set<String> safe = new HashSet<String>(prefs.getStringSet("okTwins", new HashSet<String>()));   // your own, marked as safe
            for (ScanResult s : scan) {
                if (ssid.equals(s.SSID) && isOpen(s.capabilities) && (bssid == null || !bssid.equalsIgnoreCase(s.BSSID))) {
                    String id = ssid + " | " + String.valueOf(s.BSSID).toUpperCase(Locale.US);
                    if (acceptAll && safe.add(id)) prefs.edit().putStringSet("okTwins", new HashSet<String>(safe)).apply();
                    if (safe.contains(id)) continue;
                    issue("high", "possible fake copy of your Wi-Fi", "There's an open network nearby also called '" + ssid + "', but yours has a password. That can be an 'evil twin' trying to trick phones into joining. Don't connect to it. If it's your own (like a guest network), choose 'Mark changes as safe'.", "wifi");
                    break;
                }
            }
        }
        if (!locationOk()) ok.put("Wi-Fi name check needs location permission");
    }

    private void bluetooth(boolean acceptAll) throws JSONException {
        if (!bluetoothOk()) { ok.put("Bluetooth not checked (Pip needs permission)"); return; }
        BluetoothManager bm = (BluetoothManager) ctx.getSystemService(Context.BLUETOOTH_SERVICE);
        BluetoothAdapter ad = bm == null ? null : bm.getAdapter();
        if (ad == null) { ok.put("No Bluetooth on this phone"); return; }
        Set<String> now = new HashSet<String>();
        java.util.Map<String, String> names = new java.util.HashMap<String, String>();
        try {
            Set<BluetoothDevice> bonded = ad.getBondedDevices();
            if (bonded != null) for (BluetoothDevice d : bonded) { now.add(d.getAddress()); names.put(d.getAddress(), d.getName() == null ? d.getAddress() : d.getName()); }
        } catch (SecurityException e) { ok.put("Bluetooth not checked (Pip needs permission)"); return; }
        Set<String> known = baseline("bt", now, acceptAll);
        int same = 0;
        for (String a : now) {
            if (known.contains(a)) { same++; continue; }
            issue("warn", "new Bluetooth device: " + names.get(a), "A new Bluetooth device, '" + names.get(a) + "', is paired with this phone. If it isn't yours, unpair it in Bluetooth settings. If it is, choose 'Mark changes as safe'.", "bluetooth");
        }
        ok.put(same + " paired Bluetooth device(s) you already had" + (ad.isEnabled() ? "" : " (Bluetooth is off)"));
    }

    // ---------- gadgets nearby ----------
    // Cameras, plate readers, camera glasses, skimmers, hacker tools and trackers, heard over Wi-Fi and Bluetooth.
    // What each one looks like over the air comes from SquachWatch-CYD by skizzophrenic (GPL-3.0), bundled as
    // pip-gadgets.json. Only listens. Trackers and chip-maker matches are listed, never raised: tracker addresses
    // change every few minutes, and the chip makers' prefixes are in every smart plug.
    private JSONArray nearby = new JSONArray();
    private static JSONObject SIG;
    private static final Set<String> TRACKERS = new HashSet<String>(Arrays.asList("AIRTAG", "SAMSUNG_TAG", "GOOGLE_TAG", "TILE"));
    private static final Set<String> QUIET = new HashSet<String>(Arrays.asList("IBEACON", "LISTENER", "LORAWAN", "MINE"));

    private static String word(String t) {
        switch (t) {
            case "FLOCK": return "Flock plate camera"; case "AXON": return "police body camera"; case "META": return "camera glasses";
            case "SKIMMER": return "card skimmer"; case "RAVEN": return "gunshot microphone"; case "AIRTAG": return "AirTag";
            case "DRONE": return "drone"; case "ALPR": return "plate reader"; case "CAMERA": return "camera"; case "SAMSUNG_TAG": return "Samsung SmartTag";
            case "GOOGLE_TAG": return "Find Hub tracker"; case "TILE": return "Tile tracker"; case "RING": return "Ring camera"; case "HACKER": return "hacker gadget";
            default: return "gadget";
        }
    }

    private JSONObject sig() {
        if (SIG != null) return SIG;
        try (java.io.InputStream in = ctx.getAssets().open("pip-gadgets.json")) {
            java.io.ByteArrayOutputStream b = new java.io.ByteArrayOutputStream(); byte[] buf = new byte[8192]; int n;
            while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
            SIG = new JSONObject(b.toString("UTF-8"));
        } catch (Exception e) { SIG = new JSONObject(); }
        return SIG;
    }

    private static String[] findBy(JSONArray a, String field, Object v) {   // {type, name} of the first row whose field equals v
        if (a == null) return null;
        for (int i = 0; i < a.length(); i++) { JSONObject o = a.optJSONObject(i); if (o != null && String.valueOf(o.opt(field)).equalsIgnoreCase(String.valueOf(v))) return new String[] { o.optString("type"), o.optString("name"), o.optString("conf", "HIGH") }; }
        return null;
    }

    // What one Bluetooth advert is, or null. Mirrors the watch's detect.cpp and the PC's pip-guard.ps1.
    String[] bleGadget(byte[] p, String name, String addr, boolean pub) {
        JSONObject s = sig();
        StringBuilder hx = new StringBuilder(); for (byte x : p) hx.append(String.format("%02X", x & 0xFF)); String hex = hx.toString();
        if (hex.matches(".*4C0012(19|02).*") || hex.contains("1EFF4C00") || hex.matches(".*4C000719..0055.*"))
            return new String[] { "AIRTAG", hex.contains("4C001219") ? "away from its owner" : "Find My", "HIGH" };
        for (int i = 0; i + 1 < p.length;) {
            int l = p[i] & 0xFF; if (l == 0 || i + 1 + l > p.length) break;
            int ty = p[i + 1] & 0xFF, v = i + 2, vl = l - 1;
            if (ty == 2 || ty == 3) {
                for (int k = 0; k + 1 < vl; k += 2) { int u = (p[v + k] & 0xFF) | ((p[v + k + 1] & 0xFF) << 8); String[] m = findBy(s.optJSONArray("uuid"), "id", u); if (m != null) return m; }
            } else if (ty == 0x16 && vl >= 2) {
                int u = (p[v] & 0xFF) | ((p[v + 1] & 0xFF) << 8);
                if (u == 0xFFFA) return new String[] { "DRONE", "Remote ID", "HIGH" };
                if (u == 0xFEAA && vl >= 3 && ((p[v + 2] & 0xFF) == 0x40 || (p[v + 2] & 0xFF) == 0x41)) return new String[] { "GOOGLE_TAG", "Find Hub", "HIGH" };
                String[] m = findBy(s.optJSONArray("uuid"), "id", u); if (m != null) return m;
            } else if (ty == 0xFF && vl >= 2) {
                int id = (p[v] & 0xFF) | ((p[v + 1] & 0xFF) << 8);
                String[] m = findBy(s.optJSONArray("mfg"), "id", id);
                if (m != null && !m[0].equals("AIRTAG")) return m;   // Apple's code alone is every iPhone
            }
            i += 1 + l;
        }
        if (name != null && !name.isEmpty()) {
            JSONArray n = s.optJSONArray("names");
            if (n != null) for (int i = 0; i < n.length(); i++) { JSONObject o = n.optJSONObject(i); if (o != null && name.toUpperCase(Locale.US).startsWith(o.optString("name").toUpperCase(Locale.US))) return new String[] { o.optString("type"), name, "HIGH" }; }
            if (name.matches("\\d{10}") || name.matches("FS-[0-9A-Fa-f]+")) return new String[] { "FLOCK", name, "HIGH" };
        }
        if (pub && addr != null && addr.length() >= 8) return findBy(s.optJSONArray("oui"), "p", addr.substring(0, 8).toUpperCase(Locale.US));
        return null;
    }

    // A short Bluetooth listen (only from the app: the home-screen widget can't wait for it)
    private java.util.Map<String, String[]> bleListen(int ms) {
        final java.util.Map<String, String[]> found = new java.util.HashMap<String, String[]>();
        if (act == null || !scanOk()) return found;
        try {
            BluetoothManager bm = (BluetoothManager) ctx.getSystemService(Context.BLUETOOTH_SERVICE);
            BluetoothAdapter ad = bm == null ? null : bm.getAdapter();
            if (ad == null || !ad.isEnabled()) return found;
            final android.bluetooth.le.BluetoothLeScanner sc = ad.getBluetoothLeScanner();
            if (sc == null) return found;
            android.bluetooth.le.ScanCallback cb = new android.bluetooth.le.ScanCallback() {
                @Override public void onScanResult(int type, android.bluetooth.le.ScanResult r) {
                    android.bluetooth.le.ScanRecord rec = r.getScanRecord(); if (rec == null) return;
                    String addr = r.getDevice().getAddress();
                    boolean pub = false;   // Android only says whether an address is fixed from API 35, so the maker-prefix match is skipped here
                    String[] g = bleGadget(rec.getBytes(), rec.getDeviceName(), addr, pub);
                    if (g != null) {
                        long at = System.currentTimeMillis() - (android.os.SystemClock.elapsedRealtimeNanos() - r.getTimestampNanos()) / 1000000L;
                        synchronized (found) { found.put(addr, new String[] { g[0], g[1], g[2], String.valueOf(r.getRssi()), String.valueOf(at) }); }
                    }
                }
            };
            sc.startScan(null, new android.bluetooth.le.ScanSettings.Builder().setScanMode(android.bluetooth.le.ScanSettings.SCAN_MODE_LOW_LATENCY).build(), cb);
            try { Thread.sleep(ms); } catch (InterruptedException ignored) {}
            sc.stopScan(cb);
        } catch (SecurityException e) { /* no permission yet */ }
        synchronized (found) { return new java.util.HashMap<String, String[]>(found); }
    }

    static boolean isQuiet(String type) { return QUIET.contains(type); }

    // Wi-Fi networks that look like gadgets: address -> {type, what, conf, rssi, time}
    java.util.Map<String, String[]> wifiGadgets() {
        java.util.Map<String, String[]> found = new java.util.LinkedHashMap<String, String[]>();
        long nowMs = System.currentTimeMillis();
        JSONObject s = sig();
        WifiManager wm = (WifiManager) ctx.getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        List<ScanResult> scan = null;
        try { if (wm != null && locationOk()) scan = wm.getScanResults(); } catch (Exception e) {}
        if (scan != null) for (ScanResult r : scan) {
            String ssid = r.SSID == null ? "" : r.SSID, b = r.BSSID == null ? "" : r.BSSID.toUpperCase(Locale.US);
            String[] m = null;
            if (ssid.equals("Flock")) m = new String[] { "FLOCK", "Flock", "HIGH" };
            JSONArray pre = s.optJSONArray("ssid");
            if (m == null && pre != null) for (int i = 0; i < pre.length(); i++) { JSONObject o = pre.optJSONObject(i); if (o != null && ssid.toUpperCase(Locale.US).startsWith(o.optString("prefix").toUpperCase(Locale.US))) { m = new String[] { o.optString("type"), o.optString("name") + " (" + ssid + ")", "HIGH" }; break; } }
            if (m == null && b.length() >= 8) { String[] o = findBy(s.optJSONArray("oui"), "p", b.substring(0, 8)); if (o != null) m = new String[] { o[0], o[1] + " Wi-Fi '" + ssid + "'", o[2] }; }
            long at = nowMs - (android.os.SystemClock.elapsedRealtime() - r.timestamp / 1000L);   // when this network last broadcast
            if (m != null) found.put(b, new String[] { m[0], m[1], m[2], String.valueOf(r.level), String.valueOf(at) });
        }
        return found;
    }

    private void gadgets(boolean acceptAll) throws JSONException {
        nearby = new JSONArray();
        java.util.Map<String, String[]> found = new java.util.LinkedHashMap<String, String[]>();   // row id -> {type, what, conf, via, baseline key, rssi, time}
        long nowMs = System.currentTimeMillis();
        for (java.util.Map.Entry<String, String[]> e : wifiGadgets().entrySet()) {
            String[] g = e.getValue();
            found.put("wifi " + e.getKey(), new String[] { g[0], g[1], g[2], "Wi-Fi", g[0] + " | wifi " + e.getKey(), g[3], g[4] });
        }
        for (java.util.Map.Entry<String, String[]> e : bleListen(5000).entrySet()) {
            String[] g = e.getValue();
            String key = TRACKERS.contains(g[0]) ? g[0] + " | ble" : g[0] + " | ble " + g[1];   // Bluetooth addresses change
            found.put("ble " + e.getKey(), new String[] { g[0], g[1], g[2], "Bluetooth", key, g[3], g[4] });
        }
        Set<String> keys = new HashSet<String>();
        for (String[] g : found.values()) keys.add(g[4]);
        Set<String> known;
        if (act == null && prefs.contains("gadgets")) known = new HashSet<String>(prefs.getStringSet("gadgets", new HashSet<String>()));   // widget: no listen, don't overwrite
        else {
            if (acceptAll) keys.addAll(prefs.getStringSet("gadgets", new HashSet<String>()));   // keep ones you already know that are quiet right now
            known = baseline("gadgets", keys, acceptAll);
        }

        // Pip's short memory (last hour) so the Gadgets tab can say when each one last broadcast; kept on this phone only
        JSONObject seen; try { seen = new JSONObject(prefs.getString("gadgetSeen", "{}")); } catch (JSONException x) { seen = new JSONObject(); }
        SimpleDateFormat iso = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ssXXX", Locale.US);
        for (java.util.Map.Entry<String, String[]> e : found.entrySet()) {
            String[] g = e.getValue(); JSONObject old = seen.optJSONObject(e.getKey());
            JSONObject o = new JSONObject();
            o.put("type", g[0]); o.put("label", QUIET.contains(g[0]) ? (g[0].equals("IBEACON") ? "shop beacon" : "smart speaker") : word(g[0])); o.put("what", g[1]); o.put("via", g[3]); o.put("conf", g[2]);
            o.put("key", g[4]); o.put("rssi", Integer.parseInt(g[5])); o.put("lastMs", Long.parseLong(g[6])); o.put("firstMs", old == null ? Long.parseLong(g[6]) : old.optLong("firstMs", Long.parseLong(g[6])));
            seen.put(e.getKey(), o);
        }
        JSONArray here = new JSONArray(), earlier = new JSONArray();
        for (java.util.Iterator<String> it = seen.keys(); it.hasNext();) {
            String id = it.next(); JSONObject o = seen.optJSONObject(id);
            if (o == null || nowMs - o.optLong("lastMs") > 3600000L) { it.remove(); continue; }
            String t = o.optString("type");
            JSONObject row = new JSONObject(o.toString());
            row.put("quiet", QUIET.contains(t) ? "not a worry" : TRACKERS.contains(t) ? "tracker" : "LOW".equals(o.optString("conf")) ? "chip maker only" : "");
            row.put("known", known.contains(o.optString("key"))); row.put("now", found.containsKey(id));
            row.put("last", iso.format(new Date(o.optLong("lastMs")))); row.put("first", iso.format(new Date(o.optLong("firstMs"))));
            (found.containsKey(id) ? here : earlier).put(row);
        }
        prefs.edit().putString("gadgetSeen", seen.toString()).apply();
        for (JSONArray a : new JSONArray[] { here, earlier }) {   // heard now first, strongest first
            java.util.List<JSONObject> l = new java.util.ArrayList<JSONObject>(); for (int i = 0; i < a.length(); i++) l.add(a.optJSONObject(i));
            java.util.Collections.sort(l, new java.util.Comparator<JSONObject>() { public int compare(JSONObject x, JSONObject y) { return y.optInt("rssi", -999) - x.optInt("rssi", -999); } });
            for (JSONObject o : l) nearby.put(o);
        }

        int quiet = 0;
        Set<String> raised = new HashSet<String>();
        for (java.util.Map.Entry<String, String[]> e : found.entrySet()) {
            String[] g = e.getValue();
            if (QUIET.contains(g[0])) continue;
            if (TRACKERS.contains(g[0]) || "LOW".equals(g[2]) || known.contains(g[4]) || !raised.add(g[4])) { quiet++; continue; }
            String w = word(g[0]);
            issue(g[0].equals("SKIMMER") || g[0].equals("HACKER") ? "high" : "warn", w + " nearby",
                "Pip heard a " + w + " over " + g[3] + ": " + g[1] + ". It's new since you last marked things safe. It may be a neighbour's or something passing by. If it's yours or expected, choose 'Mark changes as safe'.", "security");
        }
        if (found.isEmpty()) ok.put(act == null ? "Gadget check runs when you open Pip" : "No cameras, trackers or hacker gadgets heard nearby");
        else if (quiet > 0) ok.put(quiet + " gadget(s) nearby you already know about, or trackers passing by");
        if (act != null && !scanOk()) ok.put("Bluetooth gadget check needs the Nearby devices permission");
    }

    private boolean scanOk() {
        if (Build.VERSION.SDK_INT >= 31) return ctx.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED;
        return locationOk();
    }

    // ---------- helpers ----------
    // A standing condition (like an old security update) you've marked as safe. It comes back if it changes, or stops and starts again.
    private boolean settled(String key, boolean present, String value, boolean acceptAll) {
        if (!present) { if (prefs.contains(key)) prefs.edit().remove(key).apply(); return false; }
        if (acceptAll) prefs.edit().putString(key, value).apply();
        return acceptAll || value.equals(prefs.getString(key, null));
    }

    private Set<String> baseline(String key, Set<String> now, boolean acceptAll) {
        if (acceptAll || !prefs.contains(key)) {   // first look, or "mark as safe": remember what's there now
            prefs.edit().putStringSet(key, new HashSet<String>(now)).apply();
            return new HashSet<String>(now);
        }
        return new HashSet<String>(prefs.getStringSet(key, new HashSet<String>()));
    }

    private static Set<String> splitComponents(String s) {
        Set<String> out = new HashSet<String>();
        if (s == null) return out;
        for (String part : s.split(":")) { String p = part.trim(); if (p.isEmpty()) continue; int i = p.indexOf('/'); out.add(i > 0 ? p.substring(0, i) : p); }
        return out;
    }

    private static boolean isOpen(String capabilities) {
        if (capabilities == null) return false;
        String c = capabilities.toUpperCase(Locale.US);
        if (c.contains("WEP")) return true;
        return !(c.contains("WPA") || c.contains("RSN") || c.contains("SAE") || c.contains("OWE") || c.contains("EAP") || c.contains("PSK"));
    }

    private static String label(PackageManager pm, String pkg) {
        try { return String.valueOf(pm.getApplicationLabel(pm.getApplicationInfo(pkg, 0))); } catch (Exception e) { return pkg; }
    }

    @SuppressWarnings("deprecation")
    private static String installer(PackageManager pm, String pkg) {
        try {
            if (Build.VERSION.SDK_INT >= 30) return pm.getInstallSourceInfo(pkg).getInstallingPackageName();
            return pm.getInstallerPackageName(pkg);
        } catch (Exception e) { return null; }
    }

    private boolean locationOk() { return ctx.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED; }
    private boolean bluetoothOk() { return Build.VERSION.SDK_INT < 31 || ctx.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED; }
}
