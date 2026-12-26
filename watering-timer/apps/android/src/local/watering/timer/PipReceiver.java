package local.watering.timer;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/** Buttons of the floating window. Not exported, so only this app can trigger it. */
public class PipReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context c, Intent i) {
        MainActivity a = MainActivity.current;
        if (a != null) a.pipButton(i.getAction());
    }
}
