// Use the page that arranges the touch buttons with made-up fingers, and look at the same layout in play.
// The window and the drawing are stand-ins. The page's view and the touch controls are the app's own.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.util.DisplayMetrics;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import java.util.List;

import static android.view.MotionEvent.*;
import static io.github.kirklandsig.halo2port.OverlayTest.*;
import static io.github.kirklandsig.halo2port.Touch.*;

public class ArrangeTest {
    private static final int WIDTH = 2408, HEIGHT = 1080;       // the screen's, in dots
    private static final int PHONE_WIDTH = 2340;    // The edge tests use a narrower phone of the same height.
    private static final int A_PRESSURE = 1, FULL_PRESSURE = 255;
    // A place without a control.
    private static final float FREE_X = WIDTH / 2f, FREE_Y = HEIGHT / 2f;

    private final View keys = new View(new Context());
    private final ArrangeView view;
    private int changes;

    // Build the page's view from the player's saved layout.
    private ArrangeTest(String layout, PictureChoice picture) {
        view = new ArrangeView(new Context(), TouchLayout.read(layout), picture, keys, () -> changes++);
        view.resize(WIDTH, HEIGHT);
    }

    private ArrangeTest(String layout) { this(layout, new PictureChoice()); }

    private String text() { return view.layout().text(); }

    private void finger(int action, float x, float y) { view.onTouchEvent(MotionEvent.touch(action, 0, x, y)); }

    // The middles and the radii of the visible buttons in play with this layout. They are drawn in their order.
    private static List<List<Float>> inPlay(String layout) {
        Overlay overlay = new Overlay(new Context(), 1, TouchLayout.read(layout));
        overlay.resize(WIDTH, HEIGHT);
        overlay.enable(true);
        return discs(overlay.picture());
    }

    private static List<Float> inPlay(String layout, int button) { return inPlay(layout).get(button); }

    // Check that the page shows all 16 buttons where they are in play, before and after the player's changes. Behind them
    // are the picture's shape and its two counters.
    private static void sameAsInPlay() {
        for (String layout : new String[]{"", "ALL=80", "ALL=130 SCREEN=1360,533 START=150,-400,-300 LIGHT=100,300,200"}) {
            assert TouchLayout.read(layout).text().equals(layout);
            List<List<Float>> shown = discs(new ArrangeTest(layout).view.picture()), play = inPlay(layout);
            assert play.size() == MOVE && shown.containsAll(play) : layout;
        }
        for (boolean stretched : new boolean[]{false, true}) {
            PictureChoice picture = new PictureChoice();
            picture.stretched = stretched;
            List<List<Float>> shown = new ArrangeTest("", picture).view.picture().rectangles;
            float bar = stretched ? 0 : (WIDTH - HEIGHT * 4 / 3f) / 2;
            assert shown.size() == 3 && shown.get(0).equals(List.of(bar, 0f, WIDTH - bar, (float)HEIGHT)) : shown;
        }
        System.out.println("PASS the page shows all 16 buttons as play does, over the picture with its bars or without");
    }

    // Drag Fire with a finger that starts off center. The button follows the finger and keeps its new position in play.
    private static void drags() {
        ArrangeTest test = new ArrangeTest("");
        List<Float> fire = inPlay("", FIRE);
        float x = fire.get(CENTER_X) - 60, y = fire.get(CENTER_Y) + 30;
        test.finger(ACTION_DOWN, x, y);
        assert test.view.marked() == FIRE && test.text().isEmpty();
        test.finger(ACTION_MOVE, x - 5, y + 4);
        test.finger(ACTION_UP, x - 5, y + 4);
        assert test.text().isEmpty() : "a touch alone moves nothing";
        test.finger(ACTION_DOWN, x, y);
        test.finger(ACTION_MOVE, x - 200, y - 50);
        test.finger(ACTION_UP, x - 300, y - 100);
        List<Float> now = inPlay(test.text(), FIRE);
        assert Math.abs(now.get(CENTER_X) - fire.get(CENTER_X) + 300) < 1
                && Math.abs(now.get(CENTER_Y) - fire.get(CENTER_Y) + 100) < 1 : now;
        test.finger(ACTION_MOVE, x, y);
        assert inPlay(test.text(), FIRE).equals(now);

        // When the finger goes far outside the screen, the button stops at the edge of the controls' area.
        test.finger(ACTION_DOWN, now.get(CENTER_X), now.get(CENTER_Y));
        test.finger(ACTION_MOVE, 5000, -5000);
        List<Float> corner = inPlay(test.text(), FIRE);
        assert corner.get(CENTER_X) + corner.get(RADIUS) < WIDTH
                && corner.get(CENTER_Y) - corner.get(RADIUS) > 0 : corner;
        System.out.println("PASS a button follows the finger, stops at the edge and is there in play, and a touch alone moves none");
    }

