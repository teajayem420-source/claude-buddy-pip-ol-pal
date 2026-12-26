package com.pip.buddy;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Bundle;
import android.webkit.GeolocationPermissions;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

// Pip's Android app: shows Pip's page (bundled inside the app) full screen.
public class MainActivity extends Activity {
    private WebView web;
    private PipListener listener;    // shares gadgets this phone hears with Pip on your PC, once linked
    private GeolocationPermissions.Callback pendingCallback;
    private String pendingOrigin;
    private String openPanel;        // a home-screen widget button asked for this panel (joke, food, gas, guard, games)
    private boolean pageReady;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        web = new WebView(this);
        setContentView(web);

        WebSettings s = web.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);          // Pip remembers games, prices and stories
        s.setGeolocationEnabled(true);         // food and gas near you
        s.setAllowFileAccess(true);
        s.setAllowUniversalAccessFromFileURLs(true);   // lets Pip's own page ask OpenStreetMap for places
        s.setMediaPlaybackRequiresUserGesture(false);  // so Pip-Guard can growl when it finds something
        PipGuard guard = new PipGuard(this, this);
        listener = new PipListener(this, guard);
        web.addJavascriptInterface(listener, "PipListenNative");
        web.addJavascriptInterface(guard, "PipGuardNative");   // Pip-Guard's phone checks (read-only)
        web.addJavascriptInterface(new PipWidgetBridge(this), "PipWidgetNative");  // keeps the home-screen widget looking like Pip

        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                String url = request.getUrl().toString();
                if (url.startsWith("file:")) return false;
                // map and web links open in your maps app or browser
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
                return true;
            }
            @Override
            public void onPageFinished(WebView view, String url) { pageReady = true; deliverOpen(); }
        });

        web.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onGeolocationPermissionsShowPrompt(String origin, GeolocationPermissions.Callback callback) {
                if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED) {
                    callback.invoke(origin, true, false);
                } else {
                    pendingCallback = callback;
                    pendingOrigin = origin;
                    requestPermissions(new String[] { Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION }, 1);
                }
            }
        });

        openPanel = getIntent().getStringExtra("open");
        if (saved != null) web.restoreState(saved);
        else web.loadUrl("file:///android_asset/index.html");
    }

    @Override
    protected void onResume() { super.onResume(); listener.resume(); }
    @Override
    protected void onPause() { listener.pause(); super.onPause(); }
    @Override
    protected void onDestroy() { listener.close(); super.onDestroy(); }

    @Override
    protected void onNewIntent(Intent intent) {   // widget button tapped while Pip was already open
        super.onNewIntent(intent);
        setIntent(intent);
        openPanel = intent.getStringExtra("open");
        deliverOpen();
    }

    private void deliverOpen() {
        if (!pageReady || openPanel == null) return;
        String p = openPanel.replaceAll("[^a-z]", "");
        openPanel = null;
        web.evaluateJavascript("setTimeout(function(){ window.pipOpen && pipOpen('" + p + "') }, 400)", null);
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        if (code == 2) {   // Pip-Guard asked for Wi-Fi and Bluetooth access
            web.evaluateJavascript("window.pipGuardPerms && pipGuardPerms()", null);
            return;
        }
        if (pendingCallback != null) {
            boolean granted = false;
            for (int r : results) if (r == PackageManager.PERMISSION_GRANTED) granted = true;
            pendingCallback.invoke(pendingOrigin, granted, false);
            pendingCallback = null;
        }
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        web.saveState(out);
    }

    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack();
        else super.onBackPressed();
    }
}
