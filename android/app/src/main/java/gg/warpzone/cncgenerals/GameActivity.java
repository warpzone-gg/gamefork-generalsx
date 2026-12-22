package gg.warpzone.cncgenerals;

import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.os.Bundle;
import android.system.Os;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.libsdl.app.SDLActivity;

/** The game: SDL3 loads libmain.so (GeneralsX, Zero Hour) and runs its SDL_main. The
 *  environment the desktop start programs set is set here before the library loads. */
public class GameActivity extends SDLActivity {

    /** The mode this process started in (WarpzoneVanilla.h reads it once per process). */
    private static boolean sVanilla;

    /** Vanilla mode (launcher 0.3.60+): the boolean extra warpzone.vanilla, or
     *  --warpzone-vanilla in warpzone.args / args. */
    private static boolean vanilla(Intent i) {
        if (i == null) return false;
        if (i.getBooleanExtra("warpzone.vanilla", false)) return true;
        String[] wz = i.getStringArrayExtra("warpzone.args");
        if (wz != null && Arrays.asList(wz).contains("--warpzone-vanilla")) return true;
        String t = i.getStringExtra("args");
        return t != null && Arrays.asList(t.trim().split("\\s+")).contains("--warpzone-vanilla");
    }

    @Override
    protected void onCreate(Bundle state) {
        CrashReporter.install(getApplicationContext(), false);
        try {
            prepare();
        } catch (Exception e) {
            CrashReporter.post(getApplicationContext(), "Android start failed", e.toString(), false);
        }
        super.onCreate(state);
        // tests on a locked device: am start ... --ez test.showWhenLocked true
        Intent i = getIntent();
        if (i != null && i.getBooleanExtra("test.showWhenLocked", false)) {
            setShowWhenLocked(true);
            setTurnScreenOn(true);
        }
    }

    private void prepare() throws Exception {
        File files = getFilesDir();
        File data = GameFiles.root(this);
        // Our own files from the APK: fonts (Liberation for Arial etc.), dxvk.conf and
        // generalsx.big (GeneralsX's own archive, mounted over the game's), once per version.
        String ver = getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        SharedPreferences p = getSharedPreferences("assets", MODE_PRIVATE);
        if (!ver.equals(p.getString("version", ""))) {
            AssetManager am = getAssets();
            File fonts = new File(files, "fonts");
            fonts.mkdirs();
            for (String f : am.list("fonts")) copy(am, "fonts/" + f, new File(fonts, f));
            copy(am, "dxvk.conf", new File(files, "dxvk.conf"));
            copy(am, "generalsx.big", new File(data, "generalsx.big"));
            p.edit().putString("version", ver).apply();
        }
        Os.setenv("CNC_GENERALS_ZH_PATH", data.getAbsolutePath(), true);
        Os.setenv("CNC_GENERALS_PATH", GameFiles.base(this).getAbsolutePath(), true);
        Os.setenv("HOME", files.getAbsolutePath(), true);
        Os.setenv("XDG_DATA_HOME", files.getAbsolutePath(), true);
        Os.setenv("WARPZONE_HOME", new File(files, "warpzone").getAbsolutePath(), true);
        Os.setenv("GX_BUNDLE_FONTS", new File(files, "fonts").getAbsolutePath(), true);
        Os.setenv("DXVK_WSI_DRIVER", "SDL3", true);
        Os.setenv("DXVK_CONFIG_FILE", new File(files, "dxvk.conf").getAbsolutePath(), true);
        Os.setenv("DXVK_LOG_LEVEL", "warn", false);
        Os.setenv("DXVK_LOG_PATH", "none", false);
        // DXVK 1.x (Mali ...) compiles each pipeline at the first draw that needs it, 50-300 ms on a
        // Mali: without a state cache every new effect in a fight stalled the game again in every
        // session. The cache file (app_process64.dxvk-cache) is precompiled at start.
        File ext = getExternalFilesDir(null);
        File cache = new File(ext != null ? ext : files, "dxvk-cache");
        cache.mkdirs();
        // seeded with the pipelines of a few skirmishes on a Galaxy A51, so the first fights do not
        // compile them; DXVK skips entries another GPU cannot use and appends its own
        File cacheFile = new File(cache, "app_process64.dxvk-cache");
        if (!cacheFile.exists()) {
            try { copy(getAssets(), "mali-seed.dxvk-cache", cacheFile); } catch (Exception e) { cacheFile.delete(); }
        }
        Os.setenv("DXVK_STATE_CACHE_PATH", cache.getAbsolutePath(), false);
        Intent i = getIntent();
        Os.setenv("WARPZONE_TURNIP", GameFiles.turnip() ? "1" : "0", true);
        Os.setenv("WARPZONE_D3D8_LIB", GameFiles.d3d8Library(this, i != null ? i.getStringExtra("renderer") : null), true);
        // tests: am start ... --es env "DXVK_LOG_LEVEL=info DXVK_WARPZONE_MALI=1"
        String env = i != null ? i.getStringExtra("env") : null;
        if (env != null)
            for (String kv : env.trim().split("\\s+"))
                if (kv.indexOf('=') > 0) Os.setenv(kv.substring(0, kv.indexOf('=')), kv.substring(kv.indexOf('=') + 1), true);
        String players = i != null ? i.getStringExtra("warpzone.players") : null;
        String identity = i != null ? i.getStringExtra("warpzone.identity") : null;
        String server = i != null ? i.getStringExtra("warpzone.server") : null;
        Os.setenv("CNC_WZ_PLAYERS", players != null ? players : "", true);
        Os.setenv("CNC_WZ_IDENTITY", identity != null ? identity : "", true);
        if (server != null && !server.isEmpty()) Os.setenv("WARPZONE_SERVER", server, true);
        // always set: a process keeps its environment, a plain Play must not inherit Vanilla
        String[] wz = i != null ? i.getStringArrayExtra("warpzone.args") : null;
        Os.setenv("WARPZONE_ARGS", wz != null ? String.join("\n", wz) : "", true);
        sVanilla = vanilla(i);
        Os.setenv("WARPZONE_VANILLA", sVanilla ? "1" : "0", true);
        // tests: --ez test.exportReplays true copies the player's replays (internal storage, which
        // adb cannot read in a release build) to <external files>/replays/ for a perf replay
        if (i != null && i.getBooleanExtra("test.exportReplays", false)) {
            File out = new File(getExternalFilesDir(null), "replays");
            out.mkdirs();
            exportReplays(files, out);
        }
    }

