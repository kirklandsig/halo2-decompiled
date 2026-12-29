// Check that the player sees the touch controls and can press them, and that the hints where to drag show only in a level.
// The test has made-up fingers, gamepads and a window of a phone.
// The window, the drawing, the devices and the native bridge are stand-ins. The controls are the app's own.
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
    private static final int FIRST_PLAYER = 0, BUTTON_WORD = 0;
    // Each circle recorded by Canvas.drawCircle has these three entries.
    static final int CENTER_X = 0, CENTER_Y = 1, RADIUS = 2;
    private static final int LONG_SIDE = 2712, SHORT_SIDE = 1220;   // the screen's, in dots
    private static final int BUTTONS = Touch.MOVE;
    // A place without a button. A drag from there looks around.
    private static final float[] FREE = {LONG_SIDE / 2f, SHORT_SIDE / 2f};

    private final InputManager manager = new InputManager();
    private final TouchLayout layout = new TouchLayout();
    private final Overlay overlay = new Overlay(new Context(), 1, layout);
    private final Pads pads = new Pads(manager, overlay, new ButtonChoice());

    // Return the circles in drawing order so both overlay tests can look up a button by its number.
    static List<List<Float>> discs(Canvas picture) { return new ArrayList<>(picture.discs); }

    // Whether the player sees the 16 buttons and no stick, which would add circles of its own. Check that every center is
    // on the screen.
    private boolean seesButtons() {
        Canvas seen = overlay.picture();
        for (List<Float> disc : seen.discs) {
            float x = disc.get(CENTER_X), y = disc.get(CENTER_Y);
            assert x > 0 && x < overlay.getWidth() && y > 0 && y < overlay.getHeight();
        }
        return seen.discs.size() == BUTTONS;
    }

    private boolean seesNoCircles() { return overlay.picture().discs.isEmpty(); }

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

    // Send the event for the last x,y pair, using the pointer action when other fingers are present.
    private void sendLastFingerEvent(int singleAction, int pointerAction, float[] places) {
        int finger = places.length / 2 - 1;
        int action = finger == 0 ? singleAction : pointerAction;
        overlay.onTouchEvent(MotionEvent.touch(action, finger, places));
    }

    // Put a finger down on the screen as Play does. The places are those of all fingers, with this one's last.
    private void down(float... places) {
        pads.finger();
        sendLastFingerEvent(ACTION_DOWN, ACTION_POINTER_DOWN, places);
    }

    // Lift the finger whose place is the last. The game still sees its button pressed until the controls are reset:
    // Touch holds a short tap for a moment, and the clock of this test stands still.
    private void up(float... places) {
        sendLastFingerEvent(ACTION_UP, ACTION_POINTER_UP, places);
    }

    private void tapGamepad() {
        pads.key(new KeyEvent(GAMEPAD, KeyEvent.ACTION_DOWN, ButtonChoice.BUTTON_A));
        pads.key(new KeyEvent(GAMEPAD, KeyEvent.ACTION_UP, ButtonChoice.BUTTON_A));
    }

    private static boolean gameSeesStart() {
        return (Bridge.states[FIRST_PLAYER][BUTTON_WORD] & 1 << Touch.START) != 0;
    }

    // Check that the player sees all buttons as soon as the game takes input, and that Start works.
    // The window has shown pictures before that. A gamepad stands in Android's list all the time.
    private void startsWithButtons() {
        manager.count = 1;
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        assert seesNoCircles();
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
        List<Float> disc = discs(overlay.picture()).get(Touch.START);
        return new float[]{disc.get(CENTER_X), disc.get(CENTER_Y)};
    }

    // A finger brings the buttons back and presses nothing, wherever it lands. The next one presses, even beside it.
    private void comesBack() {
        float[] start = start();
        tapGamepad();
        assert seesNoCircles();
        down(start);
        assert seesButtons() && !gameSeesStart();
        down(FREE[0], FREE[1], start[0], start[1]);
        assert gameSeesStart();
        up(FREE[0], FREE[1], start[0], start[1]);
        up(FREE);

        // A finger rests on the screen while the gamepad is used. Another one brings the buttons back.
        down(FREE);
        tapGamepad();
        assert seesNoCircles();
        down(FREE[0], FREE[1], start[0], start[1]);
        assert seesButtons() && !gameSeesStart();
        up(FREE[0], FREE[1], start[0], start[1]);
        up(FREE);
        down(start);
        assert gameSeesStart();
        up(start);
        System.out.println("PASS the finger that brings the buttons back presses nothing, and the next one does");
    }

    // Lifting the movement thumb hides the stick, whether or not another finger is still looking around.
    // The thumb comes down one dot to the left of FREE, in the half of the screen where a drag moves the player.
    private void releasesStick() {
        float x = FREE[0] - 1, y = FREE[1];
        down(x, y);
        assert overlay.picture().discs.size() > BUTTONS;
        up(x, y);
        assert seesButtons();
        down(FREE);
        down(FREE[0], FREE[1], x, y);
        assert overlay.picture().discs.size() > BUTTONS;
        up(FREE[0], FREE[1], x, y);
        assert seesButtons();
        up(FREE);
    }

    // Check when the buttons disappear and when they work again. A film, a window with no size and a pause hide them.
    // They stay visible in an upright window. When the window loses focus, they stay visible but cannot be pressed.
    private void comesBackAfterInterruptions() {
        Bridge.film = true;
        pads.poll();
        assert seesNoCircles();
        Bridge.film = false;
        pads.poll();
        assert seesButtons();
        overlay.resize(0, 0);
        assert seesNoCircles();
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
        assert seesNoCircles();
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
            smallest = Math.min(smallest, 2 * disc.get(RADIUS));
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

    private boolean crouched() {
        return (Bridge.states[FIRST_PLAYER][BUTTON_WORD] & 1 << Touch.CROUCH) != 0;
    }

    private void crouch(float[] button) {
        down(button);
        up(button);
        overlay.tick();
        assert crouched() && overlay.picture().fills.get(Touch.CROUCH) == TouchPicture.MINT;
    }

    // With neither thumb on the screen, pause or finish the level, leave the app, then use a controller.
    // Resume each time and check the next tap starts from standing.
    private void tapToCrouch() {
        manager.count = 1;
        layout.tapToCrouch = true;
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        pads.listen();
        Bridge.mayLook = true;
        pads.poll();
        List<Float> disc = discs(overlay.picture()).get(Touch.CROUCH);
        float[] button = {disc.get(CENTER_X), disc.get(CENTER_Y)};
        crouch(button);
        Canvas before = overlay.picture();
        Bridge.mayLook = false;
        overlay.tick();
        assert !crouched() && overlay.picture() != before;
        assert overlay.picture().fills.get(Touch.CROUCH) == TouchPicture.INK;
        Bridge.mayLook = true;
        pads.poll();
        assert !crouched();

        crouch(button);
        down(start());
        up(start());
        Bridge.mayLook = false;
        overlay.tick();
        assert !crouched() && gameSeesStart();
        Bridge.mayLook = true;
        crouch(button);
        pads.pause();
        assert !crouched();
        pads.listen();
        assert !crouched();
        crouch(button);
        overlay.focus(false);
        overlay.focus(true);
        assert !crouched();

        crouch(button);
        tapGamepad();
        assert !crouched();
        down(button);
        up(button);
        assert !crouched();
        crouch(button);
        down(button);
        up(button);
        assert !crouched();
        System.out.println("PASS Crouch releases between levels, on pause, in the background and when a gamepad takes over");
    }

    public static void main(String[] args) {
        OverlayTest test = new OverlayTest();
        test.startsWithButtons();
        test.comesBack();
        test.releasesStick();
        test.comesBackAfterInterruptions();
        test.wrongDots();
        test.hintsInPlay();
        new OverlayTest().hintsEndUnderRestingFinger();
        new OverlayTest().tapToCrouch();
    }
}