    // A hidden button still has its disc on the page and takes a tap there. In play even the disc is gone.
    private static void hiddenButton() {
        ArrangeTest test = new ArrangeTest("");
        List<Float> fire = inPlay("", FIRE);
        float x = fire.get(CENTER_X), y = fire.get(CENTER_Y);
        test.finger(ACTION_DOWN, x, y);
        test.finger(ACTION_UP, x, y);
        test.view.toggleButton();
        assert !inPlay(test.text()).contains(fire) && inPlay(test.text()).size() == MOVE - 1;
        ArrangeTest next = new ArrangeTest(test.text());
        assert discs(next.view.picture()).contains(fire);
        next.finger(ACTION_DOWN, x, y);
        next.finger(ACTION_UP, x, y);
        assert next.view.marked() == FIRE;
        next.view.toggleButton();
        assert inPlay(next.text()).equals(inPlay(""));
        test.view.reset();
        assert inPlay(test.text()).equals(inPlay(""));
        System.out.println("PASS Hide button leaves a disc on the page alone, Show button and All as at first restore it");
    }

    private static void tapToHold() {
        ArrangeTest test = new ArrangeTest("");
        for (int button = UP; button <= MOVE; button++) {
            List<Float> spot = discs(test.view.picture()).get(button == MOVE ? 0 : button + 1);
            test.finger(ACTION_DOWN, spot.get(CENTER_X), spot.get(CENTER_Y));
            test.finger(ACTION_UP, spot.get(CENTER_X), spot.get(CENTER_Y));
            assert test.view.marked() == button;
            int changes = test.changes;
            test.view.toggleHold();
            boolean offered = button >= CROUCH && button <= FIRE;
            assert TouchLayout.canHold(button) == offered;
            assert new ArrangeTest(test.text()).view.layout().tapToHold(button) == offered;
            assert test.changes == changes + 1;
            test.view.toggleHold();
            assert test.text().isEmpty();
        }
        System.out.println("PASS Tap to hold for each marked button except Start, Back and arrows, and never for the stick");
    }

    // Drag Fire to (x, y) and reopen the saved layout in play on the same phone.
    private Overlay dragFireAndOpenPlay(float x, float y, WindowInsets insets) {
        view.resize(PHONE_WIDTH, HEIGHT);
        if (insets != null)
            view.onApplyWindowInsets(insets);
        List<Float> fire = discs(view.picture()).get(FIRE + 1);  // The stick is drawn first.
        finger(ACTION_DOWN, fire.get(CENTER_X), fire.get(CENTER_Y));
        finger(ACTION_UP, x, y);
        Overlay play = new Overlay(new Context(), 1, TouchLayout.read(text()));
        play.resize(PHONE_WIDTH, HEIGHT);
        if (insets != null)
            play.onApplyWindowInsets(insets);
        play.enable(true);
        return play;
    }

    // The chosen shape changes the background of the page alone. Test the page and play with the same saved drag.
    private static void wideScreen() {
        ArrangeTest test = new ArrangeTest("");
        Overlay play = test.dragFireAndOpenPlay(PHONE_WIDTH, 0, null);
        List<Float> edge = discs(play.picture()).get(FIRE);
        final int maxCenterDistance = 210, maxRimGap = 10;
        assert PHONE_WIDTH - edge.get(CENTER_X) < maxCenterDistance;
        assert PHONE_WIDTH - (edge.get(CENTER_X) + edge.get(RADIUS)) < maxRimGap;
        for (boolean wide : new boolean[]{false, true})
            for (boolean stretch : new boolean[]{false, true}) {
                PictureChoice shape = new PictureChoice();
                shape.wide = wide;
                shape.stretched = stretch;
                ArrangeTest page = new ArrangeTest(test.text(), shape);
                page.view.resize(PHONE_WIDTH, HEIGHT);
                assert discs(page.view.picture()).contains(edge);
            }
        System.out.println("PASS the rightmost drag stays there in play and over all four picture shapes");
    }

