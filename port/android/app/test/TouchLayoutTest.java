// Change the layout of the touch controls and press them, without an Android display.
// Start at run for the order of the tests. The screens are those of TouchTest.
package io.github.kirklandsig.halo2port;

import java.util.Arrays;
import java.util.Random;

import static io.github.kirklandsig.halo2port.Test.*;
import static io.github.kirklandsig.halo2port.Touch.*;
import static io.github.kirklandsig.halo2port.TouchLayout.*;

final class TouchLayoutTest {
    // A phone of 2408 by 1080 dots with its camera on the left.
    private static final TouchTest.Screen PHONE = new TouchTest.Screen(2408, 1080, 400, false);
    private static final int CENTER_X = 0, CENTER_Y = 1, RADIUS = 2;
    // Where every control lies there without a change of the player's, by its number: its middle and its radius, in pixels.
    private static final float[][] USUAL = {
        {299.2f, 376.9f, 70.9f}, {299.2f, 597.3f, 70.9f}, {196.9f, 487.1f, 70.9f}, {401.6f, 487.1f, 70.9f},
        {2274.1f, 253.2f, 70.9f}, {204.7f, 250.9f, 70.9f}, {204.7f, 922.5f, 78.7f}, {2126.1f, 328.8f, 78.7f},
        {2132.4f, 922.5f, 78.7f}, {2266.3f, 812.3f, 78.7f}, {1998.6f, 812.3f, 78.7f}, {2132.4f, 702, 78.7f},
        {1982.8f, 253.2f, 70.9f}, {393.7f, 250.9f, 70.9f}, {2014.3f, 497.3f, 94.5f}, {2234.8f, 497.3f, 110.2f},
        {488.2f, 717.8f, 141.7f}, {1730.8f, 717.8f, 141.7f}
    };
    private static final int BUTTONS_AND_STICK = MOVE + 1;

    // The layout as the next start of the game finds it.
    private static TouchLayout saved(TouchLayout layout) {
        String text = layout.text();
        assert layout.usual() == text.isEmpty() : text;
        TouchLayout read = TouchLayout.read(text);
        assert read.text().equals(text) && read.usual() == layout.usual() : text;
        return read;
    }

    private static void assertUsual(TouchLayout layout) {
        assert layout.usual() && layout.text().isEmpty() && layout.words().isEmpty();
        Place[] places = PHONE.touch(layout).places;
        for (int i = 0; i < places.length; i++) {
            float[] place = {places[i].x, places[i].y, places[i].radius};
            for (int j = 0; j < place.length; j++)
                assert Math.abs(place[j] - USUAL[i][j]) < .06 : "control " + i + " is at " + Arrays.toString(place);
        }
    }

    // Return whether a finger at this point presses the button, as the game sees it.
    private static boolean presses(Touch touch, int button, float x, float y) {
        touch.down(3, x, y, 0);
        int[] state = touch.snapshot(0);
        boolean pressed = button < A ? (state[BUTTONS] & 1 << button) != 0 : state[A_PRESSURE + button - A] != 0;
        touch.cancel();
        return pressed;
    }

    // Move each button in turn to the free middle of the screen. It is pressed there and no more where it was.
    private static void moved() {
        float x = PHONE.area().middle(), y = PHONE.height() / 2f;
        for (int i = 0; i < MOVE; i++) {
            TouchLayout layout = new TouchLayout();
            layout.moveTo(i, x, y, PHONE.area());
            Touch touch = PHONE.touch(saved(layout));
            assert Math.abs(touch.places[i].x - x) < 1 && Math.abs(touch.places[i].y - y) < 1;
            assert presses(touch, i, x, y) && !presses(touch, i, USUAL[i][CENTER_X], USUAL[i][CENTER_Y]) : i;
            for (int j = 0; j < touch.places.length; j++)
                assert j == i || Math.hypot(touch.places[j].x - USUAL[j][CENTER_X],
                        touch.places[j].y - USUAL[j][CENTER_Y]) < .1;
        }
        System.out.println("PASS each of the 16 buttons is pressed where the player put it and no more where it was");
    }

