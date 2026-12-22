package gg.warpzone.cncgenerals;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Launch activity. With the game files in place it starts the game at once; otherwise the
 *  player picks the folder of their own Zero Hour (Steam, EA App, The First Decade, the CDs)
 *  — sent by the Warpzone launcher from another device it is in Download/Warpzone/
 *  command-conquer-generals — and the .big archives and Data/ folders are copied into the
 *  app's own storage. Nothing of the game ships with the app. */
public class SetupActivity extends Activity {
    private static final int PICK = 1;
    private static final String START_URI =
            "content://com.android.externalstorage.documents/document/primary%3ADownload%2FWarpzone%2Fcommand-conquer-generals";

    private TextView text;
    private Button pick;
    private ProgressBar bar;
    private volatile boolean copying;
    private final Handler ui = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        CrashReporter.install(getApplicationContext(), true);
        String gpu = GameFiles.gpuProblem(this);
        if (gpu != null) {
            unsupported(gpu);
            return;
        }
        if (GameFiles.ready(this) && !getIntent().getBooleanExtra("setup", false)) {
            startGame();
            return;
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setGravity(Gravity.CENTER);
        l.setPadding(64, 48, 64, 48);
        l.setBackgroundColor(Color.rgb(16, 20, 28));
        TextView title = new TextView(this);
        title.setText("Command & Conquer: Generals – Zero Hour");
        title.setTextSize(24);
        title.setTextColor(Color.WHITE);
        title.setGravity(Gravity.CENTER);
        l.addView(title);
        text = new TextView(this);
        text.setTextSize(16);
        text.setTextColor(Color.rgb(200, 205, 215));
        text.setGravity(Gravity.CENTER);
        text.setPadding(0, 32, 0, 32);
        l.addView(text);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setVisibility(View.GONE);
        l.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        pick = new Button(this);
        pick.setText(getString(R.string.pick_folder));
        pick.setOnClickListener(v -> openPicker());
        l.addView(pick);
        setContentView(l);
        explain();
    }

    /** The graphics chip cannot run the renderer (DXVK): say so plainly instead of copying
     *  3 GB and crashing at the first frame. */
    private void unsupported(String why) {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setGravity(Gravity.CENTER);
        l.setPadding(64, 48, 64, 48);
        l.setBackgroundColor(Color.rgb(16, 20, 28));
        TextView title = new TextView(this);
        title.setText("Command & Conquer: Generals – Zero Hour");
        title.setTextSize(24);
        title.setTextColor(Color.WHITE);
        title.setGravity(Gravity.CENTER);
        l.addView(title);
        TextView t = new TextView(this);
        t.setTextSize(16);
        t.setTextColor(Color.rgb(200, 205, 215));
        t.setGravity(Gravity.CENTER);
        t.setPadding(0, 32, 0, 32);
        t.setText(why);
        l.addView(t);
        Button close = new Button(this);
        close.setText(getString(R.string.close));
        close.setOnClickListener(v -> finish());
        l.addView(close);
        setContentView(l);
    }

    private void explain() {
        if (GameFiles.hasZeroHour(this) && !GameFiles.hasBaseGame(this)) {
            text.setText(getString(R.string.need_base_game));
        } else {
            text.setText(getString(R.string.explain));
        }
    }

