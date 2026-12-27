// SPDX-License-Identifier: GPL-3.0-only
package org.rldraw.mobile;

import android.view.MotionEvent;
import org.qtproject.qt.android.bindings.QtActivity;
import java.util.concurrent.atomic.AtomicLongArray;

public final class DrawActivity extends QtActivity {
    // Qt 6.7 forwards stylus position, pressure and event time, but drops
    // AXIS_TILT. Pair the missing axes with the matching Qt tablet event.
    private static final AtomicLongArray tilts = new AtomicLongArray(64);

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        int tool = event.getToolType(0);
        if (tool == MotionEvent.TOOL_TYPE_STYLUS || tool == MotionEvent.TOOL_TYPE_ERASER) {
            double azimuth = event.getOrientation();
            double tilt = Math.toDegrees(event.getAxisValue(MotionEvent.AXIS_TILT));
            int x = (int) Math.round(tilt * Math.sin(azimuth) * 100);
            int y = (int) Math.round(-tilt * Math.cos(azimuth) * 100);
            long time = event.getEventTime();
            tilts.set((int) time & 63, (time << 32) | ((x & 65535L) << 16) | (y & 65535L));
        }
        return super.dispatchTouchEvent(event);
    }

    public static int tiltAt(long time) {
        long sample = tilts.get((int) time & 63);
        return (int) (sample >>> 32) == (int) time ? (int) sample : 0;
    }
}