    // Check that Reload keeps its position when either old format is converted and that Jump and Melee
    // follow the visible edges after a half turn. On this 2340 by 1080 screen the camera takes 105 pixels
    // at one end and the Back gesture 30 at the other. SCREEN used the wider margins of the usual layout.
    private static void screenEdges() {
        Area phone = new Area(new Bounds(105, 60, 2280, 1020), new Bounds(105, 15, 2325, 1065),
                new Bounds(105, 15, 2310, 1050), 1170, 180, 15, 15);
        Area turned = new Area(new Bounds(60, 60, 2235, 1020), new Bounds(15, 15, 2235, 1065),
                new Bounds(30, 15, 2235, 1050), 1170, 180, 15, 15);
        String old = "SCREEN=1450,640 X=100,-300,-300";
        TouchLayout layout = TouchLayout.read(old);
        Spot reload = layout.spots(phone)[X];
        assert reload.x == 1830 && reload.y == 570 && layout.text().equals(old);
        assert layout.spots(turned)[X].x == 1785 && layout.spots(phone)[X].x == reload.x;

        // The next format measured from the gesture strips. Moving another button converts it in place.
        TouchLayout previous = TouchLayout.read("EDGES=1470,690 X=100,-300,-300");
        assert previous.spots(phone)[X].x == 1860 && previous.spots(phone)[X].y == 600;
        previous.moveTo(A, 0, 0, phone);
        Spot kept = saved(previous).spots(phone)[X];
        assert kept.x == 1860 && kept.y == 600;

        layout.moveTo(A, 0, 0, phone);
        layout.moveTo(B, 2340, 1080, phone);
        layout = saved(layout);
        Spot[] spots = layout.spots(phone);
        assert spots[X].x == reload.x && spots[X].y == reload.y;
        for (Area area : new Area[]{phone, turned, phone}) {
            Touch touch = new Touch(1, layout);
            touch.layOut(area);
            Place jump = touch.places[A], melee = touch.places[B];
            assert jump.x - jump.radius == area.screen.left && jump.y - jump.radius == area.screen.highest;
            assert melee.x + melee.radius == area.screen.right && melee.y + melee.radius == area.screen.bottom;
            assert jump.x < 210 && melee.x > 2130;   // both beyond a centered 1920 by 1080 picture
            assert presses(touch, A, jump.x, jump.y) && presses(touch, B, melee.x, melee.y);
        }
        System.out.println("PASS old places keep their margins and new ones reach both safe edges on a 2340 by 1080 screen");
    }

    private static void roundedCorners() {
        Bounds screen = new Bounds(0, 0, 2340, 1080, 135);
        Bounds drags = new Bounds(60, 60, 2280, 1020);
        Area area = new Area(drags, screen, drags, 1170, 180, 15, 15);
        TouchLayout layout = new TouchLayout();
        layout.moveTo(FIRE, screen.right, 540, area);
        Spot fire = saved(layout).spots(area)[FIRE];
        assert fire.x + fire.radius == screen.right;
        layout.moveTo(FIRE, screen.right, screen.highest, area);
        fire = saved(layout).spots(area)[FIRE];
        float centerX = screen.right - screen.cornerRadius, centerY = screen.highest + screen.cornerRadius;
        final double roundingAllowance = .01, maxGapPixels = 12;
        assert Math.hypot(fire.x - centerX, fire.y - centerY) + fire.radius <= screen.cornerRadius + roundingAllowance;
        assert screen.right - (fire.x + fire.radius) < maxGapPixels;
        System.out.println("PASS a rounded corner keeps a button visible without taking away the straight edge");
    }

    private static void hiddenButtons() {
        TouchLayout layout = new TouchLayout();
        for (int i = 0; i <= MOVE; i++)
            layout.toggle(i);
        layout = saved(layout);
        Spot[] page = layout.spots(PHONE.area());
        Touch play = PHONE.touch(layout);
        for (int i = 0; i < MOVE; i++) {
            Spot p = page[i];
            assert p.hidden == (i != START) && buttonAt(page, p.x, p.y, true) == i;
            assert presses(play, i, p.x, p.y) == (i == START);
            if (i != START)
                assert play.hit(p.x, p.y) == (p.x < PHONE.area().middle() ? MOVE : LOOK);
        }
        assert !page[MOVE].hidden;
        layout.toggle(FIRE);
        assert presses(PHONE.touch(saved(layout)), FIRE, page[FIRE].x, page[FIRE].y);
        layout.reset();
        assertUsual(saved(layout));
        for (String invalid : new String[]{"OFF=START", "OFF=STICK", "OFF=A,LOOK", "OFF=X,X", "OFF=OTHER"})
            assertUsual(TouchLayout.read("ALL=110 " + invalid));
        System.out.println("PASS only Start and the stick stay on, the page still finds every button and reset brings all back");
    }