    private static void exportReplays(File dir, File out) throws Exception {
        File[] list = dir.listFiles();
        if (list == null) return;
        for (File f : list) {
            if (f.isDirectory()) exportReplays(f, out);
            else if (f.getName().endsWith(".rep")) {
                try (InputStream in = new java.io.FileInputStream(f);
                     OutputStream o = new FileOutputStream(new File(out, f.getName()))) {
                    byte[] b = new byte[1 << 16];
                    int n;
                    while ((n = in.read(b)) > 0) o.write(b, 0, n);
                }
            }
        }
    }

    private static void copy(AssetManager am, String name, File dst) throws Exception {
        File parent = dst.getParentFile();
        if (parent != null) parent.mkdirs();
        try (InputStream in = am.open(name); OutputStream out = new FileOutputStream(dst)) {
            byte[] b = new byte[1 << 16];
            int n;
            while ((n = in.read(b)) > 0) out.write(b, 0, n);
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "main" };
    }

    /** Engine arguments: the launcher's warpzone.args (--warpzone-join/-code/-host/-players),
     *  plus "args" (one string) for tests: am start ... --es args "-noshellmap". */
    @Override
    protected String[] getArguments() {
        List<String> a = new ArrayList<>();
        Intent i = getIntent();
        if (i != null) {
            String[] wz = i.getStringArrayExtra("warpzone.args");
            if (wz != null) a.addAll(Arrays.asList(wz));
            String t = i.getStringExtra("args");
            if (t != null && !t.trim().isEmpty()) a.addAll(Arrays.asList(t.trim().split("\\s+")));
        }
        return a.toArray(new String[0]);
    }

    /** SDL replaces the manifest's orientation when it creates the window (portrait when the
     *  phone was held upright at start, or "any" for a resizable window). An RTS in portrait
     *  makes no sense: always landscape, either way up. */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /** The launcher restarts a running game into a room (FLAG_ACTIVITY_CLEAR_TOP with new
     *  warpzone.args) or in the other mode (Vanilla / Play): the engine reads its arguments
     *  and vanilla mode once, so start a fresh process. */
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent != null && (intent.hasExtra("warpzone.args") || intent.hasExtra("warpzone.players")
                || vanilla(intent) != sVanilla)) {
            Intent r = new Intent(this, SetupActivity.class);
            if (intent.getExtras() != null) r.putExtras(intent.getExtras());
            r.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startActivity(r);
            android.os.Process.killProcess(android.os.Process.myPid());
        }
    }
}
