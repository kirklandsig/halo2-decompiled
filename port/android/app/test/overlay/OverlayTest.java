// Check that the player sees the touch controls and can press them, and sees the hints where to drag in a level alone, with
// made-up fingers, gamepads and a window of a phone.
// The window, the drawing and the devices are stand-ins. The controls and all behind them are the app's own.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.graphics.Canvas;
import android.hardware.input.InputManager;
import android.util.DisplayMetrics;
import android.view.KeyEvent;
import android.view.MotionEvent;
import java.util.ArrayList;
import java.util.List;

import static android.view.MotionEvent.*;

public class OverlayTest {
    private static final int GAMEPAD = 0;
    private static final int LONG_SIDE = 2712, SHORT_SIDE = 1220;   // the screen's, in dots
    private static final int BUTTONS = Touch.MOVE;
    // A place without a button. A drag from there looks around.
    private static final float[] FREE = {LONG_SIDE / 2f, SHORT_SIDE / 2f};

    private final InputManager manager = new InputManager();
    private final Overlay overlay = new Overlay(new Context(), 1, new TouchLayout());
    private final Pads pads = new Pads(manager, overlay, new ButtonChoice());

    // Whether the player sees all buttons, each with its middle on the screen.
    private boolean seesButtons() {
        Canvas seen = overlay.picture();
        for (List<Float> disc : seen.discs) {
            float x = disc.get(0), y = disc.get(1);
            assert x > 0 && x < overlay.getWidth() && y > 0 && y < overlay.getHeight();
        }
        return seen.discs.size() == BUTTONS;
    }

    private boolean seesNothing() { return overlay.picture().discs.isEmpty(); }

    // Whether the player sees the two hints that say where to drag, which come and go together.
    private boolean seesHints() {
        List<String> texts = overlay.picture().texts;
        boolean look = texts.contains(overlay.getResources().getString(R.string.look));
        assert look == texts.contains(overlay.getResources().getString(R.string.move));
        return look;
    }

    // Whether the player sees the hints after the game's next word on whether the view can be turned now.
    private boolean seesHintsWhen(boolean mayLook) {
        Bridge.mayLook = mayLook;
        pads.poll();
        assert seesButtons();
        return seesHints();
    }

    // Put a finger down on the screen as Play does. The places are those of all fingers, with this one's last.
    private void down(float... places) {
        int finger = places.length / 2 - 1;
        pads.finger();
        overlay.onTouchEvent(MotionEvent.touch(finger == 0 ? ACTION_DOWN : ACTION_POINTER_DOWN, finger, places));
    }

    // Lift the finger whose place is the last. The game still sees its button pressed until the controls are reset:
    // Touch holds a short tap for a moment, and the clock of this test stands still.
    private void up(float... places) {
        int finger = places.length / 2 - 1;
        overlay.onTouchEvent(MotionEvent.touch(finger == 0 ? ACTION_UP : ACTION_POINTER_UP, finger, places));
    }

    private void tapGamepad() {
        pads.key(new KeyEvent(GAMEPAD, KeyEvent.ACTION_DOWN, ButtonChoice.BUTTON_A));
        pads.key(new KeyEvent(GAMEPAD, KeyEvent.ACTION_UP, ButtonChoice.BUTTON_A));
    }

    private static boolean gameSeesStart() { return (Bridge.states[0][0] & 1 << Touch.START) != 0; }

    // Check that the player sees all buttons as soon as the game takes input, and that Start works.
    // The window has shown pictures before that. A gamepad stands in Android's list all the time.
    private void startsWithButtons() {
        manager.count = 1;
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        assert seesNothing();
        pads.listen();
        assert seesButtons();
        float[] start = start();
        down(start);
        assert gameSeesStart();
        up(start);
        System.out.println("PASS all 16 buttons are seen from the start, beside a gamepad that nobody uses, and Start works");
    }

    // The middle of Start. The buttons are drawn in the order of their numbers.
    private float[] start() {
        List<Float> disc = new ArrayList<>(overlay.picture().discs).get(Touch.START);
        return new float[]{disc.get(0), disc.get(1)};
    }

