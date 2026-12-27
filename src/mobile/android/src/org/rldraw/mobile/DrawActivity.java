// SPDX-License-Identifier: GPL-3.0-only
package org.rldraw.mobile;

import android.view.MotionEvent;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.net.Uri;
import android.provider.MediaStore;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;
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

    // Android 10+ allows creating our own pictures without requesting
    // permission to read the user's photo collection.
    public static boolean savePicture(Context context, String path) {
        ContentResolver resolver = context.getContentResolver();
        ContentValues row = new ContentValues();
        row.put(MediaStore.Images.Media.DISPLAY_NAME, "RL-Draw-" + System.currentTimeMillis() + ".png");
        row.put(MediaStore.Images.Media.MIME_TYPE, "image/png");
        row.put(MediaStore.Images.Media.RELATIVE_PATH, "Pictures/RL Draw");
        row.put(MediaStore.Images.Media.IS_PENDING, 1);
        Uri uri = null;
        try {
            uri = resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, row);
            if (uri == null) return false;
            try (FileInputStream input = new FileInputStream(path);
                 OutputStream output = resolver.openOutputStream(uri)) {
                if (output == null) throw new IOException();
                byte[] buffer = new byte[65536];
                int count;
                while ((count = input.read(buffer)) != -1)
                    output.write(buffer, 0, count);
            }
            row.clear();
            row.put(MediaStore.Images.Media.IS_PENDING, 0);
            if (resolver.update(uri, row, null, null) != 1) throw new IOException();
            return true;
        } catch (IOException | RuntimeException failure) {
            if (uri != null) {
                try { resolver.delete(uri, null, null); } catch (RuntimeException ignored) {}
            }
            return false;
        }
    }

    public static int tiltAt(long time) {
        long sample = tilts.get((int) time & 63);
        return (int) (sample >>> 32) == (int) time ? (int) sample : 0;
    }
}
