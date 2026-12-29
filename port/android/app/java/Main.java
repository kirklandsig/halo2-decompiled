// Manage the player's game files and map packs, launch the game and share
// the last run's report. Start at onCreate for the buttons and onResume
// for the check of the installed files.
// The game plays from copied files, or straight from the player's disc image
// (ImageChoice), which goes first where both are there.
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
import java.util.*;
import java.util.concurrent.*;
import java.util.function.LongSupplier;

public final class Main extends Activity {
    private static final int PROGRESS_UPDATE_MS = 200;
    // What a copy leaves free on the phone, for the port's working maps and the saves.
    private static final long BYTES_FOR_WORKING_MAPS_AND_SAVES = 2L << 30;
    private static final int PICK = 1, PLAY = 2, PICK_PACKS = 3, PICK_IMAGE = 4;     // SettingsPage has 5.
    // The unfinished copy: the folder or the image it is from, and which kind it is.
    private static final String COPY_TREE = "tree", COPY_PACKS = "packs", COPY_IMAGE = "image-copy";
    private enum Kind { GAME, PACKS, IMAGE }
    private static final int READ = Intent.FLAG_GRANT_READ_URI_PERMISSION;
    private static final ExecutorService worker = Executors.newSingleThreadExecutor();
    private SharedPreferences preferences;
    private SettingsPage settings;
    private ImageChoice image;
    private TextView status;
    private Button choose, chooseImage;
    private ProgressBar progress;
    private File parent;        // the app's folder on the phone's storage, or null if there is none
    private Copy copy;
    private Uri playFrom;       // the disc image that the game plays from, or null for the copied files
    private boolean installed, busy;
    private boolean playing;    // The game's window is on its way or in front, until this page is back.
    private String lastLog = "";        // the report of the last run, as the game's process gave it back
    private String pendingMessage, decoder;
    private long nextUpdate;

    protected void onCreate(Bundle state) {
        super.onCreate(state);
        setContentView(R.layout.main);
        preferences = getPreferences(MODE_PRIVATE);
        settings = new SettingsPage(this, preferences);
        image = new ImageChoice(getContentResolver(), preferences);
        status = findViewById(R.id.status);
        progress = findViewById(R.id.progress);
        choose = findViewById(R.id.choose);
        choose.setOnClickListener(v -> pick(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK));
        chooseImage = findViewById(R.id.image);
        chooseImage.setOnClickListener(v -> pick(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK_IMAGE));
        findViewById(R.id.extract).setOnClickListener(v -> new AlertDialog.Builder(this)
                .setMessage(R.string.confirm_extract).setNegativeButton(R.string.cancel, null)
                .setPositiveButton(R.string.extract, (dialog, which) -> copy(playFrom, false, Kind.IMAGE)).show());
        findViewById(R.id.packs).setOnClickListener(v -> pick(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_PACKS));
        findViewById(R.id.play).setOnClickListener(v -> play());
        findViewById(R.id.settings).setOnClickListener(v -> settings.show());
        findViewById(R.id.resume).setOnClickListener(v -> copy(Uri.parse(preferences.getString(COPY_TREE, "")), false,
                unfinished()));
        findViewById(R.id.stop).setOnClickListener(v -> stopCopy());
        findViewById(R.id.delete).setOnClickListener(v -> new AlertDialog.Builder(this)
                .setMessage(R.string.confirm_delete).setNegativeButton(R.string.cancel, null)
                .setPositiveButton(R.string.delete_copy, (dialog, which) -> delete()).show());
        decoder = decoderTexts();
        findViewById(R.id.licences).setOnClickListener(v -> new AlertDialog.Builder(this)
                .setTitle(R.string.licences).setMessage(getString(R.string.port_licence) + decoder)
                .setPositiveButton(android.R.string.ok, null).show());
        findViewById(R.id.share).setOnClickListener(v -> share());
    }

    // Opens Android's picker for a file or a folder. Some devices, such as boxes for a television, have none.
    private void pick(Intent picker, int request) {
        try {
            startActivityForResult(picker.addFlags(READ | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), request);
        } catch (ActivityNotFoundException none) {
            status.setText(R.string.no_picker);
        }
    }

