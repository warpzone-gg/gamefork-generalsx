package gg.warpzone.cncgenerals;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.List;

/** Reports crashes of the game process to the developers through warpzone.gg's feedback API (fire-and-forget, no
 *  personal data): Java exceptions directly, native crashes (the engine) on the next start
 *  from Android's exit records (API 30+): the crashing thread's backtrace and the game's last
 *  log lines, decoded from the tombstone (Tombstone.java). */
final class CrashReporter {
    private static final String URL_REPORT = "https://warpzone.gg/api/v1/feedback";
    private CrashReporter() {}

    static void install(final Context c, boolean checkExits) {
        final Thread.UncaughtExceptionHandler prev = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((t, e) -> {
            StringBuilder sb = new StringBuilder(e.toString());
            for (StackTraceElement s : e.getStackTrace()) sb.append("\n  at ").append(s);
            post(c, "Android Java crash: " + e.getClass().getSimpleName(), sb.toString(), true);
            if (prev != null) prev.uncaughtException(t, e);
        });
        if (checkExits) checkPreviousExit(c);
    }

    private static void checkPreviousExit(final Context c) {
        if (Build.VERSION.SDK_INT < 30) return;
        new Thread(() -> {
            try {
                SharedPreferences p = c.getSharedPreferences("crash", Context.MODE_PRIVATE);
                long seen = p.getLong("seen", 0);
                ActivityManager am = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
                List<ApplicationExitInfo> list = am.getHistoricalProcessExitReasons(c.getPackageName(), 0, 5);
                long newest = seen;
                // A crash from before the last update is reported on the updated app's first start;
                // say so, or it reads as a crash of the new version (0.11.0's Mali crash came in as 0.11.1).
                long updated = 0;
                try { updated = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).lastUpdateTime; } catch (Exception ignored) {}
                for (ApplicationExitInfo i : list) {
                    if (i.getTimestamp() <= seen) continue;
                    newest = Math.max(newest, i.getTimestamp());
                    int r = i.getReason();
                    if (r != ApplicationExitInfo.REASON_CRASH_NATIVE && r != ApplicationExitInfo.REASON_CRASH
                            && r != ApplicationExitInfo.REASON_ANR) continue;
                    String trace = "";
                    try (InputStream in = i.getTraceInputStream()) {
                        if (in != null) {
                            ByteArrayOutputStream bo = new ByteArrayOutputStream();
                            byte[] b = new byte[8192];
                            int n;
                            while ((n = in.read(b)) > 0 && bo.size() < (8 << 20)) bo.write(b, 0, n);
                            byte[] all = bo.toByteArray();
                            String t = r == ApplicationExitInfo.REASON_CRASH_NATIVE ? Tombstone.decode(all) : null;
                            trace = t != null ? t : new String(all, 0, Math.min(all.length, 6000), StandardCharsets.UTF_8);
                        }
                    } catch (Exception ignored) {}
                    if (trace.length() > 12000) trace = trace.substring(0, 12000);
                    String kind = r == ApplicationExitInfo.REASON_ANR ? "ANR" : r == ApplicationExitInfo.REASON_CRASH ? "Java crash" : "native crash";
                    boolean old = updated > 0 && i.getTimestamp() < updated;
                    post(c, "Android " + kind + (old ? " (in the version before the last update)" : ""),
                            (old ? "Crashed before this version was installed: a crash of the previous version.\n" : "")
                            + i.getDescription() + "\n" + trace, false);
                }
                if (newest != seen) p.edit().putLong("seen", newest).apply();
            } catch (Exception ignored) {}
        }).start();
    }

    private static String json(String s) {
        StringBuilder b = new StringBuilder("\"");
        for (char ch : s.toCharArray()) {
            if (ch == '"' || ch == '\\') b.append('\\').append(ch);
            else if (ch == '\n') b.append("\\n");
            else if (ch < 0x20) b.append(' ');
            else b.append(ch);
        }
        return b.append('"').toString();
    }

    static void post(Context c, String title, String detail, boolean wait) {
        String version = "?";
        try { version = c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName; } catch (Exception ignored) {}
        final String body = "{\"game\":\"command-conquer-generals\",\"kind\":\"crash\",\"title\":" + json(title)
                + ",\"detail\":" + json("android " + Build.MANUFACTURER + " " + Build.MODEL + " API " + Build.VERSION.SDK_INT
                + " " + Build.HARDWARE + "\n" + detail) + ",\"version\":" + json(version)
                + ",\"client\":\"cnc-generals android\"}";
        Thread t = new Thread(() -> {
            try {
                HttpURLConnection h = (HttpURLConnection) new URL(URL_REPORT).openConnection();
                h.setConnectTimeout(8000); h.setReadTimeout(8000);
                h.setRequestMethod("POST"); h.setDoOutput(true);
                h.setRequestProperty("content-type", "application/json");
                try (OutputStream o = h.getOutputStream()) { o.write(body.getBytes(StandardCharsets.UTF_8)); }
                h.getResponseCode();
                h.disconnect();
            } catch (Exception ignored) {}
        });
        t.start();
        if (wait) try { t.join(5000); } catch (InterruptedException ignored) {}
    }
}
