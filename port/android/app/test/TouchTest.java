// Exercise the touch layout and input without an Android display.
// Simulate timed drags and check the stick positions and direct angles in the snapshots the game reads.
// Start at run for the order of the tests. Thumb is the finger in the tests of the camera speeds and the flicks.
package io.github.kirklandsig.halo2port;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import static io.github.kirklandsig.halo2port.Test.*;
import static io.github.kirklandsig.halo2port.Touch.*;
import static io.github.kirklandsig.halo2port.TouchLayout.*;

final class TouchTest {
    // The long phone that most of the tests use, with what its camera and the system's bars take from each side.
    private static final int PHONE_WIDTH = 2992, PHONE_HEIGHT = 1344, PHONE_DPI = 480;
    private static final int INSET_LEFT = 144, INSET_TOP = 80, INSET_RIGHT = 72, INSET_BOTTOM = 80;
    private static final float PIXELS_PER_MM = pixelsPerMm(PHONE_DPI);
    private static final int FINGER_ID_COUNT = Integer.SIZE; // One bit per finger in Touch.
    private static final int B_PRESSURE = A_PRESSURE + B - A;
    private static final int TAP_DURATION_MS = 40, EXPECTED_PRESS_MS = 66;
    private static final int STICK_DEAD_ZONE = 9000;
    // How often the tests of the camera speeds read the stick, and the drag that takes all of it at the usual speed.
    private static final int READS_PER_SECOND = 30, FULL_STICK_MM_PER_SECOND = 80;
    private static final int FLICK_READS = 4, FLICK_MM_PER_READ = 6;
    // The longest time that the view may turn after a flick, for each step of 1.0 above the usual camera speed.
    private static final double FLICK_SECONDS_PER_STEP = .2;
    private static final int[] neutral = new int[TOUCH_FLAG + 1];
    static { neutral[TOUCH_FLAG] = 1; }

    private static float pixelsPerMm(int dotsPerInch) { return dotsPerInch / 25.4f; }

    // A screen with its camera on the left or on the right.
    record Screen(int width, int height, int dotsPerInch, boolean cameraOnRight) {
        float pixelsPerMm() { return TouchTest.pixelsPerMm(dotsPerInch); }

        // The edges for the usual layout, free of the camera and the system's bars, below the game's counters.
        float left() { return (cameraOnRight ? 4 : 8) * pixelsPerMm(); }
        float right() { return width - (cameraOnRight ? 8 : 4) * pixelsPerMm(); }
        float top() { return Math.max(highest(), countersEnd(width, height)); }
        float bottom() { return height - 5 * pixelsPerMm(); }
        // The upper edge for a button that the player moves, which may lie beside the counters.
        float highest() { return 4 * pixelsPerMm(); }

        Area area() {
            Bounds safe = new Bounds(left(), highest(), right(), bottom());
            return new Area(safe, safe, safe, width / 2f, top(), wantedUnit(pixelsPerMm(), height), pixelsPerMm());
        }

        Touch touch() { return touch(new TouchLayout()); }

        Touch touch(TouchLayout layout) {
            Touch touch = new Touch(1, layout);
            touch.layOut(area());
            return touch;
        }
    }

    // Phones of 16:9, 19.5:9, 20:9 and a little longer and tablets of 16:10 and 4:3, each with its camera on either side.
    static final List<Screen> SCREENS = new ArrayList<>();
    static {
        int[][] sizes = {{1280, 720, 320}, {2340, 1080, 400}, {2400, 1080, 400}, {2408, 1080, 400},
                {PHONE_WIDTH, PHONE_HEIGHT, PHONE_DPI}, {3200, 1440, 420}, {1920, 1200, 224}, {2048, 1536, 264}};
        for (int[] size : sizes)
            for (boolean cameraOnRight : new boolean[]{false, true})
                SCREENS.add(new Screen(size[0], size[1], size[2], cameraOnRight));
    }

    private static Touch phone() { return phone(new TouchLayout()); }

    private static Touch phone(TouchLayout layout) {
        Touch touch = new Touch(1, layout);
        Bounds safe = new Bounds(INSET_LEFT, INSET_TOP, PHONE_WIDTH - INSET_RIGHT, PHONE_HEIGHT - INSET_BOTTOM);
        float top = Math.max(INSET_TOP, countersEnd(PHONE_WIDTH, PHONE_HEIGHT));
        touch.layOut(new Area(safe, safe, safe, PHONE_WIDTH / 2f, top, wantedUnit(PIXELS_PER_MM, PHONE_HEIGHT), PIXELS_PER_MM));
        return touch;
    }

    private static void press(Touch touch, int id, int index) {
        Place p = touch.places[index];
        touch.down(id, p.x, p.y, 0);
    }

    // Check on every screen that each button lies in the free part, is at least 7 mm wide and overlaps no other.
    // A finger on the middle of any control must hit that control.
    private static void screens() {
        for (Screen screen : SCREENS) {
            Touch touch = screen.touch();
            for (int i = 0; i < touch.places.length; i++) {
                Place p = touch.places[i];
                assert touch.hit(p.x, p.y) == i;
                assert p.x - p.radius >= screen.left() - .01 && p.x + p.radius <= screen.right() + .01;
                assert p.y - p.radius >= screen.top() - .01 && p.y + p.radius <= screen.bottom() + .01;
                assert 2 * p.radius >= 7 * screen.pixelsPerMm();
                for (int j = 0; j < i; j++) {
                    Place q = touch.places[j];
                    assert Math.hypot(p.x - q.x, p.y - q.y) >= p.radius + q.radius : "controls " + j + " and " + i + " on " + screen;
                }
            }
        }
        System.out.println("PASS " + SCREENS.size() / 2 + " screen sizes, both landscapes, insets and separate targets, those of "
                + "the stick and of looking too");
    }

    // Put a thumb down all over the left half. The circle that is drawn for the stick has to stay on the screen and off
    // every button, and the stick itself is where the thumb is.
    private static void stick() {
        for (Screen screen : SCREENS) {
            float step = 2 * screen.pixelsPerMm();
            float middle = screen.area().middle();
            for (float x = 1; x < middle; x += step) {
                for (float y = 1; y < screen.height; y += step) {
                    Touch touch = screen.touch();
                    if (touch.hit(x, y) != MOVE)
                        continue;
                    touch.down(0, x, y, 0);
                    Place stick = touch.places[MOVE];
                    assert stick.x == x && stick.y == y;
                    assert touch.circleX - stick.radius >= screen.left() - .01;
                    assert touch.circleY - stick.radius >= screen.top() - .01 && touch.circleY + stick.radius <= screen.bottom() + .01;
                    for (int i = 0; i < MOVE; i++) {
                        Place button = touch.places[i];
                        double apart = Math.hypot(button.x - touch.circleX, button.y - touch.circleY);
                        assert apart >= button.radius + stick.radius - .01 :
                                "control " + i + " and the stick's circle for a thumb at " + x + ", " + y + " on " + screen;
                    }
                }
            }
        }
        System.out.println("PASS the stick's circle covers no button, wherever the thumb comes down");
    }

