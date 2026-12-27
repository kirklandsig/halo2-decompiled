// Manage the player's game files and map packs, launch the game and share
// the last run's report. Start at onCreate for the buttons and onResume
// for the check of the installed files.
// The launcher runs in a separate process from the game.
// One worker checks, copies and deletes files. Only the UI thread updates
// the buttons and shows the result.
package io.github.kirklandsig.halo2port;

import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.text.format.Formatter;
import android.view.View;
import android.widget.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.Map;
import java.util.concurrent.*;
import java.util.function.LongSupplier;

public final class Main extends Activity {
    private static final int PICK = 1, PLAY = 2, PICK_PACKS = 3;
    private static final String COPY_TREE = "tree", COPY_PACKS = "packs";
    private static final int READ = Intent.FLAG_GRANT_READ_URI_PERMISSION;
    private static final ExecutorService worker = Executors.newSingleThreadExecutor();
    private SharedPreferences preferences;
    private SettingsPage settings;
    private TextView status;
    private Button choose;
    private ProgressBar progress;
    private File parent;
    private Copy copy;
    private boolean installed, busy;
    private String last = "", message, decoder;
    private long nextUpdate;

    protected void onCreate(Bundle state) {
        super.onCreate(state);
        setContentView(R.layout.main);
        preferences = getPreferences(MODE_PRIVATE);
        settings = new SettingsPage(this, preferences);
        status = findViewById(R.id.status);
        progress = findViewById(R.id.progress);
        choose = findViewById(R.id.choose);
        choose.setOnClickListener(v -> pick(PICK));
        findViewById(R.id.packs).setOnClickListener(v -> pick(PICK_PACKS));
        findViewById(R.id.play).setOnClickListener(v -> play());
        findViewById(R.id.settings).setOnClickListener(v -> settings.show());
        findViewById(R.id.resume).setOnClickListener(v -> copy(Uri.parse(preferences.getString(COPY_TREE, "")), false,
                preferences.getBoolean(COPY_PACKS, false)));
        findViewById(R.id.stop).setOnClickListener(v -> copy.stopRequested = true);
        findViewById(R.id.delete).setOnClickListener(v -> new AlertDialog.Builder(this)
                .setMessage(R.string.confirm).setNegativeButton(R.string.cancel, null)
                .setPositiveButton(R.string.delete, (dialog, which) -> delete()).show());
        decoder = decoderTexts();
        findViewById(R.id.licences).setOnClickListener(v -> new AlertDialog.Builder(this)
                .setTitle(R.string.licences).setMessage(getString(R.string.port_licence) + decoder)
                .setPositiveButton(android.R.string.ok, null).show());
        findViewById(R.id.share).setOnClickListener(v -> share());
    }

