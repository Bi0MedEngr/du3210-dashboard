package com.bi0medengr.launchpad;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

public class BootReceiver extends BroadcastReceiver {
    @Override public void onReceive(Context c, Intent i) {
        if (Intent.ACTION_BOOT_COMPLETED.equals(i.getAction()))
            c.startActivity(new Intent(c, PadActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }
}