    // Put a thumb down between two arrows and take it away. The stick's place and its circle have to be back where they
    // were. The hint "Drag to move" lies over that place, and a thumb that misses an arrow of a menu must not move it.
    private static void stickAtRest() {
        for (boolean canceled : new boolean[]{false, true}) {
            Touch touch = phone();
            Place stick = touch.places[MOVE], up = touch.places[UP], down = touch.places[DOWN];
            float x = stick.x, y = stick.y, circleX = touch.circleX, circleY = touch.circleY;
            touch.down(0, up.x, (up.y + down.y) / 2, 0);
            assert stick.owner == 0 && stick.y != y;
            if (canceled)
                touch.cancel();
            else
                touch.up(0, false);
            assert stick.x == x && stick.y == y && touch.circleX == circleX && touch.circleY == circleY;
        }
        System.out.println("PASS the stick's place is back where it rests when the thumb is gone");
    }

    // Returns whether a circle reaches into a box, given as its left, top, right and lower edges.
    private static boolean covers(float x, float y, float radius, float[] box) {
        double across = Math.max(0, Math.max(box[0] - x, x - box[2]));
        double down = Math.max(0, Math.max(box[1] - y, y - box[3]));
        return Math.hypot(across, down) < radius - .01;
    }

    // The normal and the wide picture between their bars, and either of them over the whole screen.
    private static final PictureChoice[] PICTURES = new PictureChoice[4];
    static {
        for (int i = 0; i < PICTURES.length; i++) {
            PICTURES[i] = new PictureChoice();
            PICTURES[i].wide = (i & 1) != 0;
            PICTURES[i].stretched = (i & 2) != 0;
        }
    }

    // The player has to read the counters in every picture that the settings offer: the normal and the wide one between
    // their bars, and either of them over the whole screen. The circle of a stick that is held high counts, too.
    private static void counters() {
        for (Screen screen : SCREENS) {
            Touch touch = screen.touch();
            touch.down(0, screen.area().middle() - 1, screen.highest(), 0);
            for (PictureChoice picture : PICTURES) {
                float[] place = picture.place(screen.width, screen.height);
                for (float[] box : PictureChoice.COUNTERS) {
                    float[] shown = {place[0] + box[0] * place[2], place[1] + box[1] * place[3],
                            place[0] + box[2] * place[2], place[1] + box[3] * place[3]};
                    for (int i = 0; i < touch.places.length; i++) {
                        Place p = touch.places[i];
                        boolean stick = i == MOVE;
                        assert !covers(stick ? touch.circleX : p.x, stick ? touch.circleY : p.y, p.radius, shown) :
                                "control " + i + " covers a counter of the picture, " + picture.words() + ", on " + screen;
                    }
                }
            }
        }
        System.out.println("PASS both counters free in the normal, the wide and the stretched picture on " + SCREENS.size() / 2
                + " screens");
    }

    // How far a button stays away from the middle of a screen, from side to side.
    private static float fromMiddle(Place button, int width) {
        return Math.abs(button.x - width / 2f) - button.radius;
    }

    // On a long phone the buttons lie beside the normal picture. A wider one reaches under them. The third in the middle of
    // the screen, where the player aims, stays free whichever picture is chosen.
    private static void pictures() {
        for (Place button : Arrays.copyOf(phone().places, MOVE))
            assert fromMiddle(button, PHONE_WIDTH) >= PHONE_HEIGHT * 4 / 3f / 2;
        for (Screen screen : SCREENS)
            for (Place button : Arrays.copyOf(screen.touch().places, MOVE))
                assert fromMiddle(button, screen.width) >= screen.width / 6f;
        System.out.println("PASS buttons beside the normal picture on a long phone, and none in the middle third of "
                + SCREENS.size() / 2 + " screens");
    }

    // The two stick clicks are in the button word. The eight buttons from A on have pressures.
    private static int[] onlyButton(int button) {
        int[] expected = neutral.clone();
        if (button < A)
            expected[BUTTONS] = 1 << button;
        else
            expected[A_PRESSURE + button - A] = 255;
        return expected;
    }

    private static void menus() {
        for (int i = 0; i < MOVE; i++) {
            Touch touch = phone();
            press(touch, FINGER_ID_COUNT - 1, i);
            int[] expected = onlyButton(i);
            assert Arrays.equals(touch.snapshot(0), expected);
            touch.up(FINGER_ID_COUNT - 1, false);
            assert Arrays.equals(touch.snapshot(EXPECTED_PRESS_MS - 1), expected);
            assert touch.needsSample(EXPECTED_PRESS_MS - 1);
            assert Arrays.equals(touch.snapshot(EXPECTED_PRESS_MS), neutral);
            assert !touch.needsSample(EXPECTED_PRESS_MS);
        }
        Touch touch = phone();
        press(touch, 3, LEFT);
        press(touch, 1, A);
        touch.up(1, false);
        assert touch.snapshot(500)[BUTTONS] == (1 << LEFT) && touch.snapshot(500)[A_PRESSURE] == 0;
        touch.up(3, false);
        assert Arrays.equals(touch.snapshot(501), neutral);
        System.out.println("PASS all 16 buttons, short menu taps and held direction with A");
    }

    private static Touch withTaps() {
        TouchLayout layout = new TouchLayout();
        layout.doubleTapLeft = Action.JUMP;
        layout.doubleTapRight = Action.MELEE;
        return phone(layout);
    }

    // As in Overlay, read the pad at both the arrival and release of the finger.
    private static int[] tap(Touch touch, float x, float y, long now) {
        touch.down(1, x, y, now);
        touch.snapshot(now);
        touch.up(1, false);
        return touch.snapshot(now + TAP_DURATION_MS);
    }

    // Read at both touches and lifts as Overlay does, and every 33 ms while the finger rests on its second touch.
    // Jump must reach the first snapshot on landing and be over by the lift 160 ms later.
    private static void doubleTapDelay(Screen screen) {
        TouchLayout layout = new TouchLayout();
        layout.doubleTapRight = Action.JUMP;
        Touch touch = screen.touch(layout);
        float x = screen.width() * .6f, y = screen.height() / 2f;
        assert touch.hit(x, y) == LOOK;
        assert tap(touch, x, y, 0)[A_PRESSURE] == 0;
        int land = 100, lift = land + 160, delay = -1;
        touch.down(1, x, y, land);
        for (int now = land; now < lift; now += 33) {
            if (now != land)
                touch.sample(.033f);
            if (touch.snapshot(now)[A_PRESSURE] != 0 && delay < 0)
                delay = now - land;
        }
        touch.up(1, false);
        int onLift = touch.snapshot(lift)[A_PRESSURE];
        if (onLift != 0 && delay < 0)
            delay = lift - land;
        System.out.println(screen.width() + " by " + screen.height() + ", double tap to first press " + delay + " ms");
        assert delay == 0 && onLift == 0;
    }

