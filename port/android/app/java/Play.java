// Host one game in the Android game process and return its report to the launcher.
// Start at update to see when the game runs or pauses. Follow end to see
// how it stops and returns the result.
// The UI thread owns the surface and input. A separate thread runs the
// control calls that can wait for a game frame.
package io.github.kirklandsig.halo2port;

import android.app.*;
import android.content.Intent;
import android.graphics.Insets;
import android.hardware.SensorManager;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.*;
import android.view.*;
import android.widget.FrameLayout;
import android.widget.TextView;
import android.widget.Toast;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;

public final class Play extends Activity implements SurfaceHolder.Callback {
    // Native game results from app.h and app_internal.h. The results below zero are the app's own.
    static final int SUCCESS = 0, ADDRESS_IN_USE = Report.ADDRESS_IN_USE, APP_FAILURE = 125, DISPLAY_FAILURE = 126;
    // STOP_FAILED means the library could not stop the game. LOAD_FAILED means Java could not load the library.
    // IMAGE_LOST means the player's disc image could not be opened any more. HEAP_TOO_NEAR means that the app ended the
    // game as a precaution, because the Java heap may have come close to the game's memory (Bridge.heapTooNear).
    static final int STOP_FAILED = -1, LOAD_FAILED = -2, IMAGE_LOST = -3, HEAP_TOO_NEAR = -4;
    private static final int POLL_MS = 50;
    // How long the app waits for the game to start shutting down after the player chooses End game.
    // Normally a solo campaign gets 30 seconds to leave the level and 6 more in the menus, counting up to a second
    // per frame. If the level stays open, it stops waiting for a save (port/window/window_room.c).
    private static final int CLOSE_MOST_MS = 45000;