    // A finger brings the buttons back and presses nothing, wherever it lands. The next one presses, even beside it.
    private void comesBack() {
        float[] start = start();
        tapGamepad();
        assert seesNothing();
        down(start);
        assert seesButtons() && !gameSeesStart();
        down(FREE[0], FREE[1], start[0], start[1]);
        assert gameSeesStart();
        up(FREE[0], FREE[1], start[0], start[1]);
        up(FREE);

        // A finger rests on the screen while the gamepad is used. Another one brings the buttons back.
        down(FREE);
        tapGamepad();
        assert seesNothing();
        down(FREE[0], FREE[1], start[0], start[1]);
        assert seesButtons() && !gameSeesStart();
        up(FREE[0], FREE[1], start[0], start[1]);
        up(FREE);
        down(start);
        assert gameSeesStart();
        up(start);
        System.out.println("PASS the finger that brings the buttons back presses nothing, and the next one does");
    }

    // Check when the buttons disappear and when they work again. A film, a window with no size and a pause hide them.
    // They stay visible in an upright window. When the window loses focus, they stay visible but cannot be pressed.
    private void comesBackAfterInterruptions() {
        Bridge.film = true;
        pads.poll();
        assert seesNothing();
        Bridge.film = false;
        pads.poll();
        assert seesButtons();
        overlay.resize(0, 0);
        assert seesNothing();
        overlay.resize(SHORT_SIDE, LONG_SIDE);
        assert seesButtons();
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        assert seesButtons();
        float[] start = start();
        overlay.focus(false);
        assert seesButtons() && !overlay.onTouchEvent(MotionEvent.touch(ACTION_DOWN, 0, start)) && !gameSeesStart();
        overlay.focus(true);
        down(start);
        assert gameSeesStart();
        pads.pause();
        assert seesNothing();
        pads.listen();
        assert seesButtons() && !gameSeesStart();
        System.out.println("PASS the buttons are back after a film, no size, an upright window, a lost focus and a pause");
    }

    // Return how wide the smallest button is, in dots, on a phone that says this of its dots per inch.
    private float smallestButton(float dotsPerInch) {
        DisplayMetrics.stated = dotsPerInch;
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        assert seesButtons() : dotsPerInch;
        float smallest = LONG_SIDE;
        for (List<Float> disc : overlay.picture().discs)
            smallest = Math.min(smallest, 2 * disc.get(2));
        return smallest;
    }

    // Check the smallest button's width when the phone reports far too few or far too many dots per inch.
    // On this phone it stays at least 4.8 mm wide and at most a tenth wider than with the true number.
    // At the minimum unit size from TouchLayout.wantedUnit it is 4.86 mm wide here.
    // If the phone reports zero, Android's own density counts.
    private void wrongDots() {
        float real = smallestButton(DisplayMetrics.REAL_DPI);
        for (float stated : new float[]{1, 72, 160, 300, 700, 5000, 1e9f}) {
            float smallest = smallestButton(stated);
            assert smallest >= 4.8f * DisplayMetrics.REAL_DPI / 25.4f && smallest <= 1.1 * real : stated + " gives " + smallest;
        }
        assert Math.abs(smallestButton(0) / real - 1) < .1;
        System.out.println("PASS all 16 buttons large enough for a finger, however many dots an inch the phone states");
    }

    // Check that the hints appear only while the player can look around. Touching a drag area then dismisses them
    // even if the finger stays still. In a menu the hints would cover the words at its lower edge.
    // Earlier touches do not dismiss them because Bridge.mayLook is false throughout the earlier checks.
    private void hintsInPlay() {
        assert !seesHintsWhen(false);
        down(FREE);
        up(FREE);
        assert seesHintsWhen(true) && !seesHintsWhen(false) && seesHintsWhen(true);
        float[] start = start();
        down(start);
        up(start);
        assert seesHints();
        down(FREE);
        up(FREE);
        assert !seesHints() && !seesHintsWhen(false) && !seesHintsWhen(true);
        System.out.println("PASS the hints where to drag are seen in a level until the first drag there, and never in a menu");
    }

    // Check that the hints also go at once when the finger of the first drag has been on the screen since a menu.
    private void hintsEndUnderRestingFinger() {
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        pads.listen();
        assert !seesHintsWhen(false);
        down(FREE);
        assert seesHintsWhen(true);
        overlay.onTouchEvent(MotionEvent.touch(ACTION_MOVE, 0, FREE[0] + 50, FREE[1]));
        assert !seesHints();
        System.out.println("PASS the hints go at the first drag in a level, also with a finger that has rested there since a menu");
    }

    public static void main(String[] args) {
        OverlayTest test = new OverlayTest();
        test.startsWithButtons();
        test.comesBack();
        test.comesBackAfterInterruptions();
        test.wrongDots();
        test.hintsInPlay();
        new OverlayTest().hintsEndUnderRestingFinger();
    }
}