    private static void heldButtons() {
        for (int button = CROUCH; button <= FIRE; button++) {
            TouchLayout layout = new TouchLayout();
            layout.setTapToHold(button, true);
            Touch touch = phone(TouchLayout.read(layout.text()));
            Place p = touch.places[button];
            tap(touch, p.x, p.y, 0);
            assert Arrays.equals(touch.snapshot(500), onlyButton(button)) && p.lit() : button;
            assert Arrays.equals(tap(touch, p.x, p.y, 600), neutral) && !p.lit() : button;
        }
        System.out.println("PASS each of the ten buttons stays lit and pressed until the next tap");
    }

    private static void heldTriggers(Screen screen, boolean direct) {
        TouchLayout layout = TouchLayout.read("HOLD=GRENADE,FIRE " + (direct ? "DIRECT=1 " : "") + "TAPS=GRENADE,NOTHING");
        Touch touch = screen.touch(layout);
        for (int button : new int[]{GRENADE, FIRE}) {
            int pressure = button == FIRE ? RIGHT_TRIGGER : LEFT_TRIGGER;
            Place p = touch.places[button];
            for (int now : new int[]{0, 500}) {
                int expected = now == 0 ? 255 : 0;
                touch.down(0, p.x, p.y, now);
                assert touch.snapshot(now)[pressure] == expected;
                touch.move(0, p.x - 50, p.y);
                touch.sample(.033f);
                int[] state = touch.snapshot(now + 33);
                assert state[pressure] == expected;
                assert direct ? Float.intBitsToFloat(state[DRAG_RIGHT]) < 0 : state[RIGHT_X] < -STICK_DEAD_ZONE;
                touch.up(0, false);
                touch.sample(.033f);
                assert touch.snapshot(now + 400)[pressure] == expected;
                assert touch.needsSample(now + 400) == (expected != 0);
            }
            touch.cancel();
        }

        // The second landing toggles the left trigger and the same finger can steer.
        float x = screen.width() * .4f, y = screen.height() / 2f;
        tap(touch, x, y, 0);
        touch.down(1, x, y, 100);
        assert touch.snapshot(100)[LEFT_TRIGGER] == 255;
        touch.move(1, x + 50, y);
        assert touch.snapshot(150)[LEFT_X] > 0;
        touch.up(1, false);
        assert touch.snapshot(500)[LEFT_TRIGGER] == 255;
        tap(touch, x, y, 600);
        assert tap(touch, x, y, 700)[LEFT_TRIGGER] == 0;

        Place trigger = touch.places[GRENADE];
        tap(touch, trigger.x, trigger.y, 900);
        assert touch.snapshot(1000)[LEFT_TRIGGER] == 255;
        layout.toggle(GRENADE);
        assert touch.snapshot(1010)[LEFT_TRIGGER] == 0 && !trigger.latched;
        // A hidden button still gets an ordinary short press, never an invisible hold.
        tap(touch, x, y, 1100);
        assert tap(touch, x, y, 1200)[LEFT_TRIGGER] == 255;
        assert touch.snapshot(1300)[LEFT_TRIGGER] == 0;
        layout.toggle(GRENADE);
        tap(touch, trigger.x, trigger.y, 1400);
        assert touch.snapshot(1500)[LEFT_TRIGGER] == 255;
        layout.setTapToHold(GRENADE, false);
        assert touch.snapshot(1510)[LEFT_TRIGGER] == 0 && !trigger.latched;
        System.out.println("PASS Tap to hold on both triggers while aiming and steering on " + screen.width()
                + " by " + screen.height() + ", hiding or turning it off lets go");
    }

    private static void crouching() {
        TouchLayout layout = new TouchLayout();
        layout.doubleTapLeft = Action.CROUCH;
        Touch touch = phone(layout);
        int crouch = 1 << CROUCH;
        tap(touch, 900, 500, 0);
        final int secondDown = 100;
        assert tap(touch, 900, 500, secondDown)[BUTTONS] == crouch;
        assert touch.snapshot(secondDown + EXPECTED_PRESS_MS - 1)[BUTTONS] == crouch;
        assert touch.snapshot(secondDown + EXPECTED_PRESS_MS)[BUTTONS] == 0;

        layout.setTapToHold(CROUCH, true);
        Place button = touch.places[CROUCH];
        assert tap(touch, button.x, button.y, 300)[BUTTONS] == crouch;
        assert button.latched && button.owner < 0 && touch.snapshot(2000)[BUTTONS] == crouch;
        // Jump and Use do not release a held stick button.
        touch.down(0, touch.places[A].x, touch.places[A].y, 2020);
        touch.down(2, touch.places[X].x, touch.places[X].y, 2030);
        touch.sample(1f / READS_PER_SECOND);
        int[] state = touch.snapshot(2100);
        assert state[BUTTONS] == crouch && state[A_PRESSURE] == 255 && state[X_PRESSURE] == 255;
        touch.up(0, false);
        touch.up(2, false);
        assert tap(touch, button.x, button.y, 2200)[BUTTONS] == 0;
        assert !button.latched && !touch.needsSample(2300);

        tap(touch, 900, 500, 2400);
        assert tap(touch, 900, 500, 2500)[BUTTONS] == crouch;
        assert tap(touch, button.x, button.y, 3000)[BUTTONS] == 0;
        tap(touch, button.x, button.y, 3100);
        tap(touch, 900, 500, 3200);
        assert tap(touch, 900, 500, 3300)[BUTTONS] == 0;

        tap(touch, button.x, button.y, 3500);
        layout.setTapToHold(CROUCH, false);
        assert touch.snapshot(3550)[BUTTONS] == 0 && !button.latched;
        layout.setTapToHold(CROUCH, true);
        assert touch.snapshot(3600)[BUTTONS] == 0;
        touch.down(2, button.x, button.y, 3700);
        touch.up(2, true);
        assert touch.snapshot(3710)[BUTTONS] == 0;
        tap(touch, button.x, button.y, 3800);
        touch.cancel();
        assert touch.snapshot(3900)[BUTTONS] == 0 && !button.latched;
        System.out.println("PASS taps and double taps share Crouch, changing back to hold or canceling lets go");
    }

    // Both the Crouch button and a double tap must preserve full forward movement in every snapshot.
    // Several snapshots can arrive before the game reads the press and reduces movement once (devices_test.c).
    private static void runningCrouch() {
        TouchLayout layout = new TouchLayout();
        layout.setTapToHold(CROUCH, true);
        layout.doubleTapRight = Action.CROUCH;
        Touch touch = phone(layout);
        touch.down(0, 900, 500, 0);
        touch.move(0, 900, 0);
        Place button = touch.places[CROUCH];
        assert tap(touch, button.x, button.y, 10)[BUTTONS] == 1 << CROUCH;
        assert touch.snapshot(60)[LEFT_Y] == 32767 && touch.snapshot(200)[LEFT_Y] == 32767;
        assert tap(touch, button.x, button.y, 300)[BUTTONS] == 0;
        tap(touch, 1900, 500, 500);
        int[] state = tap(touch, 1900, 500, 600);
        assert state[BUTTONS] == 1 << CROUCH && state[LEFT_Y] == 32767 && state[TOUCH_FLAG] == 1;
        assert touch.snapshot(1000)[LEFT_Y] == 32767;
        System.out.println("PASS both ways to tap Crouch leave a full run for the game to sample");
    }

