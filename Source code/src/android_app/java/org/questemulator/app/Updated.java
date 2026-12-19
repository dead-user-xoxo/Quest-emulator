// SPDX-License-Identifier: GPL-3.0-or-later
package org.questemulator.app;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;

// Quest Emulator's own Update installs the new APK over this one, and Android stops the
// running launcher to do it. Once the new version is in place, it opens again, as
// the PC updaters restart Quest Emulator. Only after an update the launcher started.
public final class Updated extends BroadcastReceiver {
    static final String PREFS = "update";
    static final String RESTART = "restart";

    static void restartAfterInstall(Context context) {
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean(RESTART, true).commit();
    }

    @Override
    public void onReceive(Context context, Intent intent) {
        if (!Intent.ACTION_MY_PACKAGE_REPLACED.equals(intent.getAction())) return;
        SharedPreferences prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        if (!prefs.getBoolean(RESTART, false)) return;
        prefs.edit().remove(RESTART).commit();
        Intent open = new Intent(context, QuestEmulatorActivity.class);
        open.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        try {
            context.startActivity(open);
        } catch (Exception ignored) {
            // Android may refuse an activity start from the background; Quest Emulator stays closed.
        }
    }
}