    // Reads the texts of the film decoder's licenses. Returns an empty text if this build has no decoder.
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
        playing = false;
        if (!busy)
            check();
    }

    protected void onStop() {
        stopCopy();
        super.onStop();
    }

    // Asks a running copy to stop. A tap on the button may come just after the copy has ended by itself.
    private void stopCopy() {
        if (copy != null)
            copy.stopRequested = true;
    }

    private void show(int id, boolean visible) {
        findViewById(id).setVisibility(visible ? View.VISIBLE : View.GONE);
    }

    private void buttons() {
        boolean partial = preferences.contains(COPY_TREE);
        show(R.id.play, !busy && installed);
        show(R.id.choose, !busy && parent != null);
        choose.setText(installed && playFrom == null ? R.string.replace : R.string.choose);
        show(R.id.image, !busy && parent != null);
        chooseImage.setText(playFrom == null ? R.string.choose_image : R.string.change_image);
        show(R.id.extract, !busy && playFrom != null);
        show(R.id.packs, !busy && installed);
        show(R.id.resume, !busy && partial && parent != null);
        show(R.id.delete, !busy && parent != null && (partial || Copy.gameFolder(parent).exists()));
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

    // What the game would play from, and the page's words about it.
    private static final class State {
        boolean ready;
        Uri image;
        String installationStatus;
    }

    // Looks on the worker for what the game can play from, then shows the result and the buttons.
    // A pending message is shown once in place of the result.
    private void check() {
        parent = getExternalFilesDir(null);
        copy = null;
        checking();
        worker.execute(() -> {
            State state = new State();
            state.installationStatus = getString(R.string.instructions) + " "
                    + getString(decoder.isEmpty() ? R.string.no_decoder : R.string.films);
            try {
                if (parent == null)
                    state.installationStatus = getString(R.string.unavailable);
                else
                    inspect(state);
            } catch (IOException | RuntimeException error) {
                state.ready = false;
                state.installationStatus = getString(R.string.failed);
            }
            runOnUiThread(() -> {
                busy = false;
                installed = state.ready;
                playFrom = state.ready ? state.image : null;
                status.setText(pendingMessage != null ? pendingMessage : state.installationStatus);
                pendingMessage = null;
                buttons();
            });
        });
    }

    // Looks at the player's disc image, if there is one, else at the copied files, and at the map packs beside them.
    // Runs on the worker.
    private void inspect(State state) throws IOException {
        File game = new Copy(parent).installed();
        GameFiles files = game.exists() ? GameFiles.installed(game) : null;
        boolean copied = files != null && !files.onlyPacks();
        String lost = "";
        Uri document = image.document();
        if (document != null) {
            try {
                state.installationStatus = describe(document, copied && files.missing() == null);
                state.image = document;
                state.ready = true;
            } catch (IOException | LinkageError gone) {
                state.installationStatus = getString(R.string.image_gone);
                lost = state.installationStatus + "\n\n";
            }
        }
        if (!state.ready && copied) {
            String missing = files.missing();
            state.ready = missing == null;
            state.installationStatus = lost + (state.ready ? getString(R.string.ready) : missingFile(missing));
        }
        if (state.ready && files != null) {
            int packCount = files.packs().size();
            if (packCount > 0)
                state.installationStatus += " " + getString(R.string.packs_ready, packCount);
            state.installationStatus += leftOut(files);
        }
    }

    // Opens the image and returns the page's words about it: its name, its size and whether it has films.
    // Throws DiscImage.Unusable if the game cannot play from it.
    // copied: the files of an earlier copy are still on the phone.
    private String describe(Uri document, boolean copied) throws IOException {
        Bridge.load();
        try (DiscImage disc = image.look(document)) {
            String text = getString(R.string.ready_image, image.name(document), Formatter.formatFileSize(this, disc.bytes()),
                    getString(disc.hasFilms() ? R.string.with_films : R.string.without_films));
            return copied ? text + " " + getString(R.string.still_copied) : text;
        }
    }

    // Plays from the disc image that the player has just chosen, if the game can.
    private void takeImage(Uri document) {
        checking();
        worker.execute(() -> {
            String note = null;
            try {
                describe(document, false);
                image.keep(document);
                // An unfinished copy out of another image is of no use now.
                if (unfinished() == Kind.IMAGE && !document.toString().equals(preferences.getString(COPY_TREE, null)))
                    remember(null, Kind.GAME);
            } catch (DiscImage.Unusable error) {
                note = error.getMessage() + " " + getString(R.string.choose_another);
            } catch (SecurityException refused) {
                note = getString(R.string.image_not_kept);
            } catch (IOException | RuntimeException error) {
                note = getString(R.string.image_unread);
            } catch (LinkageError error) {
                note = getString(R.string.native_error);
            }
            done(note);
        });
    }

    // The kind of the copy that is still to be finished, as remember saved it.
    private Kind unfinished() {
        return preferences.getBoolean(COPY_IMAGE, false) ? Kind.IMAGE :
                preferences.getBoolean(COPY_PACKS, false) ? Kind.PACKS : Kind.GAME;
    }

    // Save the request to resume a copy, or clear it if tree is null.
    // Save the folder or image and the kind of copy together so they match after a restart.
    private void remember(String tree, Kind kind) throws IOException {
        String previous = preferences.getString(COPY_TREE, null);
        Kind previousKind = unfinished();
        if (!saveUnfinished(tree, kind).commit()) {
            // commit updates the in-memory values even if the write fails.
            saveUnfinished(previous, previousKind).apply();
            if (tree != null && !tree.equals(previous))
                release(tree);
            throw new IOException();
        }
        if (previous != null && !previous.equals(tree))
            release(previous);
    }

    // Puts the unfinished copy into an edit of the preferences, or takes it out if tree is null.
    // The caller saves the edit.
    private SharedPreferences.Editor saveUnfinished(String tree, Kind kind) {
        SharedPreferences.Editor edit = preferences.edit();
        if (tree == null)
            return edit.remove(COPY_TREE).remove(COPY_PACKS).remove(COPY_IMAGE);
        return edit.putString(COPY_TREE, tree).putBoolean(COPY_PACKS, kind == Kind.PACKS)
                .putBoolean(COPY_IMAGE, kind == Kind.IMAGE);
    }

    // Give up the right to read a folder or image, but for the image that the game still plays from.
    private void release(String tree) {
        Uri document = image.document();
        if (document != null && document.toString().equals(tree))
            return;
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

    // Copies the game's files out of a folder or a disc image, or adds map packs to those that are there.
    // Checks the selection before replacing the saved request to resume a copy.
    // picked: the player has just chosen the folder, so the app still has to keep the right to read it.
    private void copy(Uri tree, boolean picked, Kind kind) {
        copy = new Copy(parent);
        checking();
        worker.execute(() -> {
            String note;
            if (kind == Kind.IMAGE) {
                try (DiscImage disc = image.look(tree)) {
                    note = copy(disc.files(), tree, picked, kind);
                } catch (DiscImage.Unusable error) {
                    note = error.getMessage();
                } catch (IOException | RuntimeException error) {
                    note = getString(R.string.image_gone);
                }
            } else {
                try {
                    Documents documents = new Documents(getContentResolver(), tree);
                    note = copy(kind == Kind.PACKS ? documents.scanPacks() : documents.scan(), tree, picked, kind);
                } catch (IOException | RuntimeException error) {
                    note = getString(R.string.failed);
                }
            }
            done(note);
        });
    }

    // Copies what a folder or an image has to offer. Returns what the player has to know about it, or null.
    // Runs on the worker.
    private String copy(GameFiles source, Uri tree, boolean picked, Kind kind) {
        boolean packs = kind == Kind.PACKS;
        String note = null;
        try {
            String missing = packs ? null : source.missing();
            if (packs && source.packs().isEmpty()) {
                note = getString(R.string.no_packs) + leftOut(source);
            } else if (missing != null) {
                note = missingFile(missing);
            } else {
                if (picked)
                    getContentResolver().takePersistableUriPermission(tree, READ);
                remember(tree.toString(), kind);
                LongSupplier available = () -> parent.getUsableSpace() - BYTES_FOR_WORKING_MAPS_AND_SAVES;
                if (packs) {
                    copy.installPacks(source, tree.toString(), available, this::progress);
                } else {
                    copy.installGame(source, tree.toString(), available, this::progress);
                    // The game plays from the new files, and no image is needed any more.
                    image.forget();
                }
                remember(null, Kind.GAME);
                if (!source.leftOut.isEmpty())
                    note = getString(R.string.packs_left_out, source.packs().size()) + leftOut(source);
            }
        } catch (Copy.NoRoom error) {
            note = getString(R.string.space, Formatter.formatFileSize(this, error.shortfall));
        } catch (IOException | RuntimeException error) {
            note = getString(copy.stopRequested ? R.string.stopped : R.string.failed);
        }
        return note;
    }

    private void progress(long total, long left) {
        long now = SystemClock.uptimeMillis();
        if (now < nextUpdate && left > 0)
            return;
        nextUpdate = now + PROGRESS_UPDATE_MS;
        runOnUiThread(() -> {
            progress.setIndeterminate(false);
            progress.setProgress((int)((double)progress.getMax() * (total - left) / total));
            status.setText(getString(R.string.copying, Formatter.formatFileSize(this, left)));
        });
    }

    private void delete() {
        checking();
        worker.execute(() -> {
            try {
                new Copy(parent).delete();
                remember(null, Kind.GAME);
                done(null);
            } catch (IOException | RuntimeException error) {
                done(getString(R.string.failed));
            }
        });
    }

    private void done(String note) {
        runOnUiThread(() -> {
            pendingMessage = note;
            check();
        });
    }

    // Starts the game with the copied files, or with the disc image and the map packs beside it.
    // The page can still be touched until the game's window covers it. A second tap must not start a second game.
    private void play() {
        if (playing)
            return;
        playing = true;
        lastLog = "";
        File game = Copy.gameFolder(parent);
        String language = getResources().getConfiguration().getLocales().get(0).getLanguage();
        List<String> choices = new ArrayList<>(Arrays.asList(settings.forGame(language)));
        if (playFrom != null)
            choices.addAll(Arrays.asList("HALO2_PORT_CONTENT", new File(game, GameFiles.content).getPath()));
        startActivityForResult(new Intent(this, Play.class).putExtra("game", game.getPath()).putExtra("image", playFrom)
                .putExtra("settings", choices.toArray(new String[0])).putExtra("buttons", settings.buttons())
                .putExtra("cameraSpeed", settings.cameraSpeed()).putExtra("touchLayout", settings.touchLayout()), PLAY);
    }

    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null)
            return;
        if ((request == PICK || request == PICK_PACKS) && data.getData() != null) {
            parent = getExternalFilesDir(null);
            if (parent != null)
                copy(data.getData(), true, request == PICK_PACKS ? Kind.PACKS : Kind.GAME);
        }
        if (request == PICK_IMAGE && data.getData() != null) {
            parent = getExternalFilesDir(null);
            if (parent != null)
                takeImage(data.getData());
        }
        if (request == SettingsPage.ARRANGE)
            settings.keep(TouchLayout.read(data.getStringExtra(ArrangePage.LAYOUT)));
        if (request == PLAY) {
            lastLog = data.getStringExtra("log");
            int code = data.getIntExtra("result", -1);
            switch (code) {
                case Play.SUCCESS: pendingMessage = getString(R.string.ended); break;
                case Play.ADDRESS_IN_USE:
                    pendingMessage = getString(Report.javaHeapInTheWay(lastLog) ? R.string.address_heap : R.string.address);
                    break;
                case Play.HEAP_TOO_NEAR: pendingMessage = getString(R.string.heap_too_near); break;
                case Play.APP_FAILURE: pendingMessage = getString(R.string.loader); break;
                case Play.DISPLAY_FAILURE: pendingMessage = getString(R.string.display); break;
                case Play.LOAD_FAILED: pendingMessage = getString(R.string.native_error); break;
                case Play.IMAGE_LOST: pendingMessage = getString(R.string.image_gone); break;
                default: pendingMessage = getString(R.string.error, code);
            }
            String packs = data.getStringExtra("packs");
            if (packs != null && !packs.isEmpty())
                pendingMessage += "\n\n" + getString(R.string.packs_faults) + packs;
            status.setText(pendingMessage);
        }
    }

    private void share() {
        String snapshot = lastLog;
        boolean fromImage = playFrom != null;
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
            build += "\n" + settings.forReport() + (fromImage ? "\nplays from a disc image" : "");
            String log = snapshot.isEmpty() ? new LastRun(getFilesDir()).read() : snapshot;
            String report = Report.make(build, Build.MODEL, Build.VERSION.RELEASE, driver, log);
            Intent send = new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, report);
            runOnUiThread(() -> startActivity(Intent.createChooser(send, getString(R.string.share))));
        });
    }
}