    // Fire reaches the visible edge and takes a press there, even inside a gesture strip.
    // The stick and the starting points for both movement and looking stay clear of the strips.
    private static void edge(WindowInsets insets, boolean right) {
        ArrangeTest page = new ArrangeTest("");
        Overlay play = page.dragFireAndOpenPlay(right ? PHONE_WIDTH : 0, 135, insets);
        List<Float> moved = discs(play.picture()).get(FIRE);
        assert discs(page.view.picture()).contains(moved);
        float edge = right ? PHONE_WIDTH - insets.camera.right : insets.camera.left;
        float rim = moved.get(CENTER_X) + (right ? 1 : -1) * moved.get(RADIUS);
        assert Math.abs(rim - edge) < 7 : moved;
        float tap = edge + (right ? -10 : 10);
        play.onTouchEvent(MotionEvent.touch(ACTION_DOWN, 0, tap, 135));
        assert Bridge.states[FIRST_PLAYER][A_PRESSURE + FIRE - A] == FULL_PRESSURE;

        TouchLayout.Area area = TouchPicture.area(play, insets);
        TouchLayout layout = page.view.layout();
        layout.moveTo(MOVE, 0, HEIGHT, area);
        Touch touch = new Touch(1, TouchLayout.read(layout.text()));
        touch.layOut(area);
        Place stick = touch.places[MOVE];
        assert stick.x - stick.radius >= insets.gestures.left - .01;
        assert stick.y + stick.radius <= HEIGHT - insets.gestures.bottom + .01;
        int left = Math.max(insets.camera.left, insets.gestures.left);
        int end = PHONE_WIDTH - Math.max(insets.camera.right, insets.gestures.right);
        assert touch.hit(left - 1, 600) == -1 && touch.hit(left + 1, 600) == MOVE;
        assert touch.hit(end + 1, 600) == -1 && touch.hit(end - 1, 600) == LOOK;
    }

    // A hidden three-button bar can also be reported as a swipe strip. With gesture navigation
    // the Back strips can differ in width. Try each with the camera at either end and without one.
    private static void systemEdges() {
        for (boolean right : new boolean[]{true, false})
            for (int camera : new int[]{-105, 0, 105}) {
                WindowInsets insets = new WindowInsets();
                insets.camera.left = Math.max(0, -camera);
                insets.camera.right = Math.max(0, camera);
                insets.bars.top = 72;
                insets.bars.left = right ? 0 : 126;
                insets.bars.right = right ? 126 : 0;
                edge(insets, right);
                insets.gestures.left = insets.bars.left;
                insets.gestures.right = insets.bars.right;
                edge(insets, right);
                insets.bars.left = insets.bars.right = 0;
                insets.bars.bottom = 45;
                insets.gestures.left = right ? 42 : 90;
                insets.gestures.right = right ? 90 : 42;
                insets.gestures.bottom = 60;
                edge(insets, right);
            }
        System.out.println("PASS buttons reach the visible edge over bars and gestures on either side, drags stay clear");
    }