    private static void doubleTaps() {
        Touch usual = phone();
        assert Arrays.equals(tap(usual, 900, 500, 0), neutral);
        assert Arrays.equals(tap(usual, 900, 500, 100), neutral);
        Touch touch = withTaps();
        assert Arrays.equals(tap(touch, 900, 500, 0), neutral);
        final int secondDown = 150, released = secondDown + TAP_DURATION_MS;
        touch.down(1, 920, 510, secondDown);
        assert touch.snapshot(secondDown)[A_PRESSURE] == 255;
        touch.up(1, false);
        assert touch.snapshot(released)[A_PRESSURE] == 255 && touch.needsSample(released);
        assert touch.snapshot(secondDown + EXPECTED_PRESS_MS - 1)[A_PRESSURE] == 255;
        assert Arrays.equals(touch.snapshot(secondDown + EXPECTED_PRESS_MS), neutral);
        assert !touch.needsSample(secondDown + EXPECTED_PRESS_MS);
        assert Arrays.equals(tap(touch, 920, 510, 250), neutral);   // A third tap cannot reuse the second.
        assert Arrays.equals(tap(touch, 1900, 500, 300), neutral);
        assert tap(touch, 1900, 500, 400)[B_PRESSURE] == 255;
        // A cutout shifts the sticks' dividing line, but the right half of the screen starts at its center.
        float right = PHONE_WIDTH / 2f + 5;
        assert touch.hit(right, 500) == MOVE;
        assert Arrays.equals(tap(touch, right, 500, 510), neutral);
        assert tap(touch, right, 500, 610)[B_PRESSURE] == 255;
        touch.cancel();

        // A button tap goes through at once and breaks a pair of free taps by the same finger.
        Place jump = touch.places[A];
        float beside = jump.x - jump.radius - 2;
        assert Arrays.equals(tap(touch, beside, jump.y, 800), neutral);
        touch.down(1, jump.x - jump.radius + 2, jump.y, 900);
        assert touch.snapshot(900)[A_PRESSURE] == 255;
        touch.up(1, false);
        assert touch.snapshot(940)[B_PRESSURE] == 0;
        assert Arrays.equals(tap(touch, beside, jump.y, 1000), neutral);
        System.out.println("PASS each half has its own double tap, held like a short press, and button taps go through at once");
    }

    private static void missedTaps() {
        Touch touch = withTaps();
        // A stroke that came back before the first sample still moved too far.
        touch.down(1, 900, 500, 0);
        touch.move(1, 910, 500);
        touch.move(1, 900, 500);
        touch.up(1, false);
        touch.snapshot(40);
        assert Arrays.equals(tap(touch, 900, 500, 100), neutral);
        touch.cancel();
        assert Arrays.equals(tap(touch, 900, 500, 0), neutral);
        assert Arrays.equals(tap(touch, 900, 500, 291), neutral);  // 251 ms after release
        assert Arrays.equals(tap(touch, 900, 500 + 6 * PIXELS_PER_MM, 400), neutral);
        touch.cancel();
        float middle = PHONE_WIDTH / 2f;
        assert Arrays.equals(tap(touch, middle - 1, 500, 500), neutral);
        assert Arrays.equals(tap(touch, middle + 1, 500, 600), neutral);
        touch.cancel();
        touch.down(1, middle + 1, 500, 700);
        touch.up(1, false);
        assert Arrays.equals(touch.snapshot(861), neutral);  // held too long
        assert Arrays.equals(tap(touch, middle + 1, 500, 1000), neutral);
        touch.down(1, 900, 500, 1100);
        touch.up(1, true);
        assert Arrays.equals(touch.snapshot(1120), neutral);
        assert Arrays.equals(tap(touch, 900, 500, 1200), neutral);
        touch.cancel();
        assert Arrays.equals(tap(touch, 900, 500, 1300), neutral);
        System.out.println("PASS taps too late, too far apart, across the middle, held too long or canceled give no press");
    }

    // Both thumbs tap twice. Read the releases in the opposite order on the second round.
    private static void twoHalves() {
        Touch touch = withTaps();
        for (int now : new int[]{0, 100}) {
            touch.down(31, 900, 500, now);
            assert touch.snapshot(now)[A_PRESSURE] == (now == 0 ? 0 : 255);
            touch.down(0, 1900, 500, now + 10);
            assert touch.snapshot(now + 10)[B_PRESSURE] == (now == 0 ? 0 : 255);
            touch.up(now == 0 ? 31 : 0, false);
            assert touch.snapshot(now + 40)[B_PRESSURE] == (now == 0 ? 0 : 255);
            touch.up(now == 0 ? 0 : 31, false);
            assert touch.snapshot(now + 50)[A_PRESSURE] == (now == 0 ? 0 : 255);
        }
        int[] state = touch.snapshot(151);
        assert state[A_PRESSURE] == 255 && state[B_PRESSURE] == 255;
        assert Arrays.equals(touch.snapshot(220), neutral);

        // The right finger is still on the movement side of the shifted stick boundary.
        touch.cancel();
        float right = PHONE_WIDTH / 2f + 5;
        press(touch, 0, MOVE);
        tap(touch, right, 500, 0);
        assert tap(touch, right, 500, 100)[B_PRESSURE] == 255;
        System.out.println("PASS both thumbs can double tap together, even where the sticks divide the screen differently");
    }

    private enum Overlap { NO_OVERLAP, FIRST_LIFTS_FIRST, SECOND_LIFTS_FIRST }

    private static void differentFingers() {
        Touch touch = withTaps();
        for (Overlap overlap : Overlap.values()) {
            touch.cancel();
            touch.down(0, 900, 500, 0);
            if (overlap == Overlap.NO_OVERLAP) {
                touch.up(0, false);
                touch.snapshot(40);
            }
            touch.down(1, 900, 500, 60);
            if (overlap == Overlap.FIRST_LIFTS_FIRST)
                touch.up(0, false);
            touch.up(1, false);
            assert Arrays.equals(touch.snapshot(100), neutral);
            if (overlap == Overlap.SECOND_LIFTS_FIRST)
                touch.up(0, false);
            if (overlap != Overlap.NO_OVERLAP)
                assert Arrays.equals(tap(touch, 900, 500, 150), neutral);
        }
        // A finger arriving after the press cannot take it back.
        touch.cancel();
        tap(touch, 900, 500, 200);
        touch.down(1, 900, 500, 250);
        assert touch.snapshot(250)[A_PRESSURE] == 255;
        touch.down(0, 920, 500, 260);
        touch.up(0, false);
        touch.up(1, false);
        assert touch.snapshot(290)[A_PRESSURE] == 255;
        System.out.println("PASS different finger IDs never form a pair and overlapping free fingers on one side cannot tap");
    }