    // The library belongs to the process. Queue the new activity's start
    // after the previous one's stop, even when Android replaces the activity.
    private static final ExecutorService control = Executors.newSingleThreadExecutor();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private TextView message;          // a line over the picture: the game prepares something, or is ending
    private LastRun lastRun;
    private Sound audio;
    // An interface lookup must never delay the release of the lock or a game control call.
    private static final ExecutorService radio = Executors.newSingleThreadExecutor();
    private SystemLink link;
    private final ScheduledExecutorService wifi = Executors.newSingleThreadScheduledExecutor();
    private ScheduledFuture<?> checking;
    private int wifiRun;
    private boolean warned;
    private AlertDialog interrupted;
    private Pads pads;
    private Tilt tilt;
    private ParcelFileDescriptor image;     // the disc image that the game plays from, open until stopGame() returns
    private Surface surface;
    private boolean attached;
    private boolean audible, runRequested, leaving, filmTouch;
    private boolean heapTooNear;
    // Only the control thread uses these. Save the log even if Bridge.start fails.
    private boolean started, attempted, failed;
    private final Runnable poll = this::tick;

    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setDecorFitsSystemWindows(false);
        SurfaceView view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        Overlay overlay = new Overlay(this, getIntent().getFloatExtra("cameraSpeed", 1),
                TouchLayout.read(getIntent().getStringExtra("touchLayout")));
        FrameLayout screen = new FrameLayout(this);
        screen.addView(view);
        screen.addView(overlay);
        screen.setOnApplyWindowInsetsListener((parent, insets) -> {
            Insets safe = insets.getInsetsIgnoringVisibility(WindowInsets.Type.displayCutout());
            FrameLayout.LayoutParams box = (FrameLayout.LayoutParams)view.getLayoutParams();
            if (box.leftMargin != safe.left || box.topMargin != safe.top ||
                    box.rightMargin != safe.right || box.bottomMargin != safe.bottom) {
                box.setMargins(safe.left, safe.top, safe.right, safe.bottom);
                view.setLayoutParams(box);
            }
            return insets;
        });
        // Independent of the touch controls, which disappear while a gamepad plays in slot zero.
        message = new TextView(this);
        message.setText(R.string.preparing);
        message.setGravity(Gravity.CENTER);
        message.setBackgroundColor(0xcc000000);
        message.setTextColor(0xffffffff);
        message.setVisibility(View.GONE);
        int wrap = FrameLayout.LayoutParams.WRAP_CONTENT;
        screen.addView(message, new FrameLayout.LayoutParams(wrap, wrap, Gravity.CENTER));
        setContentView(screen);
        pads = new Pads(getSystemService(InputManager.class), overlay, ButtonChoice.read(getIntent().getStringExtra("buttons")));
        tilt = new Tilt(getSystemService(SensorManager.class), () -> getDisplay().getRotation());
        audio = new Sound(this);
        link = new SystemLink(getIntent().getBooleanExtra("systemLink", false), radio);
        lastRun = new LastRun(getFilesDir(), pads::reportLine);
        try {
            Bridge.load();
        } catch (LinkageError error) {
            leaving = true;
            finishGame(LOAD_FAILED, getString(R.string.native_error), "");
        }
    }

    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) {
            TouchPicture.hideSystemBars(getWindow());
        } else if (runRequested) {
            // The game runs on behind the notifications, and what the player lets go there does not reach this window.
            pads.letGo();
        }
    }

    protected void onResume() {
        super.onResume();
        if (!leaving)
            audio.start();
    }

    protected void onPause() {
        audio.close();
        sound(false, 0);
        super.onPause();
    }

    // Takes whether the game's sound may play. The request to run also depends on the surface.
    // The game can also run silently while it closes. message is a string resource, or 0 for no message.
    // A message stays until the player resumes or ends the game.
    void sound(boolean allowed, int message) {
        audible = allowed;
        update();
        if (message != 0 && !leaving && (interrupted == null || !interrupted.isShowing()))
            interrupted = new AlertDialog.Builder(this).setMessage(message).setCancelable(false)
                    .setPositiveButton(R.string.resume, (dialog, which) -> ui.post(audio::request))
                    .setNegativeButton(R.string.exit, (dialog, which) -> end(true)).show();
    }

    public void surfaceCreated(SurfaceHolder holder) {}

    public synchronized void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        surface = holder.getSurface();
        if (runRequested)
            control.execute(this::attach);
        else
            update();
    }

    // Gives the running game the current surface if one is available.
    // Only window handoffs take this lock, so the UI can detach without waiting
    // for a queued pause or stop, which can take a whole game frame or longer.
    private synchronized void attach() {
        if (started && surface != null) {
            Bridge.window(surface);
            attached = true;
        }
    }

    private synchronized void detach() {
        if (attached) {
            Bridge.window(null);
            attached = false;
        }
    }

    public synchronized void surfaceDestroyed(SurfaceHolder holder) {
        surface = null;
        detach();
        update();
    }

    // Check on arrival and tell the player once per loss. Ignore a late answer after a pause.
    private void startSystemLink() {
        if (!link.enabled)
            return;
        int current = ++wifiRun;
        link.start(() -> getApplicationContext().getSystemService(WifiManager.class));
        checking = wifi.scheduleWithFixedDelay(() -> {
            boolean available = SystemLink.available();
            ui.post(() -> {
                if (!runRequested || current != wifiRun)
                    return;
                if (!available && !warned)
                    Toast.makeText(this, R.string.no_wifi, Toast.LENGTH_LONG).show();
                warned = !available;
            });
        }, 0, 5, TimeUnit.SECONDS);
    }

    // Hide the preparation message and stop polling and input before queuing a pause or stop.
    private void stopPollingAndInput() {
        message.setVisibility(View.GONE);
        ui.removeCallbacks(poll);
        pads.pause();
        tilt.pause();
        if (checking != null)
            checking.cancel(false);
        link.pause();
    }

    // The UI requests a running game only when both sound and a surface
    // are available. The control thread starts, resumes or pauses it.
    private void update() {
        boolean run = !leaving && audible && surface != null;
        if (runRequested == run)
            return;
        runRequested = run;
        if (run) {
            startSystemLink();
            control.execute(this::start);
        } else {
            stopPollingAndInput();
            control.execute(() -> {
                if (started && Bridge.pause() != 0)
                    ui.post(this::end);
            });
        }
    }

    // On the control thread, attach any available surface after starting the game or before resuming it.
    // The UI thread then begins to listen to the controllers and to poll the game.
    // After a start that failed the activity ends, so one that still waits here does nothing.
    private void start() {
        if (failed)
            return;
        boolean resume = started;
        if (!started) {
            String drive = getIntent().getStringExtra("game");
            Uri document = getIntent().getParcelableExtra("image");
            if (document != null) {
                try {
                    image = ImageChoice.open(getContentResolver(), document);
                } catch (IOException gone) {
                    failed = true;
                    ui.post(this::imageLost);
                    return;
                }
                drive = Bridge.openFile(image.getFd());
            }
            attempted = true;
            String[] settings = getIntent().getStringArrayExtra("settings");
            started = Bridge.start(drive, getFilesDir().getPath(), link.enabled, settings) == 0;
            if (!started) {
                failed = true;
                ui.post(this::end);
                return;
            }
            lastRun.start();
        }
        attach();
        if (resume && Bridge.resume() != 0) {
            ui.post(this::end);
            return;
        }
        ui.post(() -> {
            if (runRequested && !ui.hasCallbacks(poll)) {
                pads.listen();
                tick();
            }
        });
    }

    // Ends the activity because the disc image cannot be opened.
    // The launcher could open it earlier. The file, permission to read it or its provider may now be unavailable.
    private void imageLost() {
        if (leaving)
            return;
        leaving = true;
        runRequested = false;
        stopPollingAndInput();
        finishGame(IMAGE_LOST, "", "");
    }

    // Poll the game, the motors and the gyroscope's use every 50 ms while the activity can play.
    // End the game if the Java heap may be growing toward its memory. During a main space loan, the pages just
    // before the lent addresses are closed to the heap (heap_loan.h).
    private void tick() {
        heapTooNear = Bridge.heapTooNear();
        if (heapTooNear || Bridge.stoppingOrEnded()) {
            end();
            return;
        }
        message.setVisibility(Bridge.preparing() ? View.VISIBLE : View.GONE);
        pads.poll();
        tilt.poll();
        ui.postDelayed(poll, POLL_MS);
    }

    // A gesture that starts during a film goes to the film alone, even while a controller plays.
    // Otherwise give the touch controls a chance to come back before looking for the view under the finger.
    public boolean dispatchTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        // The call also tells the game of the tap, which asks to skip the film.
        if (action == MotionEvent.ACTION_DOWN)
            filmTouch = runRequested && Bridge.film(true);
        if (filmTouch)
            return true;
        if (runRequested && (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN))
            pads.finger();
        return super.dispatchTouchEvent(event);
    }

    public boolean dispatchKeyEvent(KeyEvent event) {
        return (runRequested && pads.key(event)) || super.dispatchKeyEvent(event);
    }

    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        return (runRequested && pads.motion(event)) || super.dispatchGenericMotionEvent(event);
    }

    // Requests a pause and asks whether to resume or leave the game.
    // A thumb on the controls can trigger Back by accident.
    public void onBackPressed() {
        audio.block();
        sound(false, R.string.leave);
    }

    protected void onDestroy() {
        end();
        wifi.shutdownNow();
        audio.destroy();
        if (interrupted != null)
            interrupted.dismiss();
        super.onDestroy();
    }

    private void end() { end(false); }

    // Stops the game, saves its report and returns the result to the launcher. Only the first call counts.
    // The control thread does the work, after the calls that already wait there.
    private void end(boolean playerRequestedExit) {
        if (leaving)
            return;
        leaving = true;
        runRequested = false;
        stopPollingAndInput();
        if (playerRequestedExit) {
            message.setText(R.string.closing);
            message.setVisibility(View.VISIBLE);
        }
        control.execute(() -> {
            // Decide who ended the game before a close or stop() changes its state.
            LastRun.Ending ending = LastRun.Ending.GAME;
            if (started && !heapTooNear && !Bridge.stoppingOrEnded())
                ending = playerRequestedExit ? LastRun.Ending.PLAYER : LastRun.Ending.INTERRUPTED;
            // When the player ends the game, ask it to save the last solo campaign checkpoint, as closing the PC window does.
            // The wait also ends if the Java heap comes too near. Check the heap again if the wait fails.
            // If that check says the heap is too near, stopGame() reports it unless the stop fails.
            if (ending == LastRun.Ending.PLAYER && !Bridge.closeAndWait(CLOSE_MOST_MS))
                heapTooNear = Bridge.heapTooNear();
            detach();
            if (!attempted) {
                ui.post(() -> finishGame(SUCCESS, "", ""));
                return;
            }
            int result = stopGame();
            started = false;
            closeImage();
            String log = lastRun.finish(ending, result);
            String packs = Report.packFaults(new String(Bridge.last(), StandardCharsets.UTF_8));
            ui.post(() -> finishGame(result, log, packs));
        });
    }

    // Stops the game and returns the run's result: a failure to stop counts first, then the app's own reason for the end.
    private int stopGame() {
        if (Bridge.stop() != 0)
            return STOP_FAILED;
        if (heapTooNear)
            return HEAP_TOO_NEAR;
        return Bridge.result();
    }

    // Closes the disc image after the control thread calls stopGame(), even if the stop fails.
    // Game threads may still run after a failed stop.
    private void closeImage() {
        try {
            if (image != null)
                image.close();
        } catch (IOException ignored) {
            // It was only read.
        }
        image = null;
    }

    // Goes back to the first page with the game's result. Does nothing if Android is putting a new activity in this one's
    // place, as it may for a change that the manifest does not list. The new activity starts the game again. To Android
    // the two are one, so finish() here would close the new one.
    private void finishGame(int result, String log, String packs) {
        if (isChangingConfigurations())
            return;
        // RESULT_OK tells the launcher to read the report, even if the game failed.
        setResult(RESULT_OK, new Intent().putExtra("result", result).putExtra("log", log)
                .putExtra("packs", packs));
        finish();
    }
}