    private void pick(int request) {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                .addFlags(READ | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), request);
    }

    private String decoderTexts() {
        StringBuilder text = new StringBuilder();
        char[] buffer = new char[4096];
        for (String name : new String[] {"film-decoder.txt", "film-decoder-licence.txt"}) {
            try (Reader in = new InputStreamReader(getAssets().open(name), StandardCharsets.UTF_8)) {
                text.append("\n\n");
                int count;
                while ((count = in.read(buffer)) != -1)
                    text.append(buffer, 0, count);
            } catch (IOException missing) {
                return "";
            }
        }
        return text.toString();
    }

    protected void onResume() {
        super.onResume();
        if (!busy)
            check();
    }

    protected void onStop() {
        if (copy != null)
            copy.stopRequested = true;
        super.onStop();
    }

    private void show(int id, boolean visible) {
        findViewById(id).setVisibility(visible ? View.VISIBLE : View.GONE);
    }

    private void buttons() {
        boolean partial = preferences.contains(COPY_TREE);
        show(R.id.play, !busy && installed);
        show(R.id.choose, !busy && parent != null);
        choose.setText(installed ? R.string.replace : R.string.choose);
        show(R.id.packs, !busy && installed);
        show(R.id.resume, !busy && partial && parent != null);
        show(R.id.delete, !busy && parent != null && (partial || new File(parent, "game").exists()));
        show(R.id.settings, !busy);
        show(R.id.share, !busy);
        show(R.id.stop, busy && copy != null);
        show(R.id.progress, busy);
    }

    private void checking() {
        busy = true;
        status.setText(R.string.checking);
        progress.setIndeterminate(true);
        buttons();
    }

    private void check() {
        parent = getExternalFilesDir(null);
        copy = null;
        checking();
        worker.execute(() -> {
            String note = getString(R.string.instructions) + " "
                    + getString(decoder.isEmpty() ? R.string.no_decoder : R.string.films);
            boolean valid = false;
            try {
                if (parent == null) {
                    note = getString(R.string.unavailable);
                } else {
                    File game = new Copy(parent).installed();
                    if (game.exists()) {
                        GameFiles files = GameFiles.installed(game);
                        String missing = files.missing();
                        valid = missing == null;
                        note = valid ? getString(R.string.ready) : missingFile(missing);
                        if (valid) {
                            int packCount = files.packs().size();
                            if (packCount > 0)
                                note += " " + getString(R.string.packs_ready, packCount);
                            note += leftOut(files);
                        }
                    }
                }
            } catch (IOException | RuntimeException error) {
                note = getString(R.string.failed);
            }
            boolean ready = valid;
            String text = note;
            runOnUiThread(() -> {
                busy = false;
                installed = ready;
                status.setText(message != null ? message : text);
                message = null;
                buttons();
            });
        });
    }

    // Save the request to resume a copy, or clear it if tree is null.
    // Save the folder and the kind of copy together so they match after a restart.
    private void remember(String tree, boolean packs) throws IOException {
        String previous = preferences.getString(COPY_TREE, null);
        boolean previousPacks = preferences.getBoolean(COPY_PACKS, false);
        SharedPreferences.Editor edit = preferences.edit();
        if (tree == null)
            edit.remove(COPY_TREE).remove(COPY_PACKS);
        else
            edit.putString(COPY_TREE, tree).putBoolean(COPY_PACKS, packs);
        if (!edit.commit()) {
            // commit updates the in-memory values even if the write fails.
            preferences.edit().putString(COPY_TREE, previous).putBoolean(COPY_PACKS, previousPacks).apply();
            if (tree != null && !tree.equals(previous))
                release(tree);
            throw new IOException();
        }
        if (previous != null && !previous.equals(tree))
            release(previous);
    }

    private void release(String tree) {
        try {
            getContentResolver().releasePersistableUriPermission(Uri.parse(tree), READ);
        } catch (SecurityException revoked) {
            // The player or the document provider already withdrew access.
        }
    }

    private String missingFile(String path) {
        return path.equals(GameFiles.level) ? getString(R.string.level) : getString(R.string.missing, path);
    }

    // A line for each folder that has something of a pack and cannot be played. Empty if there is none.
    private String leftOut(GameFiles files) {
        StringBuilder lines = new StringBuilder();
        for (Map.Entry<String, GameFiles.Fault> folder : files.leftOut.entrySet())
            lines.append("\n\n").append(getString(faultText(folder.getValue()), folder.getKey()));
        return lines.toString();
    }

    private static int faultText(GameFiles.Fault fault) {
        switch (fault) {
            case TOO_DEEP: return R.string.pack_too_deep;
            case PACKED: return R.string.pack_packed;
            case NO_LIST: return R.string.pack_no_list;
            default: return R.string.pack_no_map;
        }
    }

    // Copies the game's files or adds map packs to the existing installation.
    // Checks the selection before replacing the saved request to resume a copy.
    private void copy(Uri tree, boolean picked, boolean packs) {
        copy = new Copy(parent);
        checking();
        worker.execute(() -> {
            String note = null;
            try {
                Documents documents = new Documents(getContentResolver(), tree);
                GameFiles source = packs ? documents.scanPacks() : documents.scan();
                String missing = packs ? null : source.missing();
                if (packs && source.packs().isEmpty()) {
                    note = getString(R.string.no_packs) + leftOut(source);
                } else if (missing != null) {
                    note = missingFile(missing);
                } else {
                    if (picked)
                        getContentResolver().takePersistableUriPermission(tree, READ);
                    remember(tree.toString(), packs);
                    // The port keeps working maps and saves on internal storage.
                    long reserve = 2L << 30;
                    LongSupplier available = () -> parent.getUsableSpace() - reserve;
                    if (packs)
                        copy.add(source, tree.toString(), available, this::progress);
                    else
                        copy.run(source, tree.toString(), available, this::progress);
                    remember(null, false);
                    if (!source.leftOut.isEmpty())
                        note = getString(R.string.packs_left_out, source.packs().size()) + leftOut(source);
                }
            } catch (Copy.NoRoom error) {
                note = getString(R.string.space, Formatter.formatFileSize(this, error.shortfall));
            } catch (IOException | RuntimeException error) {
                note = getString(copy.stopRequested ? R.string.stopped : R.string.failed);
            }
            done(note);
        });
    }

    private void progress(long total, long left) {
        long now = SystemClock.uptimeMillis();
        if (now < nextUpdate && left > 0)
            return;
        nextUpdate = now + 200;
        runOnUiThread(() -> {
            progress.setIndeterminate(false);
            // The progress bar in the launcher layout has 1,000 steps.
            progress.setProgress((int)(1000.0 * (total - left) / total));
            status.setText(getString(R.string.copying, Formatter.formatFileSize(this, left)));
        });
    }

    private void delete() {
        checking();
        worker.execute(() -> {
            try {
                new Copy(parent).delete();
                remember(null, false);
                done(null);
            } catch (IOException | RuntimeException error) {
                done(getString(R.string.failed));
            }
        });
    }

    private void done(String note) {
        runOnUiThread(() -> {
            message = note;
            check();
        });
    }

    private void play() {
        last = "";
        startActivityForResult(new Intent(this, Play.class)
                .putExtra("game", new File(parent, "game").getPath())
                .putExtra("settings", settings.forGame()), PLAY);
    }

    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null)
            return;
        if ((request == PICK || request == PICK_PACKS) && data.getData() != null) {
            parent = getExternalFilesDir(null);
            if (parent != null)
                copy(data.getData(), true, request == PICK_PACKS);
        }
        if (request == PLAY) {
            last = data.getStringExtra("log");
            int code = data.getIntExtra("result", -1);
            switch (code) {
                case Play.SUCCESS: message = getString(R.string.ended); break;
                case Play.ADDRESS_IN_USE: message = getString(R.string.address); break;
                case Play.APP_FAILURE: message = getString(R.string.loader); break;
                case Play.DISPLAY_FAILURE: message = getString(R.string.display); break;
                case Play.LOAD_FAILED: message = getString(R.string.native_error); break;
                default: message = getString(R.string.error, code);
            }
            String packs = data.getStringExtra("packs");
            if (packs != null && !packs.isEmpty())
                message += "\n\n" + getString(R.string.packs_faults) + packs;
            status.setText(message);
        }
    }

    private void share() {
        String snapshot = last;
        worker.execute(() -> {
            String driver;
            try {
                Bridge.load();
                driver = new String(Bridge.driver(), StandardCharsets.UTF_8);
            } catch (LinkageError error) {
                driver = getString(R.string.native_error);
            }
            String build = getString(R.string.app_name);
            try {
                build += " " + getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
            } catch (android.content.pm.PackageManager.NameNotFoundException ignored) {}
            build += "\n" + settings.forReport();
            String log = snapshot.isEmpty() ? new LastRun(getFilesDir()).read() : snapshot;
            String report = Report.make(build, Build.MODEL, Build.VERSION.RELEASE, driver, log);
            Intent send = new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, report);
            runOnUiThread(() -> startActivity(Intent.createChooser(send, getString(R.string.share))));
        });
    }
}