    private static void steering() {
        Touch touch = withTaps();
        for (int control : new int[]{MOVE, LOOK, FIRE, GRENADE}) {
            Place p = touch.places[control];
            touch.down(0, p.x, p.y, 0);
            touch.move(0, p.x + 50, p.y);
            float x = control == MOVE ? 1900 : 900;
            tap(touch, x, 500, 100);
            int[] state = tap(touch, x, 500, 200);
            assert state[control == MOVE ? B_PRESSURE : A_PRESSURE] == 255;
            assert p.owner == 0;
            if (control == MOVE)
                assert state[LEFT_X] > 0;
            if (control == FIRE)
                assert state[RIGHT_TRIGGER] == 255;
            touch.cancel();
        }

        // The right thumb stays still while the trigger finger turns the view and is then canceled.
        tap(touch, 1900, 500, 0);
        Place fire = touch.places[FIRE];
        touch.down(0, fire.x, fire.y, 60);
        touch.down(1, 1900, 500, 100);
        touch.move(0, fire.x + 50, fire.y);
        touch.sample(1f / READS_PER_SECOND);
        assert touch.snapshot(120)[RIGHT_X] > STICK_DEAD_ZONE;
        touch.up(0, true);
        touch.up(1, false);
        assert touch.snapshot(140)[B_PRESSURE] == 255;
        touch.cancel();

        // Neither a stroke that came back nor a tiny one that turned the view can start a pair.
        int now = 0;
        for (int pixels : new int[]{10, 2, 0}) {
            touch.down(1, 1900, 500, now);
            if (pixels != 0) {
                // Even a two-pixel stroke counts if it has already turned the view.
                touch.move(1, 1900 + pixels, 500);
                touch.sample(1f / READS_PER_SECOND);
                assert touch.snapshot(now + 20)[RIGHT_X] > STICK_DEAD_ZONE;
                touch.move(1, 1900, 500);
                touch.sample(1f / READS_PER_SECOND);
            }
            touch.up(1, false);
            assert touch.snapshot(now + TAP_DURATION_MS)[B_PRESSURE] == 0;
            now += 100;
        }
        // The last touch was still. Its partner can turn the view and stay down past the tap limit.
        touch.down(1, 1900, 500, now);
        assert touch.snapshot(now)[B_PRESSURE] == 255;
        touch.move(1, 1950, 500);
        touch.sample(.033f);
        assert touch.snapshot(now + 33)[RIGHT_X] > STICK_DEAD_ZONE;
        touch.up(1, false);
        assert touch.snapshot(now + 300)[B_PRESSURE] == 0;
        System.out.println("PASS a stroke cannot start a pair, but the second touch can turn the view");
    }

    private static void fingers() {
        Touch touch = phone();
        // Finger 21 moves, finger 0 looks, finger 7 holds X and finger 8 fires.
        // Android cancels finger 8, so Fire lets go at once, without the minimum time of a tap.
        touch.down(21, 600, 900, 0);
        touch.down(0, 1900, 900, 0);
        press(touch, 7, X);
        press(touch, 8, FIRE);
        touch.up(8, true);
        assert touch.snapshot(10)[X_PRESSURE] == 255 && touch.snapshot(10)[RIGHT_TRIGGER] == 0;
        assert touch.places[MOVE].owner == 21 && touch.places[LOOK].owner == 0;
        touch.move(21, 600, 600);
        // A finger that slides from X onto A still holds X.
        touch.move(7, touch.places[A].x, touch.places[A].y);
        touch.move(0, 1920, 895);
        touch.sample(1f / READS_PER_SECOND);
        int[] state = touch.snapshot(100);
        assert state[LEFT_Y] == 32767 && state[RIGHT_X] > STICK_DEAD_ZONE && state[RIGHT_Y] > STICK_DEAD_ZONE;
        assert state[X_PRESSURE] == 255 && state[A_PRESSURE] == 0;
        touch.up(7, false);
        touch.sample(1f / READS_PER_SECOND);
        state = touch.snapshot(101);
        assert state[X_PRESSURE] == 0 && state[RIGHT_X] == 0 && state[RIGHT_Y] == 0;
        touch.move(21, 2000, 900);
        state = touch.snapshot(102);
        assert state[LEFT_X] == 32767 && state[LEFT_Y] == 0;
        // missing() takes the fingers that are on the screen, one bit for each. Fingers 21 and 0 are still down.
        assert !touch.missing((1 << 21) | 1);
        assert touch.missing(1);
        touch.cancel();

        for (int i = 0; i < touch.places.length; i++)
            press(touch, i, i);
        // Every control has an owner. Extra fingers must leave FIRE
        // pressed without contributing to the drag.
        for (int id = touch.places.length; id < FINGER_ID_COUNT; id++) {
            press(touch, id, FIRE);
            touch.move(id, 500, 800);
            touch.up(id, false);
        }
        touch.sample(1f / READS_PER_SECOND);
        state = touch.snapshot(100);
        assert state[BUTTONS] == 255 && state[RIGHT_TRIGGER] == 255 && state[RIGHT_X] == 0;
        touch.move(FIRE, 500, 800);
        touch.move(MOVE, 50, 800);
        touch.sample(1f / READS_PER_SECOND);
        state = touch.snapshot(101);
        assert state[RIGHT_X] == -32768 && state[LEFT_X] == -32768;
        touch.move(LOOK, 300, 200);
        touch.cancel();
        touch.move(FIRE, 500, 900);
        assert !touch.needsSample(0) && Arrays.equals(touch.snapshot(0), neutral);
        System.out.println("PASS two thumbs and X, slide, lost finger, excess fingers and cancel");
    }

    // Check that a controller takes over from touch in the middle of a drag, and that touch comes back when it leaves.
    // The second player's controller keeps its slot meanwhile.
    private static void handoff() {
        Touch touch = phone();
        Slots slots = new Slots(touch::cancel, () -> 0);
        assert slots.touch();
        for (int trigger : new int[]{GRENADE, FIRE}) {
            press(touch, 5, trigger);
            Place p = touch.places[trigger];
            touch.move(5, p.x - 10, p.y + 20);
            touch.sample(1f / READS_PER_SECOND);
            int[] state = touch.snapshot(1);
            int pressure = trigger == FIRE ? RIGHT_TRIGGER : LEFT_TRIGGER;
            assert state[pressure] == 255 && state[RIGHT_X] < -STICK_DEAD_ZONE && state[RIGHT_Y] < -STICK_DEAD_ZONE;
            assert slots.connect(9, "one") == 0 && !slots.touch();
            assert !touch.needsSample(1) && Arrays.equals(touch.snapshot(1), neutral);
            assert slots.connect(10, "two") == 1;
            slots.remove(9);
            assert slots.touch() && slots.find(10) == 1;
            touch.move(5, 100, 200);
            assert !touch.needsSample(2);
        }
        slots.remove(10);
        assert slots.connect(42, "two") == 1 && slots.touch();
        assert slots.connect(43, "one") == 0 && !slots.touch();
        System.out.println("PASS aim on either trigger, handoff mid-drag and player two stays put");
    }