    // The stick rests where the player put it, in the left half. A drag in the right half still looks around. The stick's
    // circle lies round the thumb once the arrows are out of the way. Until then it stays off the arrows.
    private static void stick() {
        Area area = PHONE.area();
        TouchLayout layout = new TouchLayout();
        layout.moveTo(MOVE, area.right, area.bottom, area);
        Place stick = PHONE.touch(saved(layout)).places[MOVE];
        assert stick.x + stick.radius <= area.middle() + 1 && stick.x + stick.radius >= area.middle() - 2;
        assert PHONE.touch(layout).hit(area.middle() + 5, PHONE.height() / 2f) == LOOK;

        float x = USUAL[RIGHT][CENTER_X], y = USUAL[RIGHT][CENTER_Y] + 100;       // just below the arrow RIGHT
        Touch near = PHONE.touch(layout);
        near.down(0, x, y, 0);
        assert near.places[MOVE].owner == 0 && Math.hypot(near.circleX - x, near.circleY - y) > 100;
        for (int arrow : new int[]{UP, DOWN, LEFT, RIGHT})
            layout.moveTo(arrow, area.middle(), 200 + 150 * arrow, area);
        Touch free = PHONE.touch(layout);
        free.down(0, x, y, 0);
        assert free.circleX == x && free.circleY == y;
        System.out.println("PASS the stick rests where the player put it, in the left half, and the right half looks around");
    }

    // A button of another size is pressed as far as it reaches, and no farther. A smaller one needs a finger closer to it.
    private static void resized() {
        float x = USUAL[CROUCH][CENTER_X], reach = USUAL[CROUCH][RADIUS];
        TouchLayout layout = new TouchLayout();
        layout.resize(CROUCH, 5, PHONE.area());
        assert layout.size(CROUCH) == 150;
        Touch large = PHONE.touch(saved(layout));
        Place crouch = large.places[CROUCH];
        assert Math.abs(crouch.radius - 1.5 * reach) < .1;
        assert presses(large, CROUCH, crouch.x + 1.4f * reach, crouch.y);
        assert !presses(large, CROUCH, crouch.x + 1.6f * reach, crouch.y);
        assert !presses(PHONE.touch(), CROUCH, x + 1.4f * reach, USUAL[CROUCH][CENTER_Y]);

        // Many steps down end where a finger still finds the button, and the first step up counts again.
        for (int i = 0; i < 20; i++)
            layout.resize(CROUCH, -1, PHONE.area());
        Place small = PHONE.touch(saved(layout)).places[CROUCH];
        assert small.radius < reach && Math.abs(2 * small.radius - 7 * PHONE.pixelsPerMm()) < 1;
        assert !presses(PHONE.touch(layout), CROUCH, small.x + .9f * reach, small.y);
        layout.resize(CROUCH, 1, PHONE.area());
        assert PHONE.touch(layout).places[CROUCH].radius > small.radius;
        System.out.println("PASS a larger or smaller button is pressed as far as it reaches, none gets too small for a finger");
    }

    // Check the default layout at startup and after the player taps "All as at first".
    private static void reset() {
        TouchLayout layout = new TouchLayout();
        assertUsual(layout);
        assertUsual(saved(layout));
        layout.resizeAll(2, PHONE.area());
        layout.resize(FIRE, 3, PHONE.area());
        layout.moveTo(START, 900, 100, PHONE.area());
        assert layout.text().startsWith("ALL=120 VISIBLE=") && layout.text().endsWith(" FIRE=130") : layout.text();
        assert layout.words().equals("touch buttons: all at 120 %, START moved, FIRE at 130 %") : layout.words();
        assert !saved(layout).usual();
        layout.reset();
        assertUsual(layout);
        System.out.println("PASS every control is where it always was without a change, and after All as at first");
    }

    // Check that every control fits in the free part of the screen and is large enough for a finger.
    // highest is the upper edge of that part: screen.top(), below the game's counters, for controls in their usual places, and
    // screen.highest() for those that the player has moved.
    // Check that a touch at the center of each button hits that button.
    private static void assertInReach(TouchLayout layout, TouchTest.Screen screen, float highest) {
        Touch touch = screen.touch(layout);
        String where = " of " + layout.text() + " on " + screen;
        for (int i = 0; i < touch.places.length; i++) {
            Place p = touch.places[i];
            String what = "control " + i + where;
            assert p.x - p.radius >= screen.left() - .01 && p.x + p.radius <= screen.right() + .01 : what;
            assert p.y - p.radius >= highest - .01 && p.y + p.radius <= screen.bottom() + .01 : what;
            assert 2 * p.radius >= 7 * screen.pixelsPerMm() - .01 : what;
            assert i >= MOVE || touch.hit(p.x, p.y) == i : what;
        }
    }

