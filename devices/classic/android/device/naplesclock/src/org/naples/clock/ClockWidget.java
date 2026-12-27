// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
package org.naples.clock;

import android.app.AlarmManager;
import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.provider.AlarmClock;
import android.text.format.DateFormat;
import android.view.View;
import android.widget.RemoteViews;

/** Time, date and the next alarm. A tap on the time opens the clock app, one on the date the calendar. */
public class ClockWidget extends AppWidgetProvider {
    /** An alarm further away than this is not shown: without its day the time alone would mislead. */
    private static final long NEAR_MS = 24 * 60 * 60 * 1000L;

    @Override
    public void onReceive(Context context, Intent intent) {
        super.onReceive(context, intent);
        if (!AppWidgetManager.ACTION_APPWIDGET_UPDATE.equals(intent.getAction())) {
            AppWidgetManager manager = AppWidgetManager.getInstance(context);
            manager.updateAppWidget(new ComponentName(context, ClockWidget.class), views(context));
        }
    }

    @Override
    public void onUpdate(Context context, AppWidgetManager manager, int[] ids) {
        manager.updateAppWidget(ids, views(context));
    }

    private static RemoteViews views(Context context) {
        RemoteViews views = new RemoteViews(context.getPackageName(), R.layout.clock);
        views.setLightBackgroundLayoutId(R.layout.clock_light);   // the launcher picks, by the wallpaper
        AlarmManager.AlarmClockInfo next = context.getSystemService(AlarmManager.class).getNextAlarmClock();
        boolean near = next != null && next.getTriggerTime() - System.currentTimeMillis() < NEAR_MS;
        views.setViewVisibility(R.id.alarm, near ? View.VISIBLE : View.GONE);
        if (near) {
            views.setTextViewText(R.id.alarm, context.getString(R.string.alarm,
                    DateFormat.getTimeFormat(context).format(next.getTriggerTime())));
        }
        views.setOnClickPendingIntent(R.id.time, open(context, 1, new Intent(AlarmClock.ACTION_SHOW_ALARMS)));
        views.setOnClickPendingIntent(R.id.day, open(context, 2,
                Intent.makeMainSelectorActivity(Intent.ACTION_MAIN, Intent.CATEGORY_APP_CALENDAR)));
        return views;
    }

    private static PendingIntent open(Context context, int code, Intent intent) {
        return PendingIntent.getActivity(context, code, intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK),
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
    }
}