    // Return the turn in degrees for a drag at speed mm/s, sampled at hz.
    // Feed 240 positions/s and lift before the last sample. Apply the game's
    // dead zone and the 160 degrees/s base rate for sensitivity 5.
    private static double yaw(int hz, int frames, float speed) {
        Touch touch = phone();
        final float x = 1850, y = 800;      // a free place in the right half of the phone
        touch.down(2, x, y, 0);
        double degrees = 0;
        int step = 240 / hz;
        for (int frame = 1; frame <= frames; frame++) {
            for (int j = 1; j <= step; j++) {
                float distance = speed * ((frame - 1) * step + j) / 240;
                touch.move(2, x + distance * PIXELS_PER_MM, y);
            }
            if (frame == frames)
                touch.up(2, false);
            touch.sample(1f / hz);
            int raw = touch.snapshot(1000)[RIGHT_X];
            assert raw > STICK_DEAD_ZONE;
            degrees += 160.0 * (raw - STICK_DEAD_ZONE) / (32767 - STICK_DEAD_ZONE) / hz;
        }
        touch.sample(1f / hz);
        assert Arrays.equals(touch.snapshot(1001), neutral) && !touch.needsSample(1001);
        return degrees;
    }

    // A thumb that looks around on a screen at one of the player's camera speeds. It moves up and to the right by the same
    // way, or back.
    private static final class Thumb {
        final Touch touch;
        final int id = 4;
        private final float pixelsPerMm;
        private float x, y;

        // The thumb comes down on a control: LOOK, FIRE or GRENADE.
        Thumb(Screen screen, float speed, int control) {
            touch = new Touch(speed, new TouchLayout());
            pixelsPerMm = screen.pixelsPerMm();
            touch.layOut(screen.area());
            down(control);
        }

        void down(int control) {
            x = touch.places[control].x;
            y = touch.places[control].y;
            touch.down(id, x, y, 0);
        }

        // Move the thumb by mm millimeters along each axis and return the next stick reading.
        // The reading runs from -1 to 1 after the game's dead zone comes off.
        double drag(float mm) {
            x += mm * pixelsPerMm;
            y -= mm * pixelsPerMm;
            touch.move(id, x, y);
            return read();
        }

        // Returns how far the stick is pushed once the game has taken its dead zone off, -1 to 1, the same on both axes.
        double read() {
            touch.sample(1f / READS_PER_SECOND);
            int[] state = touch.snapshot(1000);
            int raw = state[RIGHT_X];
            assert raw == state[RIGHT_Y] && (raw == 0 || Math.abs(raw) >= STICK_DEAD_ZONE);
            return raw == 0 ? 0 : (raw - Math.copySign(STICK_DEAD_ZONE, raw)) / ((raw < 0 ? 32768 : 32767) - STICK_DEAD_ZONE);
        }

        // Reads the stick until it comes to rest and returns how long it was pushed, in seconds of the full stick. A push to
        // the left and down counts below zero.
        double secondsLeftToTurn() {
            double seconds = 0;
            for (double push = read(); push != 0; push = read())
                seconds += push / READS_PER_SECOND;
            return seconds;
        }
    }

    // The same drag in millimeters pushes the stick as far on every screen, also on one of 1600 by 720 dots. The drag that is
    // needed is divided by the player's camera speed: half of it at 2.0, twice as much at 0.5. That holds with the thumb on
    // Look, on Fire or on Grenade.
    private static void cameraSpeeds() {
        final float mm = .8f, push = mm * READS_PER_SECOND / FULL_STICK_MM_PER_SECOND;
        // A drag in one read that asks for a little more than the whole stick.
        final float beyondFullStick = 1.01f * FULL_STICK_MM_PER_SECOND / READS_PER_SECOND;
        List<Screen> screens = new ArrayList<>(SCREENS);
        screens.add(new Screen(1600, 720, 270, false));
        for (Screen screen : screens)
            for (int control : new int[]{LOOK, FIRE, GRENADE})
                for (int tenths : TouchChoice.SPEEDS) {
                    float speed = tenths / 10f;
                    assert Math.abs(new Thumb(screen, speed, control).drag(mm / speed) - push) < .0001;
                    assert new Thumb(screen, speed, control).drag(-beyondFullStick / speed) == -1;
                }
        System.out.printf("PASS the same drag on %d screens, and %d camera speeds on Look, Fire and Grenade%n",
                screens.size(), TouchChoice.SPEEDS.length);
    }

    // Flicks the thumb 24 mm along each axis in four reads, and it is gone. Returns the thumb after the last of them.
    // At the slowest speeds so short a drag does not take the whole stick.
    private static Thumb flick(float speed) {
        Thumb thumb = new Thumb(SCREENS.get(0), speed, LOOK);
        boolean wholeStick = FLICK_MM_PER_READ * READS_PER_SECOND * speed >= FULL_STICK_MM_PER_SECOND;
        for (int i = 0; i < FLICK_READS; i++)
            assert (thumb.drag(FLICK_MM_PER_READ) == 1) == wholeStick : "camera speed " + speed;
        thumb.touch.up(thumb.id, false);
        return thumb;
    }

    // Returns how long the view should keep turning after a drag of so many millimeters in so many reads, in seconds of the
    // full stick: what the drag asked for less the time of its reads, and no more than the flick's limit at this speed.
    private static double expectedRest(float mm, int reads, float speed) {
        double asked = mm * speed / FULL_STICK_MM_PER_SECOND, had = (double)reads / READS_PER_SECOND;
        return Math.max(0, Math.min(asked - had, FLICK_SECONDS_PER_STEP * (speed - 1)));
    }

    // The game turns no faster than with the full stick. Above the usual speed a flick has the rest of its turn after the
    // finger is gone, up to a fifth of a second for each step of 1.0. At the usual speed and below the view stops at once.
    private static void flicks() {
        for (int tenths : TouchChoice.SPEEDS) {
            float speed = tenths / 10f;
            double rest = expectedRest(FLICK_READS * FLICK_MM_PER_READ, FLICK_READS, speed);
            Thumb thumb = flick(speed);
            assert Math.abs(thumb.secondsLeftToTurn() - rest) < .001 : "camera speed " + speed;
            assert !thumb.touch.needsSample(1000);
        }
        // At camera speed 5, allow about 0.85 seconds of full stick for a half turn at sensitivity 3.
        // The game starts at 120 degrees per second and speeds up while the stick stays over.
        assert (double)FLICK_READS / READS_PER_SECOND + flick(5).secondsLeftToTurn() > .85;

        // The view stops with a thumb that stays on the screen, and with one that comes down again.
        Thumb held = new Thumb(SCREENS.get(0), 6, LOOK);
        assert held.drag(6) == 1 && held.drag(6) == 1 && held.drag(0) == 0;
        held.touch.up(held.id, false);
        assert held.read() == 0;
        for (int control : new int[]{LOOK, FIRE, GRENADE}) {
            Thumb thumb = flick(6);
            assert thumb.read() == 1;
            thumb.down(control);
            assert thumb.read() == 0;
        }
        // The tap can begin and end between two reads. Only a control that aims stops the turn.
        for (int control : new int[]{A, LOOK, FIRE, GRENADE}) {
            Thumb thumb = flick(2);
            assert thumb.read() == 1;
            thumb.down(control);
            thumb.touch.up(thumb.id, false);
            assert thumb.read() == (control == A ? 1 : 0) : control;
        }
        // A drag that keeps the stick all the way over adds to the turn.
        Thumb continued = flick(2);
        continued.down(LOOK);
        assert continued.drag(1.5f) == 1;
        continued.touch.up(continued.id, false);
        assert continued.read() == 1;
        // A palm that Android takes back is no flick, and neither is a pause.
        Thumb palm = new Thumb(SCREENS.get(0), 6, LOOK);
        assert palm.drag(6) == 1;
        palm.touch.up(palm.id, true);
        assert palm.read() == 0;
        Thumb paused = flick(6);
        paused.touch.cancel();
        assert !paused.touch.needsSample(1000) && paused.read() == 0;
        // Nothing of the flick before the pause is added to the next one.
        paused = flick(6);
        paused.touch.cancel();
        paused.down(LOOK);
        assert paused.drag(3) == 1;
        paused.touch.up(paused.id, false);
        assert Math.abs(paused.secondsLeftToTurn() - expectedRest(3, 1, 6)) < .001;
        System.out.println("PASS above the usual camera speed the view keeps turning after a flick, and a finger that stays or comes down stops it");
    }

