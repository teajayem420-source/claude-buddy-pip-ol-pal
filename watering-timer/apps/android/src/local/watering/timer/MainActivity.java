package local.watering.timer;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.app.PictureInPictureParams;
import android.app.RemoteAction;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.drawable.Icon;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Rational;
import android.view.Menu;
import android.view.MenuItem;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import java.util.ArrayList;
import java.util.List;
import org.json.JSONTokener;

/** Shows the timer's own app, and a floating window that reads and controls it. */
public class MainActivity extends Activity {
    static MainActivity current;

    // "state", "pick" and "widget" belong to the timer's page.
    private static final String READY =
            "typeof state!='undefined'&&state&&!shut&&!document.body.classList.contains('offline')";
    private static final String SUMMARY = "(function(){if(!(" + READY + "))return 'Not connected or not signed in';"
            + "return state.zones.map(function(z,i){return (i==pick?'> ':'   ')+z.name+'  '"
            + "+(z.pct>=0?z.pct+'%':'--')+(z.open?'  watering':'')}).join('\\n')"
            + "+'\\n'+document.querySelector('#msg').textContent})()";

    private final Handler handler = new Handler(Looper.getMainLooper());
    private WebView web;
    private TextView pip, problem;
    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            web.evaluateJavascript(SUMMARY, v -> {
                try {
                    Object o = new JSONTokener(v).nextValue();
                    pip.setText(o instanceof String ? (String) o : "Not connected");
                } catch (Exception e) {
                    pip.setText("Not connected");
                }
            });
            handler.postDelayed(this, 1000);
        }
    };

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        current = this;
        web = new WebView(this);
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setDomStorageEnabled(true);
        web.getSettings().setAllowFileAccess(false);
        web.getSettings().setAllowContentAccess(false);
        web.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
                // Stay on the timer, whatever the page says.
                Uri to = r.getUrl(), home = Uri.parse(Store.address(MainActivity.this));
                return !("http".equals(to.getScheme()) && home.getAuthority() != null
                        && home.getAuthority().equals(to.getAuthority()));
            }

            @Override
            public void onReceivedError(WebView v, WebResourceRequest r, WebResourceError e) {
                if (!r.isForMainFrame()) return;
                problem.setText("Could not reach the timer.\n\nCheck that this phone is on the same Wi-Fi. "
                        + "If watering.local does not work, use Setup to enter the number address.\n\nTap to try again.");
                problem.setVisibility(View.VISIBLE);
            }
        });
        pip = label(Color.parseColor("#131a16"), Color.parseColor("#e6eee8"), 13);
        problem = label(Color.parseColor("#f3f5f1"), Color.parseColor("#1c2a22"), 17);
        problem.setOnClickListener(v -> open());
        FrameLayout f = new FrameLayout(this);
        f.addView(web);
        f.addView(problem);
        f.addView(pip);
        setContentView(f);
        if (Store.address(this).isEmpty()) setUp();
        else open();
    }

    private TextView label(int back, int ink, int size) {
        TextView t = new TextView(this);
        t.setBackgroundColor(back);
        t.setTextColor(ink);
        t.setTextSize(size);
        t.setPadding(24, 24, 24, 24);
        t.setVisibility(View.GONE);
        return t;
    }

    private void open() {
        problem.setVisibility(View.GONE);
        web.loadUrl(Store.address(this) + "/");
    }

    private void setUp() {
        EditText address = new EditText(this), key = new EditText(this);
        String old = Store.address(this);
        address.setText(old.isEmpty() ? "http://watering.local" : old);
        address.setHint("Address");
        key.setHint("Widget key (optional)");
        key.setText(Store.key(this));
        for (EditText e : new EditText[] {address, key}) {
            e.setSingleLine(true);
            e.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_URI);
        }
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(48, 16, 48, 0);
        box.addView(address);
        box.addView(key);
        new AlertDialog.Builder(this)
                .setTitle("Timer address")
                .setMessage("The widget key is for the home-screen widget. In the app press Show widget key to get it.")
                .setView(box)
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Save", (d, w) -> {
                    String a = Store.clean(address.getText().toString()), k = key.getText().toString().trim();
                    if (a == null || !(k.isEmpty() || k.matches("[0-9a-f]{32}"))) {
                        Toast.makeText(this, "Check the address and the 32-character key", Toast.LENGTH_LONG).show();
                        return;
                    }
                    Store.prefs(this).edit().putString("address", a).putString("key", k).apply();
                    open();
                    TimerWidget.refresh(this);
                })
                .show();
    }

    @Override
    public boolean onCreateOptionsMenu(Menu m) {
        m.add(0, 1, 0, "Float").setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM);
        m.add(0, 2, 1, "Setup");
        return true;
    }

    @Override
    public boolean onOptionsItemSelected(MenuItem i) {
        if (i.getItemId() == 2) setUp();
        else if (i.getItemId() == 1) floating();
        return true;
    }

    private void floating() {
        if (!getPackageManager().hasSystemFeature(PackageManager.FEATURE_PICTURE_IN_PICTURE)) {
            Toast.makeText(this, "This phone has no floating windows", Toast.LENGTH_LONG).show();
            return;
        }
        List<RemoteAction> actions = new ArrayList<>();
        actions.add(action("next", "Next zone", android.R.drawable.ic_media_next));
        actions.add(action("run", "Run 5 min", android.R.drawable.ic_media_play));
        actions.add(action("stop", "Stop", android.R.drawable.ic_media_pause));
        try {
            enterPictureInPictureMode(new PictureInPictureParams.Builder()
                    .setAspectRatio(new Rational(4, 3)).setActions(actions).build());
        } catch (IllegalStateException e) {
            Toast.makeText(this, "Floating windows are turned off for this app", Toast.LENGTH_LONG).show();
        }
    }

    private RemoteAction action(String name, String title, int icon) {
        Intent i = new Intent(this, PipReceiver.class).setAction(name);
        return new RemoteAction(Icon.createWithResource(this, icon), title, title, PendingIntent.getBroadcast(
                this, 0, i, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
    }

    /** Run only runs and Stop only stops. The timer applies its own sun and drought checks. */
    void pipButton(String name) {
        if (name == null || !isInPictureInPictureMode()) return;
        String js;
        if (name.equals("next")) {
            js = "pipPick(1)";
        } else {
            String want = name.equals("run") ? "!on&&!d.no" : "on";
            js = "var z=state.zones[pick],d=widget('z'+pick),on=!!(z.manual||z.job);if(" + want + ")d.go()";
        }
        web.evaluateJavascript("(function(){if(" + READY + "){" + js + "}})()", null);
    }

    @Override
    public void onPictureInPictureModeChanged(boolean in, Configuration c) {
        super.onPictureInPictureModeChanged(in, c);
        handler.removeCallbacks(tick);
        pip.setVisibility(in ? View.VISIBLE : View.GONE);
        if (getActionBar() != null) {
            if (in) getActionBar().hide();
            else getActionBar().show();
        }
        if (in) tick.run();
    }

    @Override
    protected void onStart() {
        super.onStart();
        web.onResume();
    }

    @Override
    protected void onStop() {
        super.onStop();
        web.onPause();
        CookieManager.getInstance().flush();
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacks(tick);
        if (current == this) current = null;
        web.destroy();
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        if (web.canGoBack()) web.goBack();
        else super.onBackPressed();
    }
}
