package local.watering.timer;

import android.content.Context;
import android.content.SharedPreferences;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Saved address and read-only widget key, private to this app. */
final class Store {
    private static final Pattern ADDRESS =
            Pattern.compile("(?:http://)?([A-Za-z0-9.-]+(?::[0-9]{1,5})?)/?");

    private Store() {}

    static SharedPreferences prefs(Context c) {
        return c.getSharedPreferences("timer", Context.MODE_PRIVATE);
    }

    static String address(Context c) {
        return prefs(c).getString("address", "");
    }

    static String key(Context c) {
        return prefs(c).getString("key", "");
    }

    /** Returns null when the text is not a plain http address. */
    static String clean(String text) {
        Matcher m = ADDRESS.matcher(text.trim());
        return m.matches() ? "http://" + m.group(1) : null;
    }
}