    // A finger that holds Fire trembles a little. It neither ends the thumb's flick nor makes one of a shorter drag by being
    // lifted. Its own drag beyond full deflection the other way turns the view back at once.
    private static void flicksWhileFiring() {
        // Fire lands just before the flick starts, in the same sample as the lift.
        Thumb lifting = new Thumb(SCREENS.get(0), 6, LOOK);
        assert lifting.drag(6) == 1;
        press(lifting.touch, 9, FIRE);
        lifting.touch.up(lifting.id, false);
        assert lifting.read() == 1;

        Thumb thumb = new Thumb(SCREENS.get(0), 6, LOOK);
        press(thumb.touch, 9, FIRE);
        Place fire = thumb.touch.places[FIRE];
        assert thumb.drag(6) == 1 && thumb.drag(6) == 1;
        thumb.touch.up(thumb.id, false);
        for (int i = 0; i < 5; i++) {
            float tremble = i % 2 == 0 ? .5f : -.5f;
            thumb.touch.move(9, fire.lastX + tremble, fire.lastY - tremble);
            assert thumb.read() == 1;
        }
        thumb.touch.move(9, fire.lastX - 100, fire.lastY + 100);
        assert thumb.read() == -1;
        // That drag leaves a rest of its own, which runs out in the next line and ends the flick. After it the view stops
        // with the finger on Fire.
        assert thumb.secondsLeftToTurn() < 0;
        thumb.touch.move(9, fire.lastX + 100, fire.lastY - 100);
        assert thumb.read() == 1 && thumb.read() == 0;

        Thumb steady = new Thumb(SCREENS.get(0), 6, LOOK);
        press(steady.touch, 9, FIRE);
        assert steady.drag(6) == 1;
        steady.touch.up(9, false);
        assert steady.drag(0) == 0;

        // The same with a finger on each trigger: the one on Fire turns the view, and the other one lifts.
        Thumb firing = new Thumb(SCREENS.get(0), 6, FIRE);
        press(firing.touch, 9, GRENADE);
        assert firing.drag(6) == 1;
        firing.touch.up(9, false);
        assert firing.drag(0) == 0;
        System.out.println("PASS a flick beside a finger that holds Fire");
    }

    // Play a shortest path to each state. Each finger has its own button, deadline and hold.
    // A step takes one sample (33 ms), so both halves of the minimum press can see a weapon change.
    private enum Step { FIRE_DOWN, FIRE_UP, LEFT_DOWN, LEFT_UP, PICK_UP, DROP, MENU, PLAY, CANCEL, WAIT }
    private record State(boolean playing, boolean two, int fingers, int pushes, int holds, int fireTime, int leftTime) {}

    // Compare the pad with independent finger and timer counts after each step, including while no finger moves.
    private static State replay(List<Step> path, boolean enabled, int toggle) {
        TouchLayout layout = new TouchLayout();
        layout.fireBoth = enabled;
        layout.setTapToHold(FIRE, (toggle & 1) != 0);
        layout.setTapToHold(GRENADE, (toggle & 2) != 0);
        Touch touch = new Touch(1, layout);
        Area area = SCREENS.get(0).area();
        touch.layOut(area);
        boolean playing = true, two = false;
        int fingers = 0, pushes = 0, holds = 0, now = 0;
        int[] until = new int[2];
        for (Step step : path) {
            now += 33;
            switch (step) {
                case FIRE_DOWN, LEFT_DOWN, FIRE_UP, LEFT_UP -> {
                    int id = step == Step.FIRE_DOWN || step == Step.FIRE_UP ? 0 : 1;
                    int bit = 1 << id;
                    boolean down = step == Step.FIRE_DOWN || step == Step.LEFT_DOWN;
                    if (down == ((fingers & bit) != 0))
                        return null;
                    fingers ^= bit;
                    if (down) {
                        Place p = touch.places[id == 0 ? FIRE : GRENADE];
                        touch.down(id, p.x, p.y, now);
                        if (playing && (toggle & bit) != 0) {
                            holds ^= bit;
                            until[id] = 0;
                        } else {
                            pushes |= bit;
                            until[id] = now + 66;
                        }
                    } else {
                        pushes &= ~bit;
                        touch.up(id, false);
                    }
                }
                case PICK_UP -> two = true;
                case DROP -> two = false;
                case MENU -> { playing = false; holds = 0; }
                case PLAY -> playing = true;
                case CANCEL -> { touch.cancel(); fingers = pushes = holds = until[0] = until[1] = 0; }
                case WAIT -> {}
            }
            boolean look = playing, armed = playing && two;
            area.mayLook = () -> look;
            area.twoWeapons = () -> armed;
            touch.sample(.033f);
            int[] pad = touch.snapshot(now);
            int pressed = holds | pushes;
            boolean fire = (pressed & 1) != 0 || now < until[0];
            // Never send a fake Grenade, even for one sample. The game pairs Fire using the touch flag.
            boolean left = (pressed & 2) != 0 || now < until[1];
            assert pad[TOUCH_FLAG] == (enabled ? 2 : 1) : path;
            assert touch.places[GRENADE].lit() == ((pressed & 2) != 0 || enabled && armed && (pressed & 1) != 0) : path;
            assert pad[RIGHT_TRIGGER] == (fire ? 255 : 0) && pad[LEFT_TRIGGER] == (left ? 255 : 0)
                    : path + " enabled=" + enabled + " toggle=" + toggle + " got " + Arrays.toString(pad);
        }
        return new State(playing, two, fingers, pushes, holds, Math.max(0, until[0] - now), Math.max(0, until[1] - now));
    }