    // Check all sizes from 80 to 130 percent on every screen. The controls stay below the game's counters.
    // From 90 through 110 percent the page must report no overlap. At other sizes it may report one.
    private static void allSizes() {
        for (TouchTest.Screen screen : TouchTest.SCREENS) {
            TouchLayout layout = new TouchLayout();
            layout.resizeAll(-20, screen.area());
            assert layout.sizeOfAll() == 80;
            for (int size = 80; size <= 130; size += 10) {
                assert layout.sizeOfAll() == size;
                assertInReach(saved(layout), screen, screen.top());
                Spot[] spots = layout.spots(screen.area());
                float grown = spots[FIRE].radius / new TouchLayout().spots(screen.area())[FIRE].radius;
                assert Math.abs(grown - size / 100f) < .001;
                boolean covers = false;
                for (boolean one : covered(spots, screen.area()))
                    covers |= one;
                assert !covers || size > 110 || size < 90 : size + " percent on " + screen;
                layout.resizeAll(1, screen.area());
            }
            assert layout.sizeOfAll() == 130;
        }
        System.out.println("PASS all controls together from 80 to 130 percent on " + TouchTest.SCREENS.size() / 2 + " screens");
    }

    // Check that a layout made on one screen keeps every control in reach on all the others.
    // Choose a random overall size, then resize and move each button and the movement stick separately.
    // Try longer phones, tablets and phones turned around.
    private static void otherScreens() {
        Random random = new Random(1);
        for (TouchTest.Screen made : TouchTest.SCREENS)
            for (int round = 0; round < 20; round++) {
                TouchLayout layout = new TouchLayout();
                layout.resizeAll(random.nextInt(6) - 2, made.area());
                for (int i = 0; i < BUTTONS_AND_STICK; i++) {
                    layout.resize(i, random.nextInt(16) - 5, made.area());
                    layout.moveTo(i, random.nextFloat() * made.width(), random.nextFloat() * made.height(), made.area());
                }
                for (TouchTest.Screen screen : TouchTest.SCREENS)
                    assertInReach(saved(layout), screen, screen.highest());
            }
        // On the phone turned round, with its camera on the other side, and on a longer one a button keeps its distance in
        // layout units from its own edge.
        TouchLayout layout = new TouchLayout();
        layout.moveTo(FIRE, 1700, 300, PHONE.area());
        layout.moveTo(CROUCH, 700, 300, PHONE.area());
        assert layout.words().equals("touch buttons: CROUCH moved, FIRE moved") : layout.words();
        for (TouchTest.Screen screen : new TouchTest.Screen[]{new TouchTest.Screen(2408, 1080, 400, true),
                new TouchTest.Screen(3200, 1080, 400, false)}) {
            Spot[] before = layout.spots(PHONE.area()), after = layout.spots(screen.area());
            assert Math.abs(PHONE.right() - before[FIRE].x - (screen.right() - after[FIRE].x)) < 1 : screen;
            assert Math.abs(before[CROUCH].x - PHONE.left() - (after[CROUCH].x - screen.left())) < 1 : screen;
        }
        System.out.println("PASS a layout of one screen has every control in reach on " + TouchTest.SCREENS.size() + " others");
    }

    private static void holds() {
        String old = "FIRE=120 OFF=UP,X TAP_CROUCH=1 TAPS=JUMP,ZOOM";
        TouchLayout layout = TouchLayout.read(old);
        assert layout.text().equals(old);
        for (int i = -1; i <= LOOK; i++) {
            assert layout.tapToHold(i) == (i == CROUCH);
            boolean offered = i >= CROUCH && i <= FIRE;
            assert canHold(i) == offered;
            layout.setTapToHold(i, true);
            assert layout.tapToHold(i) == offered;
        }
        String all = "FIRE=120 OFF=UP,X HOLD=ZOOM,A,B,X,Y,NEXT,LIGHT,GRENADE,FIRE TAP_CROUCH=1 TAPS=JUMP,ZOOM";
        assert layout.text().equals(all);
        assert TouchLayout.read(all).text().equals(all);
        for (String bad : new String[]{"START", "BACK", "UP", "LEFT", "STICK", "FIRE,FIRE", "A,UNKNOWN"})
            assertUsual(TouchLayout.read("FIRE=120 HOLD=" + bad));
        System.out.println("PASS old layouts keep Crouch, only eligible buttons can be saved with Tap to hold");
    }