    // The keys change the control that was touched last, or all of them.
    // The key "All as at first" brings the usual layout back.
    private static void sizes() {
        ArrangeTest test = new ArrangeTest("");
        test.view.resize(1);
        assert test.view.marked() == -1 && test.text().isEmpty();
        float stickX = 500, stickY = 700;
        test.finger(ACTION_DOWN, stickX, stickY);
        test.finger(ACTION_UP, stickX, stickY);
        assert test.view.marked() == MOVE;
        List<Float> zoom = inPlay("", ZOOM);
        test.finger(ACTION_DOWN, zoom.get(CENTER_X), zoom.get(CENTER_Y));
        test.finger(ACTION_UP, zoom.get(CENTER_X), zoom.get(CENTER_Y));
        int before = test.changes;
        test.view.resize(1);
        test.view.resize(1);
        test.view.resizeAll(-1);
        assert test.text().equals("ALL=90 ZOOM=120") && test.changes == before + 3 : test.text();
        assert inPlay(test.text(), ZOOM).get(RADIUS) > 1.05 * zoom.get(RADIUS);
        assert inPlay(test.text(), FIRE).get(RADIUS) < inPlay("", FIRE).get(RADIUS);
        test.view.reset();
        assert test.text().isEmpty() && inPlay(test.text()).equals(inPlay(""));
        System.out.println("PASS the keys resize the marked control or all, and bring the usual layout back");
    }

    private static void enlargeFromMinimum() {
        record Phone(int width, int height, int shrinkStart, int shrinkAll, int larger) {}
        DisplayMetrics.stated = 320;
        for (Phone phone : List.of(new Phone(WIDTH, HEIGHT, 3, 1, 90), new Phone(1280, 720, 0, 2, 120))) {
            ArrangeTest test = new ArrangeTest("");
            test.view.resize(phone.width(), phone.height());
            List<Float> start = discs(test.view.picture()).get(START + 1);
            test.finger(ACTION_DOWN, start.get(CENTER_X), start.get(CENTER_Y));
            test.finger(ACTION_UP, start.get(CENTER_X), start.get(CENTER_Y));
            for (int i = 0; i < phone.shrinkStart(); i++)
                test.view.resize(-1);
            for (int i = 0; i < phone.shrinkAll(); i++)
                test.view.resizeAll(-1);
            float minimum = discs(test.view.picture()).get(START + 1).get(RADIUS);
            test.view.resize(-1);
            assert test.view.layout().size(START) == 100 - 10 * phone.shrinkStart();
            test.view.resize(1);
            assert test.view.layout().size(START) == phone.larger() : test.text();
            assert discs(test.view.picture()).get(START + 1).get(RADIUS) > minimum;
        }
        DisplayMetrics.stated = DisplayMetrics.REAL_DPI;
        System.out.println("PASS one tap on + enlarges Start after shrinking all buttons to the minimum");
    }

    // A drag that Android takes back, as it does with a palm or for its Back gesture, leaves the layout as it was before.
    private static void takenBack() {
        String layout = "SCREEN=1360,533 FIRE=120,-400,-300";
        ArrangeTest test = new ArrangeTest(layout);
        List<Float> fire = inPlay(layout, FIRE);
        test.finger(ACTION_DOWN, fire.get(CENTER_X), fire.get(CENTER_Y));
        test.finger(ACTION_MOVE, FREE_X, FREE_Y);
        assert !test.text().equals(layout);
        test.finger(ACTION_CANCEL, FREE_X, FREE_Y);
        assert test.text().equals(layout);
        test.finger(ACTION_MOVE, 500, 500);
        assert test.text().equals(layout);
        System.out.println("PASS a drag that Android takes back changes nothing");
    }

    // Check that a dragged button keeps its position when the view gets a size change notification at the same size
    // and when the page opens again. A finger that comes later begins anew.
    private static void keepsButtonPositionAcrossResizeAndReopen() {
        ArrangeTest test = new ArrangeTest("");
        List<Float> jump = inPlay("", A);
        test.finger(ACTION_DOWN, jump.get(CENTER_X), jump.get(CENTER_Y));
        test.finger(ACTION_MOVE, 1300, 600);
        test.view.onTouchEvent(MotionEvent.touch(ACTION_POINTER_DOWN, 1, 1300, 600, FREE_X, FREE_Y));
        String kept = test.text();
        List<Float> now = inPlay(kept, A);
        assert Math.abs(now.get(CENTER_X) - 1300) < 1 && Math.abs(now.get(CENTER_Y) - 600) < 1;
        test.view.onTouchEvent(MotionEvent.touch(ACTION_POINTER_UP, 1, 1300, 600, FREE_X, FREE_Y));
        test.view.resize(WIDTH, HEIGHT);
        test.finger(ACTION_MOVE, 400, 300);
        test.finger(ACTION_UP, 400, 300);
        assert test.text().equals(kept) : "the finger let go when the screen changed";

        // The next page opens on what was kept, and its first finger takes hold of the button there.
        ArrangeTest next = new ArrangeTest(kept);
        next.finger(ACTION_DOWN, 1300, 600);
        assert next.view.marked() == A && next.text().equals(kept);
        // That finger's release is lost. Another one can still drag something else.
        List<Float> buttonB = inPlay("", B);
        next.finger(ACTION_DOWN, buttonB.get(CENTER_X), buttonB.get(CENTER_Y));
        assert next.view.marked() == B;
        System.out.println("PASS the page closes under a finger, and the button stays where the finger had it");
    }