    private void openPicker() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        i.putExtra(DocumentsContract.EXTRA_INITIAL_URI, Uri.parse(START_URI));
        try {
            startActivityForResult(i, PICK);
        } catch (Exception e) {
            text.setText(getString(R.string.no_picker, String.valueOf(e.getMessage())));
        }
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != PICK || res != RESULT_OK || data == null || data.getData() == null) return;
        final Uri tree = data.getData();
        pick.setEnabled(false);
        bar.setVisibility(View.VISIBLE);
        bar.setProgress(0);
        text.setText(getString(R.string.looking));
        copying = true;
        new Thread(() -> {
            String err = null;
            try {
                importFrom(tree);
            } catch (Exception e) {
                err = e.getMessage() != null ? e.getMessage() : e.toString();
            }
            final String fe = err;
            ui.post(() -> {
                copying = false;
                pick.setEnabled(true);
                bar.setVisibility(View.GONE);
                if (GameFiles.ready(this)) {
                    startGame();
                } else {
                    explain();
                    if (fe != null) text.setText(fe + "\n\n" + text.getText());
                }
            });
        }).start();
    }

    @Override
    public void onBackPressed() {
        if (!copying) super.onBackPressed();
    }

    // ---- reading the picked tree through the documents provider

    private static final class Doc {
        final String id, name, mime;
        final long size;
        Doc(String id, String name, String mime, long size) { this.id = id; this.name = name; this.mime = mime; this.size = size; }
        boolean dir() { return Document.MIME_TYPE_DIR.equals(mime); }
    }

    private List<Doc> list(Uri tree, String docId) {
        List<Doc> out = new ArrayList<>();
        Uri u = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        String[] cols = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE};
        try (Cursor c = getContentResolver().query(u, cols, null, null, null)) {
            while (c != null && c.moveToNext())
                out.add(new Doc(c.getString(0), c.getString(1), c.getString(2), c.isNull(3) ? 0 : c.getLong(3)));
        }
        return out;
    }

    private static Doc child(List<Doc> l, String name) {
        for (Doc d : l) if (d.name != null && d.name.equalsIgnoreCase(name)) return d;
        return null;
    }

    /** The shallowest folder (up to 4 levels down) that holds the named file. */
    private Doc findDirWith(Uri tree, Doc top, String file, String not) {
        ArrayDeque<Object[]> q = new ArrayDeque<>();
        q.add(new Object[]{top, 0});
        while (!q.isEmpty()) {
            Object[] e = q.poll();
            Doc d = (Doc) e[0];
            int depth = (Integer) e[1];
            List<Doc> kids = list(tree, d.id);
            if (child(kids, file) != null && (not == null || child(kids, not) == null)) return d;
            if (depth < 4) for (Doc k : kids) if (k.dir()) q.add(new Object[]{k, depth + 1});
        }
        return null;
    }

    private static final class Job { final Doc doc; final File dst; Job(Doc d, File f) { doc = d; dst = f; } }

    /** *.big archives in dir, and its Data/ folder entirely. */
    private void collect(Uri tree, Doc dir, File dst, List<Job> jobs) {
        for (Doc k : list(tree, dir.id)) {
            if (k.dir()) {
                if (k.name.equalsIgnoreCase("Data")) collectAll(tree, k, new File(dst, k.name), jobs);
            } else if (k.name.toLowerCase(Locale.ROOT).endsWith(".big")) {
                jobs.add(new Job(k, new File(dst, k.name)));
            }
        }
    }

    private void collectAll(Uri tree, Doc dir, File dst, List<Job> jobs) {
        for (Doc k : list(tree, dir.id)) {
            if (k.dir()) collectAll(tree, k, new File(dst, k.name), jobs);
            else jobs.add(new Job(k, new File(dst, k.name)));
        }
    }

    private void status(String s) { ui.post(() -> text.setText(s)); }

    private void importFrom(Uri tree) throws Exception {
        String rootId = DocumentsContract.getTreeDocumentId(tree);
        Doc top = new Doc(rootId, "", Document.MIME_TYPE_DIR, 0);
        List<Job> jobs = new ArrayList<>();
        Doc zh = findDirWith(tree, top, "INIZH.big", null);
        if (zh != null) collect(tree, zh, GameFiles.root(this), jobs);
        Doc base = null;
        if (zh != null) {
            Doc inner = child(list(tree, zh.id), "ZH_Generals");
            if (inner != null && child(list(tree, inner.id), "INI.big") != null) base = inner;
        }
        if (base == null) base = findDirWith(tree, top, "INI.big", "INIZH.big");
        if (base != null) collect(tree, base, GameFiles.base(this), jobs);
        if (zh == null && base == null)
            throw new Exception(getString(R.string.no_game_files));
        if (zh == null && !GameFiles.hasZeroHour(this))
            throw new Exception(getString(R.string.zero_hour_missing));

        long total = 0;
        for (Job j : jobs) total += j.doc.size;
        long done = 0;
        ContentResolver cr = getContentResolver();
        byte[] buf = new byte[1 << 20];
        for (Job j : jobs) {
            if (j.dst.isFile() && j.dst.length() == j.doc.size) { done += j.doc.size; continue; }
            status(getString(R.string.copying, (int) (done >> 20), (int) (total >> 20), j.doc.name));
            File parent = j.dst.getParentFile();
            if (parent != null && !parent.isDirectory() && !parent.mkdirs())
                throw new Exception(getString(R.string.cannot_write, String.valueOf(parent)));
            File tmp = new File(j.dst.getPath() + ".part");
            Uri src = DocumentsContract.buildDocumentUriUsingTree(tree, j.doc.id);
            try (InputStream in = cr.openInputStream(src); OutputStream out = new FileOutputStream(tmp)) {
                if (in == null) throw new Exception(getString(R.string.cannot_read, j.doc.name));
                int n;
                long last = 0;
                while ((n = in.read(buf)) > 0) {
                    out.write(buf, 0, n);
                    done += n;
                    if (done - last > (16 << 20)) {
                        last = done;
                        final int p = total > 0 ? (int) (done * 1000 / total) : 0;
                        ui.post(() -> bar.setProgress(p));
                    }
                }
            }
            if (!tmp.renameTo(j.dst)) throw new Exception(getString(R.string.cannot_write, String.valueOf(j.dst)));
        }
    }

    private void startGame() {
        Intent g = new Intent(this, GameActivity.class);
        Intent from = getIntent();
        if (from != null && from.getExtras() != null) g.putExtras(from.getExtras());
        g.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP);
        startActivity(g);
        finish();
    }
}