    // A saved text that fails the format or range checks counts as no change at all.
    private static void broken() {
        String good = "ALL=110 SCREEN=1389,535 START=100,-45,-60 FIRE=120";
        assert TouchLayout.read(good).text().equals(good);
        // The 96 by 52 layout can lose a tenth of a unit on each axis when saved.
        String rounded = "SCREEN=959,519 STICK=100,230,-180";
        assert TouchLayout.read(rounded).text().equals(rounded);
        assertUsual(TouchLayout.read("SCREEN=958,519 STICK=100,230,-180"));
        assertUsual(TouchLayout.read("SCREEN=959,518 STICK=100,230,-180"));
        String[] texts = {null, "", " ", "nonsense", "=", "FIRE", "FIRE=", "FIRE=large", "FIRE=125", "FIRE=400", "FIRE=-50",
                "FIRE=100", "FIRE=99999999999", "LOOK=120", "ALL=100", "ALL=200", "ALL=110,5", "FIRE=120 ALL=110",
                "FIRE=120 FIRE=120", "FIRE=120 ", "START=100,-45,-60", "SCREEN=1389,535", "SCREEN=1389 START=100,-45,-60",
                "SCREEN=0,0 START=100,-45,-60", "SCREEN=12,9 START=100,-4,-6", "SCREEN=1389,535 START=100,-45",
                "SCREEN=1389,535 START=100,0,-60", "SCREEN=1389,535 START=100,-1390,-60",
                "SCREEN=1389,535 START=100,-45,-2147483648", good + " MORE=1", good.toLowerCase()};
        for (String text : texts) {
            TouchLayout layout = TouchLayout.read(text);
            assert layout.usual() : text;
            assertUsual(layout);
        }
        System.out.println("PASS " + texts.length + " broken saved layouts, each as if nothing had been changed");
    }

    // Two buttons may touch. An overlap of more than one layout unit is reported.
    // Each button still answers where its own middle is nearer.
    private static void covering() {
        Area area = PHONE.area();
        TouchLayout layout = new TouchLayout();
        for (boolean one : covered(layout.spots(area), area))
            assert !one;
        float fireX = USUAL[FIRE][CENTER_X], fireY = USUAL[FIRE][CENTER_Y];
        layout.moveTo(START, fireX, fireY + 70, area);
        boolean[] covered = covered(layout.spots(area), area);
        for (int i = 0; i < covered.length; i++)
            assert covered[i] == (i == START || i == FIRE) : i;
        Touch touch = PHONE.touch(saved(layout));
        assert presses(touch, START, touch.places[START].x, touch.places[START].y);
        assert presses(touch, FIRE, fireX, fireY) && !presses(touch, START, fireX, fireY);

        // A button cannot move too close to the middle of another button.
        // Two buttons of the same size at the same center would leave only the first one within reach.
        // This also holds in a corner, where both would stop at the same edges.
        String before = layout.text();
        layout.moveTo(START, fireX, fireY, area);
        assert layout.text().equals(before);
        layout.moveTo(X, area.right, area.bottom, area);
        layout.moveTo(Y, area.right, area.bottom, area);
        Spot[] spots = layout.spots(area);
        assert spots[X].x > spots[Y].x && spots[X].y > spots[Y].y;
        layout.moveTo(Y, spots[X].x - 60, spots[X].y, area);
        layout.resize(X, 10, area);
        layout.resize(Y, 10, area);
        layout.resizeAll(3, area);
        spots = layout.spots(area);
        assert spots[X].radius > 2 * USUAL[X][RADIUS] - 1
                && Math.hypot(spots[X].x - spots[Y].x, spots[X].y - spots[Y].y) > 50;
        System.out.println("PASS a button over another one is reported, and both can be pressed, also in a corner");
    }

    static void run() {
        reset();
        moved();
        screenEdges();
        roundedCorners();
        hiddenButtons();
        holds();
        stick();
        resized();
        allSizes();
        otherScreens();
        broken();
        covering();
    }
}
