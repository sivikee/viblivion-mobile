package io.github.viblivion;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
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
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

/**
 * What the launcher icon opens: starts the game when its files are in the app's folder, and otherwise copies them there
 * from the folder the player picks. The icon's "Add game files" shortcut comes here with the files in place, for mods.
 */
public class SetupActivity extends Activity {
    private static final String ADD_FILES = "io.github.viblivion.ADD_FILES";
    private static final int PICK = 1;

    /** One file to copy: where it is, its path in the game folder, and its date, which is a plugin's place in the load order. */
    private static final class Item {
        final Uri uri;
        final String path;
        final long size, date;

        Item(Uri uri, String path, long size, long date) {
            this.uri = uri;
            this.path = path;
            this.size = size;
            this.date = date;
        }
    }

    private static final class Entry {
        String id, name;
        boolean folder;
        long size, date;
    }

    private TextView mText;
    private Button mPick, mPlay;
    private ProgressBar mBar;
    private volatile boolean mStop;
    private boolean mCopying;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setGravity(Gravity.CENTER);
        int pad = dp(32);
        column.setPadding(pad, pad, pad, pad);
        column.setBackgroundColor(Color.BLACK);
        mText = new TextView(this);
        mText.setTextSize(17);
        mText.setTextColor(Color.WHITE);
        mText.setGravity(Gravity.CENTER);
        column.addView(mText, new LinearLayout.LayoutParams(dp(560), -2));
        mBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        mBar.setMax(1000);
        LinearLayout.LayoutParams bar = new LinearLayout.LayoutParams(dp(480), -2);
        bar.topMargin = dp(20);
        column.addView(mBar, bar);
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER);
        row.setPadding(0, dp(20), 0, 0);
        mPick = new Button(this);
        mPick.setText("Choose folder");
        mPick.setOnClickListener(v -> pick());
        row.addView(mPick);
        mPlay = new Button(this);
        mPlay.setText("Play");
        mPlay.setOnClickListener(v -> play());
        row.addView(mPlay);
        column.addView(row);
        setContentView(column);
        start(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        if (!mCopying) {
            start(intent);
        }
    }

    @Override
    protected void onDestroy() {
        mStop = true;
        super.onDestroy();
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    /** The game folder: Android/data/io.github.viblivion/files. Null while shared storage isn't mounted. */
    private File gameFolder() {
        return getExternalFilesDir(null);
    }

    private boolean hasGame() {
        File folder = gameFolder();
        File data = folder == null ? null : child(folder, "Data");
        return data != null && child(data, "Oblivion.esm") != null;
    }

    private static File child(File folder, String name) {
        String[] names = folder.list();
        if (names != null) {
            for (String n : names) {
                if (n.equalsIgnoreCase(name)) {
                    return new File(folder, n);
                }
            }
        }
        return null;
    }

    private void start(Intent intent) {
        try {
            unpackAssets();
        } catch (IOException e) {
            show("The app's own files can't be unpacked: " + e.getMessage(), false);
            return;
        }
        if (gameFolder() == null) {
            show("Shared storage isn't available. Connect or unlock it, then start the app again.", false);
            return;
        }
        boolean add = intent != null && ADD_FILES.equals(intent.getAction());
        if (hasGame() && !add) {
            play();
        } else if (hasGame()) {
            show("Choose a folder holding a Data folder (a mod's, say). Its files are added to the game's, over those of "
                + "the same name.", true);
        } else {
            show("Oblivion's files aren't here yet.\n\nCopy your Oblivion folder (the original 2006 game, with Data and "
                + "Oblivion_default.ini in it) to this device, then choose it here. The app makes its own copy, so you can "
                + "delete yours afterwards.", true);
        }
    }

    private void show(String text, boolean pick) {
        mText.setText(text);
        mBar.setVisibility(View.GONE);
        mPick.setVisibility(pick ? View.VISIBLE : View.GONE);
        mPlay.setVisibility(pick && hasGame() ? View.VISIBLE : View.GONE);
    }

    private void play() {
        startActivity(new Intent(this, GameActivity.class));
        finish();
    }

    // ---- the app's own files (preset.txt, Glyphs): the engine opens files, not assets

    private void unpackAssets() throws IOException {
        File app = new File(getFilesDir(), "app"), stamp = new File(app, "version");
        long version;
        try {
            PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
            version = info.lastUpdateTime;
        } catch (android.content.pm.PackageManager.NameNotFoundException e) {
            throw new IOException(e);
        }
        if (stamp.isFile() && stamp.lastModified() / 1000 == version / 1000) {
            return;
        }
        unpack(getAssets(), "app", app);
        new FileOutputStream(stamp).close();
        stamp.setLastModified(version);
    }

    private static void unpack(AssetManager assets, String path, File to) throws IOException {
        String[] names = assets.list(path);
        if (names != null && names.length > 0) {
            if (!to.isDirectory() && !to.mkdirs()) {
                throw new IOException(to.getPath());
            }
            for (String n : names) {
                unpack(assets, path + "/" + n, new File(to, n));
            }
            return;
        }
        try (InputStream in = assets.open(path); OutputStream out = new FileOutputStream(to)) {
            byte[] buffer = new byte[65536];
            for (int n; (n = in.read(buffer)) > 0;) {
                out.write(buffer, 0, n);
            }
        }
    }

    // ---- the player's folder

    private void pick() {
        try {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK);
        } catch (android.content.ActivityNotFoundException e) {
            show("This device has no folder picker. Copy Data and Oblivion_default.ini over USB to\n" + gameFolder(), false);
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK || result != RESULT_OK || data == null || data.getData() == null || mCopying) {
            return;
        }
        Uri tree = data.getData();
        mCopying = true;
        mStop = false;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        mPick.setVisibility(View.GONE);
        mPlay.setVisibility(View.GONE);
        mBar.setVisibility(View.VISIBLE);
        mBar.setProgress(0);
        mText.setText("Looking through the folder\u2026");
        new Thread(() -> {
            String error = null;
            try {
                copy(tree);
            } catch (IOException | RuntimeException e) {   // providers throw both
                error = e.getMessage() == null ? e.toString() : e.getMessage();
            }
            String message = error;
            runOnUiThread(() -> copied(message));
        }, "copy").start();
    }

    private void copied(String error) {
        mCopying = false;
        if (isDestroyed()) {
            return;
        }
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (error != null) {
            show(error, true);
        } else if (hasGame()) {
            show("The files are in place.", true);
        } else {
            show("That folder's Data has no Oblivion.esm. Choose the folder the game is installed in.", true);
        }
    }

    private List<Entry> list(Uri tree, String id) throws IOException {
        List<Entry> entries = new ArrayList<>();
        ContentResolver resolver = getContentResolver();
        String[] columns = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE,
            Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED};
        try (Cursor c = resolver.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), columns, null, null, null)) {
            if (c == null) {
                throw new IOException("The folder can't be read.");
            }
            while (c.moveToNext()) {
                Entry e = new Entry();
                e.id = c.getString(0);
                e.name = c.getString(1);
                e.folder = Document.MIME_TYPE_DIR.equals(c.getString(2));
                e.size = c.isNull(3) ? -1 : c.getLong(3);
                e.date = c.isNull(4) ? 0 : c.getLong(4);
                if (e.name != null && !e.name.contains("/") && !e.name.equals(".") && !e.name.equals("..")) {
                    entries.add(e);
                }
            }
        }
        return entries;
    }

    private void collect(Uri tree, String id, String path, List<Item> items) throws IOException {
        for (Entry e : list(tree, id)) {
            if (mStop) {
                return;
            }
            if (e.folder) {
                collect(tree, e.id, path + "/" + e.name, items);
            } else {
                items.add(new Item(DocumentsContract.buildDocumentUriUsingTree(tree, e.id), path + "/" + e.name, e.size,
                    e.date));
            }
        }
    }

    private void copy(Uri tree) throws IOException {
        // The folder picked holds Data, or is Data itself.
        String root = DocumentsContract.getTreeDocumentId(tree);
        List<Item> items = new ArrayList<>();
        boolean data = false, isData = false;
        for (Entry e : list(tree, root)) {
            if (e.folder && e.name.equalsIgnoreCase("Data")) {
                collect(tree, e.id, "Data", items);
                data = true;
            } else if (e.name.equalsIgnoreCase("Oblivion_default.ini")) {
                items.add(new Item(DocumentsContract.buildDocumentUriUsingTree(tree, e.id), "Oblivion_default.ini", e.size,
                    e.date));
            } else if (e.name.equalsIgnoreCase("Oblivion.esm")) {
                isData = true;
            }
        }
        if (!data && isData) {
            items.clear();
            collect(tree, root, "Data", items);
        } else if (!data) {
            throw new IOException("There's no Data folder in the folder you chose.");
        }
        File game = gameFolder();
        if (game == null) {
            throw new IOException("Shared storage isn't available.");
        }
        // A copy that was cut short goes on: files already here at their full size are skipped, unless this adds mods.
        boolean resume = !hasGame() || !ADD_FILES.equals(getIntent().getAction());
        long total = 0, done = 0;
        List<Item> left = new ArrayList<>();
        for (Item i : items) {
            File to = resolve(game, i.path);
            if (!(resume && i.size >= 0 && to.isFile() && to.length() == i.size)) {
                left.add(i);
                total += Math.max(0, i.size);
            }
        }
        if (total > game.getUsableSpace()) {
            throw new IOException("There isn't enough free space: the files need " + gb(total) + ", and "
                + gb(game.getUsableSpace()) + " is free.");
        }
        // Oblivion.esm last: it is what says the game is here.
        left.sort((a, b) -> Boolean.compare(isMaster(a), isMaster(b)));
        byte[] buffer = new byte[1 << 20];
        for (Item i : left) {
            File to = resolve(game, i.path), part = new File(to.getPath() + ".part");
            File folder = to.getParentFile();
            if (!folder.isDirectory() && !folder.mkdirs()) {
                throw new IOException("Can't make the folder " + folder);
            }
            try (InputStream in = getContentResolver().openInputStream(i.uri); OutputStream out = new FileOutputStream(part)) {
                if (in == null) {
                    throw new IOException("Can't read " + i.path);
                }
                for (int n; (n = in.read(buffer)) > 0;) {
                    if (mStop) {
                        throw new IOException("Stopped.");
                    }
                    out.write(buffer, 0, n);
                    done += n;
                    progress(i.path, done, total);
                }
            } catch (IOException e) {
                part.delete();
                throw e;
            }
            if (i.size >= 0 && part.length() != i.size) {
                part.delete();
                throw new IOException(i.path + " came out short; try again.");
            }
            if (i.date > 0) {
                part.setLastModified(i.date);
            }
            if (!part.renameTo(to)) {
                throw new IOException("Can't write " + to);
            }
        }
    }

    private static boolean isMaster(Item i) {
        return i.path.equalsIgnoreCase("Data/Oblivion.esm");
    }

    /** The path under the game folder, through the names already there whatever their case, as Windows would. */
    private static File resolve(File folder, String path) {
        File at = folder;
        for (String name : path.split("/")) {
            File there = child(at, name);
            at = there != null ? there : new File(at, name);
        }
        return at;
    }

    private long mShown;

    private void progress(String path, long done, long total) {
        long now = System.nanoTime();
        if (now - mShown < 100_000_000L) {
            return;
        }
        mShown = now;
        runOnUiThread(() -> {
            mBar.setProgress(total > 0 ? (int) (done * 1000 / total) : 0);
            mText.setText("Copying the game's files: " + gb(done) + " of " + gb(total) + "\n" + path);
        });
    }

    private static String gb(long bytes) {
        return bytes >= 1 << 30 ? String.format("%.1f GB", bytes / (double) (1 << 30)) : (bytes >> 20) + " MB";
    }
}
