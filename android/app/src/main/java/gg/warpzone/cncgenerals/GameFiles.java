package gg.warpzone.cncgenerals;

import android.content.Context;
import android.content.pm.PackageManager;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLSurface;
import android.opengl.GLES20;
import android.os.Build;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Where the player's imported game files live: <app external files>/game (Zero Hour) with
 *  game/ZH_Generals (the base game Zero Hour needs), the layout of the Steam install. */
final class GameFiles {
    private GameFiles() {}

    static File root(Context c) {
        File ext = c.getExternalFilesDir(null);
        if (ext == null) ext = c.getFilesDir();
        return new File(ext, "game");
    }

    static File base(Context c) { return new File(root(c), "ZH_Generals"); }

    /** Case-insensitive lookup of a file directly in dir. */
    static File find(File dir, String name) {
        String[] names = dir.list();
        if (names == null) return null;
        for (String n : names) if (n.equalsIgnoreCase(name)) return new File(dir, n);
        return null;
    }

    static boolean hasZeroHour(Context c) { return find(root(c), "INIZH.big") != null; }
    static boolean hasBaseGame(Context c) { return find(base(c), "INI.big") != null; }
    /** Why this device cannot run the game, or null. Two renderers: DXVK 2.6 needs Vulkan 1.3
     *  (Adreno GPUs, /dev/kgsl-3d0, get Mesa Turnip from the app whatever their own driver
     *  has); DXVK 1.x (libdxvk1_d3d8.so) runs on Vulkan 1.1 with DXT decoded on the CPU
     *  (Galaxy A51, Mali-G72). Below Vulkan 1.1 there is nothing to run on. */
    static String gpuProblem(Context c) {
        if (turnip()) return null;
        PackageManager pm = c.getPackageManager();
        if (pm.hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION, 0x401000)) return null;
        String v = pm.hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION, 0x400000) ? "Vulkan 1.0"
                : c.getString(R.string.no_vulkan);
        return c.getString(R.string.gpu_unsupported, Build.MANUFACTURER + " " + Build.MODEL + " (" + Build.HARDWARE + ")", v);
    }

    /** The D3D8 library for this device: DXVK 2.6 (libdxvk_d3d8.so) on Adreno or Vulkan 1.3,
     *  else DXVK 1.x. "renderer" = "dxvk1" / "dxvk2" (intent extra) forces one, for tests. */
    static String d3d8Library(Context c, String forced) {
        if ("dxvk1".equals(forced)) return "libdxvk1_d3d8.so";
        if ("dxvk2".equals(forced)) return "libdxvk_d3d8.so";
        if (turnip()) return "libdxvk_d3d8.so";
        PackageManager pm = c.getPackageManager();
        return pm.hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION, 0x403000)
                ? "libdxvk_d3d8.so" : "libdxvk1_d3d8.so";
    }

    private static Boolean sTurnip;

    /** Mesa Turnip (bundled) runs on Adreno 6xx/7xx only. Older Adreno (OnePlus 5T, Adreno 540:
     *  DXVK found no adapter with Turnip loaded) keep their own driver and get DXVK 1.x. */
    static synchronized boolean turnip() {
        if (sTurnip == null) {
            int gen = new File("/dev/kgsl-3d0").exists() ? adrenoGeneration() : -1;
            sTurnip = gen != -1 && (gen == 0 || gen >= 6);
        }
        return sTurnip;
    }

    /** First digit of the Adreno model (5 for Adreno 540), 0 when unknown, -1 when not Adreno. */
    private static int adrenoGeneration() {
        String model = null;
        try {
            model = new String(Files.readAllBytes(new File("/sys/class/kgsl/kgsl-3d0/gpu_model").toPath()),
                    StandardCharsets.UTF_8);
        } catch (Exception | Error e) {}
        if (model == null || !model.toLowerCase().contains("adreno")) model = glRenderer();
        if (model == null) return 0;
        if (!model.toLowerCase().contains("adreno")) return -1;
        Matcher m = Pattern.compile("(\\d)\\d\\d").matcher(model);
        return m.find() ? m.group(1).charAt(0) - '0' : 0;
    }

    /** GL_RENDERER of a throwaway 1x1 pbuffer context ("Adreno (TM) 540"), or null. */
    private static String glRenderer() {
        EGLDisplay d = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
        if (d == EGL14.EGL_NO_DISPLAY || !EGL14.eglInitialize(d, null, 0, null, 0)) return null;
        try {
            EGLConfig[] cfg = new EGLConfig[1];
            int[] n = new int[1];
            int[] attr = { EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT,
                    EGL14.EGL_SURFACE_TYPE, EGL14.EGL_PBUFFER_BIT, EGL14.EGL_NONE };
            if (!EGL14.eglChooseConfig(d, attr, 0, cfg, 0, 1, n, 0) || n[0] < 1) return null;
            EGLContext ctx = EGL14.eglCreateContext(d, cfg[0], EGL14.EGL_NO_CONTEXT,
                    new int[] { EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE }, 0);
            if (ctx == EGL14.EGL_NO_CONTEXT) return null;
            EGLSurface surf = EGL14.eglCreatePbufferSurface(d, cfg[0],
                    new int[] { EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE }, 0);
            try {
                if (surf == EGL14.EGL_NO_SURFACE || !EGL14.eglMakeCurrent(d, surf, surf, ctx)) return null;
                String r = GLES20.glGetString(GLES20.GL_RENDERER);
                EGL14.eglMakeCurrent(d, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
                return r;
            } finally {
                if (surf != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(d, surf);
                EGL14.eglDestroyContext(d, ctx);
            }
        } finally {
            EGL14.eglTerminate(d);
        }
    }

    static boolean ready(Context c) { return hasZeroHour(c) && hasBaseGame(c); }
}