    // Breadth first, with every combination of the three settings. Report the shortest failing order.
    private static void triggerOrders() {
        int states = 0;
        for (boolean enabled : new boolean[]{false, true})
            for (int toggle = 0; toggle < 4; toggle++) {
                var seen = new java.util.HashSet<State>();
                var queue = new java.util.ArrayDeque<List<Step>>();
                queue.add(List.of());
                while (!queue.isEmpty()) {
                    List<Step> path = queue.remove();
                    State state = replay(path, enabled, toggle);
                    if (state == null || !seen.add(state) || path.size() == 8)
                        continue;
                    for (Step step : Step.values()) {
                        List<Step> next = new ArrayList<>(path);
                        next.add(step);
                        queue.add(next);
                    }
                }
                states += seen.size();
            }
        System.out.println("PASS Fire and Grenade in every order through eight steps, " + states + " states");
    }

    // Check the push against the combined speed, then measure the rest of the flick in full-stick seconds.
    private static void verticalDrags() {
        Screen screen = SCREENS.get(0);
        for (int tenths : new int[]{5, 10, 20, 40}) {
            Touch touch = new Touch(2, TouchLayout.read(tenths == 10 ? "" : "VERTICAL=" + tenths));
            touch.layOut(screen.area());
            press(touch, 0, LOOK);
            Place p = touch.places[LOOK];
            float speed = 2 * tenths / 10f;
            Thumb reference = new Thumb(screen, speed, LOOK);
            for (int i = 0; i <= FLICK_READS; i++) {
                float mm = i == 0 ? .1f : FLICK_MM_PER_READ;
                touch.move(0, p.x, p.lastY - mm * screen.pixelsPerMm());
                touch.sample(1f / READS_PER_SECOND);
                reference.drag(mm);
                int[] state = touch.snapshot(0);
                assert state[RIGHT_X] == 0 && state[RIGHT_Y] == reference.touch.snapshot(0)[RIGHT_Y] : tenths;
            }
            touch.up(0, false);
            double rest = 0;
            for (int i = 0; i < 60; i++) {
                touch.sample(1f / READS_PER_SECOND);
                int raw = touch.snapshot(0)[RIGHT_Y];
                if (raw != 0)
                    rest += (raw - STICK_DEAD_ZONE) / (double)(32767 - STICK_DEAD_ZONE) / READS_PER_SECOND;
            }
            assert Math.abs(rest - expectedRest(FLICK_READS * FLICK_MM_PER_READ, FLICK_READS, speed)) < .001;
        }
        System.out.println("PASS vertical speed and the rest of a flick at 0.5, 1, 2 and 4");
    }

    private static void directDrag(Screen screen, int control, int hz, float speed, int vertical) {
        TouchLayout layout = new TouchLayout();
        layout.direct = layout.fireBoth = true;
        layout.vertical = vertical;
        Touch touch = new Touch(speed, layout);
        touch.layOut(screen.area());
        press(touch, 0, control);
        Place p = touch.places[control];
        double right = 0, down = 0;
        int frames = hz / 10;
        for (int i = 1; i <= frames; i++) {
            float pixels = 20 * screen.pixelsPerMm() * i / frames;
            touch.move(0, p.x + pixels, p.y - pixels);
            if (i == frames)
                touch.up(0, false);
            touch.sample(1f / hz);
            int[] state = touch.snapshot(100);
            assert state[RIGHT_X] == 0 && state[RIGHT_Y] == 0 && state[TOUCH_FLAG] == 2;
            right += Float.intBitsToFloat(state[DRAG_RIGHT]);
            down += Float.intBitsToFloat(state[DRAG_DOWN]);
            state = touch.snapshot(101);
            assert state[DRAG_RIGHT] == 0 && state[DRAG_DOWN] == 0;
        }
        assert Math.abs(Math.toDegrees(right) - 30 * speed) < .0001;
        assert Math.abs(Math.toDegrees(down) + 30 * speed * vertical / 10) < .0001;
        assert !touch.needsSample(500);
    }

    private static void directDrags() {
        for (Screen screen : SCREENS)
            for (int control : new int[]{LOOK, FIRE, GRENADE})
                for (int hz : new int[]{30, 60, 120}) {
                    directDrag(screen, control, hz, 1, 10);
                    directDrag(screen, control, hz, 2, 5);
                    directDrag(screen, control, hz, 1.5f, 20);
                }
        Touch touch = phone(TouchLayout.read("DIRECT=1 TAPS=NOTHING,MELEE"));
        tap(touch, 1900, 500, 0);
        touch.down(1, 1900, 500, 100);
        touch.move(1, 2000, 500);
        int[] state = touch.snapshot(100);
        assert state[B_PRESSURE] == 255 && Float.intBitsToFloat(state[DRAG_RIGHT]) > 0;
        System.out.println("PASS direct drags turn by distance at 30, 60 and 120 Hz on Look, Fire and Grenade");
    }

    // Finger positions, pauses, a reversal and a flick. Include every word of every stick-mode snapshot.
    private static void usualDrags() {
        int samples = 1;
        for (int speed : TouchChoice.SPEEDS)
            for (int hz : new int[]{30, 60, 120}) {
                Touch touch = new Touch(speed / 10f, new TouchLayout());
                touch.layOut(SCREENS.get(0).area());
                press(touch, 0, LOOK);
                Place p = touch.places[LOOK];
                for (int frame = 0; frame <= hz + 8; frame++) {
                    if (frame < 7)
                        touch.move(0, p.x + frame * frame * 5, p.y + (frame < 3 ? frame : 6 - frame) * 17);
                    if (frame == 6)
                        touch.up(0, false);
                    touch.sample(1f / hz);
                    samples = 31 * samples + Arrays.hashCode(touch.snapshot(1000));
                }
            }
        assert samples == -1690806198 : samples;
    }

    static void run() {
        usualDrags();
        verticalDrags();
        directDrags();
        triggerOrders();
        screens();
        stick();
        stickAtRest();
        counters();
        pictures();
        menus();
        heldButtons();
        for (Screen screen : new Screen[]{new Screen(2340, 1080, 400, false), new Screen(1080, 2340, 400, false)}) {
            doubleTapDelay(screen);
            heldTriggers(screen, false);
            heldTriggers(screen, true);
        }
        crouching();
        runningCrouch();
        doubleTaps();
        missedTaps();
        twoHalves();
        differentFingers();
        steering();
        fingers();
        handoff();
        // Here 80 mm/s gives the full base rate of 160 degrees/s. Half a second at 40, 2 and 120 mm/s gives
        // 40, 2 and 80 degrees.
        for (int hz : new int[]{30, 60}) {
            double turn = yaw(hz, hz / 2, 40);
            assert Math.abs(turn - 40) < .01;
            assert Math.abs(yaw(hz, hz, 40) - 2 * turn) < .01;
            assert Math.abs(yaw(hz, hz / 2, 2) - 2) < .01;
            assert Math.abs(yaw(hz, hz / 2, 120) - 80) < .01;
            System.out.printf("PASS %d Hz, 20 mm in 0.5 s gives %.3f base degrees, slow drag, cap and stop%n",
                    hz, turn);
        }
        cameraSpeeds();
        flicks();
        flicksWhileFiring();
    }
}