    // A tap beside the controls hides the page's keys, since a button may lie under them, and the next one shows them. They
    // are also away during a drag. A finger that rests there does not keep another one from a button.
    private static void hidesKeys() {
        ArrangeTest test = new ArrangeTest("");
        assert test.keys.getVisibility() == View.VISIBLE;
        for (int wanted : new int[]{View.INVISIBLE, View.VISIBLE}) {
            test.finger(ACTION_DOWN, FREE_X, FREE_Y);
            test.finger(ACTION_UP, FREE_X, FREE_Y);
            assert test.keys.getVisibility() == wanted && test.text().isEmpty();
        }
        List<Float> fire = inPlay("", FIRE);
        test.finger(ACTION_DOWN, fire.get(CENTER_X), fire.get(CENTER_Y));
        assert test.keys.getVisibility() == View.VISIBLE;
        test.finger(ACTION_MOVE, FREE_X, FREE_Y);
        assert test.keys.getVisibility() == View.INVISIBLE;
        test.finger(ACTION_UP, FREE_X, FREE_Y);
        assert test.keys.getVisibility() == View.VISIBLE;

        List<Float> jump = inPlay("", A);
        test.finger(ACTION_DOWN, FREE_X, HEIGHT - 10);
        test.view.onTouchEvent(MotionEvent.touch(ACTION_POINTER_DOWN, 1, FREE_X, HEIGHT - 10,
                jump.get(CENTER_X), jump.get(CENTER_Y)));
        assert test.view.marked() == A;
        // Only the second finger holds Jump. Ignore a move that lacks it.
        String before = test.text();
        int changes = test.changes;
        test.finger(ACTION_MOVE, FREE_X, FREE_Y);
        assert test.text().equals(before) && test.changes == changes;
        test.view.onTouchEvent(MotionEvent.touch(ACTION_MOVE, 0, FREE_X, FREE_Y, 1300, 600));
        List<Float> moved = inPlay(test.text(), A);
        assert Math.abs(moved.get(CENTER_X) - 1300) < 1 && Math.abs(moved.get(CENTER_Y) - 600) < 1;
        System.out.println("PASS the keys go away for a tap beside the buttons and during a drag");
    }

    // Two buttons that overlap by more than one layout unit are reported to the page while they do.
    private static void reportsCover() {
        ArrangeTest test = new ArrangeTest("");
        List<Float> fire = inPlay("", FIRE), jump = inPlay("", A);
        test.finger(ACTION_DOWN, jump.get(CENTER_X), jump.get(CENTER_Y));
        test.finger(ACTION_MOVE, fire.get(CENTER_X), fire.get(CENTER_Y) + 75);
        boolean[] covered = test.view.covered();
        for (int i = 0; i < covered.length; i++)
            assert covered[i] == (i == A || i == FIRE) : i;
        test.finger(ACTION_MOVE, FREE_X, FREE_Y);
        for (boolean one : test.view.covered())
            assert !one;
        System.out.println("PASS the page knows which buttons lie over each other");
    }

    public static void main(String[] args) {
        sameAsInPlay();
        drags();
        wideScreen();
        systemEdges();
        hiddenButton();
        tapToHold();
        sizes();
        enlargeFromMinimum();
        takenBack();
        keepsButtonPositionAcrossResizeAndReopen();
        hidesKeys();
        reportsCover();
    }
}
