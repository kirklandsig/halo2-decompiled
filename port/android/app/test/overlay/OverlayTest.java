// Check that the player sees the touch controls and can press them, and that the hints where to drag show only in a level.
// Start at main() for the sequence of checks. heldTriggers() compares the lit buttons with what reaches the game.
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
    static final int FIRST_PLAYER = 0;
    private static final int BUTTON_WORD = 0;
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

    // Lift the last finger in the list. Unless reset, a short tap lasts 66 ms from the touch, except with tap to hold.
    // Only overlay.tick() advances the clock, one sample at a time.
    private void up(float... places) {
        sendLastFingerEvent(ACTION_UP, ACTION_POINTER_UP, places);
    }

    private void tapGamepad() {
        pads.key(new KeyEvent(GAMEPAD, KeyEvent.ACTION_DOWN, ButtonChoice.BUTTON_A));
        pads.key(new KeyEvent(GAMEPAD, KeyEvent.ACTION_UP, ButtonChoice.BUTTON_A));
    }

    private static boolean gameSeesButton(int button) {
        if (button >= Touch.A)
            return Bridge.states[FIRST_PLAYER][1 + button - Touch.A] == 255;
        return (Bridge.states[FIRST_PLAYER][BUTTON_WORD] & 1 << button) != 0;
    }

    // Check that the player sees all buttons as soon as the game takes input, and that Start works.
    // The window has shown pictures before that. A gamepad stands in Android's list all the time.
    private void startsWithButtons() {
        manager.count = 1;
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        assert seesNoCircles();
        // Settings and Arrange join each label. The test labels still show two lines in play.
        assert TouchPicture.singleLineLabels(overlay.getResources())[Touch.START].equals("one two");
        pads.listen();
        assert seesButtons();
        assert overlay.picture().texts.containsAll(List.of("one", "two"));
        float[] start = buttonCenter(Touch.START);
        down(start);
        assert gameSeesButton(Touch.START);
        up(start);
        System.out.println("PASS all 16 buttons are seen from the start, beside a gamepad that nobody uses, and Start works");
    }

    // Return the center of a button. The buttons are drawn in the order of their numbers.
    private float[] buttonCenter(int button) {
        List<Float> disc = discs(overlay.picture()).get(button);
        return new float[]{disc.get(CENTER_X), disc.get(CENTER_Y)};
    }

    // A finger brings the buttons back and presses nothing, wherever it lands. A second finger can press Start.
    private void comesBack() {
        float[] start = buttonCenter(Touch.START);
        tapGamepad();
        assert seesNoCircles();
        down(start);
        assert seesButtons() && !gameSeesButton(Touch.START);
        down(FREE[0], FREE[1], start[0], start[1]);
        assert gameSeesButton(Touch.START);
        up(FREE[0], FREE[1], start[0], start[1]);
        up(FREE);

        // A finger rests on the screen while the gamepad is used. Another one brings the buttons back.
        down(FREE);
        tapGamepad();
        assert seesNoCircles();
        down(FREE[0], FREE[1], start[0], start[1]);
        assert seesButtons() && !gameSeesButton(Touch.START);
        up(FREE[0], FREE[1], start[0], start[1]);
        up(FREE);
        down(start);
        assert gameSeesButton(Touch.START);
        up(start);
        System.out.println("PASS the finger that brings the buttons back presses nothing, and the next one does");
    }

    // The finger that brings the buttons back can miss the overlay entirely.
    private void missedFirstFinger() {
        float[] start = buttonCenter(Touch.START);
        for (boolean unfocused : new boolean[]{true, false}) {
            tapGamepad();
            assert seesNoCircles();
            if (unfocused) {
                overlay.focus(false);
                pads.letGo();
                down(start);
                overlay.focus(true);
            } else {
                pads.pause();
                pads.finger();
                pads.listen();
                // The first finger found no touch target. Only Play sees the second finger land.
                assert seesNoCircles();
                pads.finger();
            }
            assert seesButtons() && !gameSeesButton(Touch.START);
            down(start);
            assert gameSeesButton(Touch.START) : unfocused ? "focus" : "resume";
            up(start);
        }
        System.out.println("PASS the first tap on visible buttons works after regaining focus or resuming");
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
        float[] start = buttonCenter(Touch.START);
        overlay.focus(false);
        assert seesButtons() && !overlay.onTouchEvent(MotionEvent.touch(ACTION_DOWN, 0, start));
        assert !gameSeesButton(Touch.START);
        overlay.focus(true);
        down(start);
        assert gameSeesButton(Touch.START);
        pads.pause();
        assert seesNoCircles();
        pads.listen();
        assert seesButtons() && !gameSeesButton(Touch.START);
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
        float[] start = buttonCenter(Touch.START);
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

    private void checkTriggers(boolean held) {
        for (int button : new int[]{Touch.GRENADE, Touch.FIRE}) {
            assert gameSeesButton(button) == held;
            assert overlay.picture().fills.get(button) == (held ? TouchPicture.GOLD : TouchPicture.INK);
        }
    }

    // A held Fire follows a pickup and a drop with no finger event. Neither creates a Grenade press.
    private void fireBoth() {
        manager.count = 2;
        layout.fireBoth = true;
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        pads.listen();
        Bridge.mayLook = true;
        pads.poll();
        float[] fire = buttonCenter(Touch.FIRE);
        down(fire);
        assert gameSeesButton(Touch.FIRE) && !gameSeesButton(Touch.GRENADE);
        assert overlay.picture().fills.get(Touch.GRENADE) == TouchPicture.INK;
        Bridge.twoWeapons = true;
        overlay.tick();
        assert overlay.picture().fills.get(Touch.GRENADE) == TouchPicture.GOLD;
        assert overlay.picture().fills.get(Touch.FIRE) == TouchPicture.GOLD;
        overlay.onTouchEvent(MotionEvent.touch(ACTION_MOVE, 0, FREE));
        overlay.tick();
        assert Bridge.states[0][Pad.STICKS + Pad.RIGHT_X] != 0 && Bridge.states[0][Pad.TOUCH] == 2;
        assert gameSeesButton(Touch.FIRE) && !gameSeesButton(Touch.GRENADE);
        Bridge.twoWeapons = false;
        overlay.tick();
        assert overlay.picture().fills.get(Touch.GRENADE) == TouchPicture.INK && gameSeesButton(Touch.FIRE);
        Bridge.twoWeapons = true;
        overlay.tick();
        up(FREE);
        checkTriggers(false);

        layout.setTapToHold(Touch.FIRE, true);
        down(fire);
        up(fire);
        overlay.tick();
        assert gameSeesButton(Touch.FIRE) && overlay.picture().fills.get(Touch.GRENADE) == TouchPicture.GOLD;
        Bridge.mayLook = false;
        overlay.tick();
        checkTriggers(false);
        Bridge.mayLook = true;
        down(fire);
        pads.pause();
        assert !gameSeesButton(Touch.FIRE) && !gameSeesButton(Touch.GRENADE);
        pads.listen();
        checkTriggers(false);

        // A controller can take over, and a second controller can play beside touch.
        assert pads.motion(new MotionEvent(0).with(AXIS_RTRIGGER, 1));
        assert gameSeesButton(Touch.FIRE) && !gameSeesButton(Touch.GRENADE) && Bridge.states[0][Pad.TOUCH] == 0;
        assert pads.motion(new MotionEvent(1).with(AXIS_RTRIGGER, 1));
        down(fire);
        up(fire);
        checkTriggers(false);
        down(fire);
        assert Bridge.states[0][Pad.TOUCH] == 2 && Bridge.states[1][Pad.TOUCH] == 0;
        assert Bridge.states[1][7] == 0 && Bridge.states[1][8] == 255;
        overlay.onTouchEvent(MotionEvent.touch(ACTION_CANCEL, 0, fire));
        checkTriggers(false);
        Bridge.twoWeapons = false;
        System.out.println("PASS Fire follows both hands through aiming, holds and releases, only on touch");
    }

    private void holdTriggers() {
        checkTriggers(false);
        for (int button : new int[]{Touch.GRENADE, Touch.FIRE}) {
            float[] center = buttonCenter(button);
            down(center);
            up(center);
        }
        // Outlast an ordinary tap. Only the holds keep the timer going.
        overlay.tick();
        overlay.tick();
        overlay.tick();
        checkTriggers(true);
    }

    private void heldTriggers(int width, int height) {
        manager.count = 1;
        layout.setTapToHold(Touch.GRENADE, true);
        layout.setTapToHold(Touch.FIRE, true);
        overlay.resize(width, height);
        pads.listen();
        Bridge.mayLook = true;
        pads.poll();

        holdTriggers();
        float[] fire = buttonCenter(Touch.FIRE);
        down(fire);
        assert !gameSeesButton(Touch.FIRE) && gameSeesButton(Touch.GRENADE);
        assert overlay.picture().fills.get(Touch.FIRE) == TouchPicture.INK;
        up(fire);
        down(fire);
        checkTriggers(true);
        // A scene takes the view while the finger still rests on Fire.
        Bridge.mayLook = false;
        overlay.tick();
        checkTriggers(false);
        up(fire);

        // The menu still gets ordinary taps.
        down(fire);
        up(fire);
        assert gameSeesButton(Touch.FIRE);
        overlay.tick();
        overlay.tick();
        checkTriggers(false);
        Bridge.mayLook = true;
        holdTriggers();
        float[] start = buttonCenter(Touch.START);
        down(start);
        up(start);
        Bridge.mayLook = false;
        pads.poll();
        checkTriggers(false);
        assert gameSeesButton(Touch.START);

        Bridge.mayLook = true;
        holdTriggers();
        // A film can start in the middle of a gesture. The first thumb still has to lift.
        float x = width / 2f, y = height / 2f;
        down(x, y);
        Bridge.film = true;
        pads.poll();
        assert seesNoCircles() && !gameSeesButton(Touch.GRENADE) && !gameSeesButton(Touch.FIRE);
        down(x, y, fire[0], fire[1]);
        up(x, y, fire[0], fire[1]);
        assert !gameSeesButton(Touch.FIRE);
        up(x, y);
        Bridge.film = false;
        pads.poll();
        holdTriggers();
        overlay.focus(false);
        overlay.focus(true);
        holdTriggers();
        pads.pause();
        assert !gameSeesButton(Touch.GRENADE) && !gameSeesButton(Touch.FIRE);
        pads.listen();
        holdTriggers();
        tapGamepad();
        assert seesNoCircles() && !gameSeesButton(Touch.GRENADE) && !gameSeesButton(Touch.FIRE);
        down(fire);
        up(fire);
        checkTriggers(false);
        System.out.println("PASS both triggers light and let go on a scene, menu, film, lost focus, pause or gamepad on "
                + width + " by " + height);
    }

    private void crouch(float[] button) {
        down(button);
        up(button);
        overlay.tick();
        assert gameSeesButton(Touch.CROUCH) && overlay.picture().fills.get(Touch.CROUCH) == TouchPicture.MINT;
    }

    // Check that Crouch releases when the player loses camera control, pauses, loses focus or uses a gamepad.
    // The first touch after gamepad use only brings the buttons back. The next two taps crouch and stand.
    private void tapToCrouch() {
        manager.count = 1;
        layout.setTapToHold(Touch.CROUCH, true);
        overlay.resize(LONG_SIDE, SHORT_SIDE);
        pads.listen();
        Bridge.mayLook = true;
        pads.poll();
        float[] button = buttonCenter(Touch.CROUCH);
        crouch(button);
        Canvas before = overlay.picture();
        Bridge.mayLook = false;
        overlay.tick();
        assert !gameSeesButton(Touch.CROUCH) && overlay.picture() != before;
        assert overlay.picture().fills.get(Touch.CROUCH) == TouchPicture.INK;
        Bridge.mayLook = true;
        pads.poll();
        assert !gameSeesButton(Touch.CROUCH);

        crouch(button);
        float[] start = buttonCenter(Touch.START);
        down(start);
        up(start);
        Bridge.mayLook = false;
        overlay.tick();
        assert !gameSeesButton(Touch.CROUCH) && gameSeesButton(Touch.START);
        Bridge.mayLook = true;
        crouch(button);
        pads.pause();
        assert !gameSeesButton(Touch.CROUCH);
        pads.listen();
        assert !gameSeesButton(Touch.CROUCH);
        crouch(button);
        overlay.focus(false);
        overlay.focus(true);
        assert !gameSeesButton(Touch.CROUCH);

        crouch(button);
        tapGamepad();
        assert !gameSeesButton(Touch.CROUCH);
        down(button);
        up(button);
        assert !gameSeesButton(Touch.CROUCH);
        crouch(button);
        down(button);
        up(button);
        assert !gameSeesButton(Touch.CROUCH);
        System.out.println("PASS Crouch releases on loss of camera control, pause, loss of focus or gamepad use");
    }

    public static void main(String[] args) {
        OverlayTest test = new OverlayTest();
        test.startsWithButtons();
        test.comesBack();
        test.missedFirstFinger();
        test.releasesStick();
        test.comesBackAfterInterruptions();
        test.wrongDots();
        test.hintsInPlay();
        new OverlayTest().hintsEndUnderRestingFinger();
        new OverlayTest().fireBoth();
        new OverlayTest().tapToCrouch();
        new OverlayTest().heldTriggers(2340, 1080);
        new OverlayTest().heldTriggers(1080, 2340);
    }
}
