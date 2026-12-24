package io.github.kirklandsig.halo2port;

import android.app.*;
import android.content.Intent;
import android.hardware.input.InputManager;
import android.os.*;
import android.view.*;
import android.widget.FrameLayout;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;

public final class Play extends Activity implements SurfaceHolder.Callback {
    static final int LOAD_FAILED = -2;

    // The library belongs to the process. A new activity must queue behind
    // the previous one's stop, even when Android replaces the activity.
    private static final ExecutorService control = Executors.newSingleThreadExecutor();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private Sound audio;
    private AlertDialog interrupted;
    private Pads pads;
    private Surface surface;
    private boolean attached;
    private boolean audible, playing, leaving, filmTouch;
    private boolean started, attempted; // control thread only
    private final Runnable poll = this::tick;

    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setDecorFitsSystemWindows(false);
        SurfaceView view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        Overlay overlay = new Overlay(this);
        FrameLayout screen = new FrameLayout(this);
        screen.addView(view);
        screen.addView(overlay);
        setContentView(screen);
        pads = new Pads(getSystemService(InputManager.class), overlay);
        audio = new Sound(this);
        try {
            Bridge.load();
        } catch (LinkageError error) {
            leaving = true;
            finishGame(LOAD_FAILED, getString(R.string.native_error));
        }
    }

    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) {
            WindowInsetsController bars = getWindow().getInsetsController();
            bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            bars.hide(WindowInsets.Type.systemBars());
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

    // The game runs only while its sound may play. A message, if any,
    // stays until the player resumes or ends the game.
    void sound(boolean allowed, int message) {
        audible = allowed;
        update();
        if (message != 0 && !leaving && (interrupted == null || !interrupted.isShowing()))
            interrupted = new AlertDialog.Builder(this).setMessage(message).setCancelable(false)
                    .setPositiveButton(R.string.resume, (dialog, which) -> ui.post(audio::request))
                    .setNegativeButton(R.string.exit, (dialog, which) -> end()).show();
    }

    public void surfaceCreated(SurfaceHolder holder) {}

    public synchronized void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        surface = holder.getSurface();
        if (playing)
            control.execute(this::attach);
        else
            update();
    }

    // Only window handoffs take this lock. Detach never has to wait behind
    // a queued pause or stop, which can take a whole game frame or longer.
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

    private void update() {
        boolean run = !leaving && audible && surface != null;
        if (playing == run)
            return;
        playing = run;
        if (run) {
            control.execute(this::start);
        } else {
            pads.close();
            ui.removeCallbacks(poll);
            control.execute(() -> {
                if (started && Bridge.pause() != 0)
                    ui.post(this::end);
            });
        }
    }

    private void start() {
        boolean resume = started;
        if (!started) {
            String drive = getIntent().getStringExtra("game");
            attempted = true;
            started = Bridge.start(drive, getFilesDir().getPath()) == 0;
            if (!started) {
                ui.post(this::end);
                return;
            }
        }
        attach();
        if (resume && Bridge.resume() != 0) {
            ui.post(this::end);
            return;
        }
        ui.post(() -> {
            if (playing && !ui.hasCallbacks(poll)) {
                pads.listen();
                tick();
            }
        });
    }

    private void tick() {
        if (Bridge.ended()) {
            end();
            return;
        }
        pads.poll();
        ui.postDelayed(poll, 50);
    }

    // A film takes the whole gesture, even with a controller connected.
    public boolean dispatchTouchEvent(MotionEvent event) {
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN)
            filmTouch = playing && Bridge.film(true);
        return filmTouch || super.dispatchTouchEvent(event);
    }

    public boolean dispatchKeyEvent(KeyEvent event) {
        return (playing && pads.key(event)) || super.dispatchKeyEvent(event);
    }

    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        return (playing && pads.motion(event)) || super.dispatchGenericMotionEvent(event);
    }

    // Back is a swipe from the edge, close to a thumb that plays. Ask first.
    public void onBackPressed() {
        audio.block();
        sound(false, R.string.leave);
    }

    protected void onDestroy() {
        end();
        audio.destroy();
        if (interrupted != null)
            interrupted.dismiss();
        super.onDestroy();
    }

    private void end() {
        if (leaving)
            return;
        leaving = true;
        playing = false;
        ui.removeCallbacks(poll);
        pads.close();
        control.execute(() -> {
            detach();
            if (!attempted) {
                ui.post(() -> finishGame(0, ""));
                return;
            }
            int stopped = Bridge.stop();
            int result = stopped == 0 ? Bridge.result() : -1;
            started = false;
            String log = Report.tail(new String(Bridge.last(), StandardCharsets.UTF_8), result);
            ui.post(() -> finishGame(result, log));
        });
    }

    private void finishGame(int result, String log) {
        setResult(RESULT_OK, new Intent().putExtra("result", result).putExtra("log", log));
        finish();
    }
}
