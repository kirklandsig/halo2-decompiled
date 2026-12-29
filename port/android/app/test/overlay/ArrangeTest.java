// Use the page that arranges the touch buttons with made-up fingers, and look at the same layout in play.
// The window and the drawing are stand-ins. The page's view and the touch controls are the app's own.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.view.MotionEvent;
import android.view.View;
import java.util.List;

import static android.view.MotionEvent.*;
import static io.github.kirklandsig.halo2port.OverlayTest.*;
import static io.github.kirklandsig.halo2port.Touch.*;

public class ArrangeTest {
    private static final int WIDTH = 2408, HEIGHT = 1080;       // the screen's, in dots
    // A place without a control.
    private static final float FREE_X = WIDTH / 2f, FREE_Y = HEIGHT / 2f;

    private final View keys = new View(new Context());
    private final ArrangeView page;
    private int changes;

    // Open the page on a layout, as the player's saved text has it.
    private ArrangeTest(String layout, PictureChoice picture) {
        page = new ArrangeView(new Context(), TouchLayout.read(layout), picture, keys, () -> changes++);
        page.resize(WIDTH, HEIGHT);
    }

    private ArrangeTest(String layout) { this(layout, new PictureChoice()); }

    private String text() { return page.layout().text(); }

    private void finger(int action, float x, float y) { page.onTouchEvent(MotionEvent.touch(action, 0, x, y)); }

    // The middles and the radii of the 16 buttons as play shows them with this layout. They are drawn in their order.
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
            List<List<Float>> shown = discs(new ArrangeTest(layout).page.picture()), play = inPlay(layout);
            assert play.size() == MOVE && shown.containsAll(play) : layout;
        }
        for (boolean stretched : new boolean[]{false, true}) {
            PictureChoice picture = new PictureChoice();
            picture.stretched = stretched;
            List<List<Float>> shown = new ArrangeTest("", picture).page.picture().rectangles;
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
        assert test.page.marked() == FIRE && test.text().isEmpty();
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

    // The keys change the control that was touched last, or all of them. All as at first brings the usual layout back.
    private static void sizes() {
        ArrangeTest test = new ArrangeTest("");
        test.page.resize(1);
        assert test.page.marked() == -1 && test.text().isEmpty();
        float stickX = 500, stickY = 700;
        test.finger(ACTION_DOWN, stickX, stickY);
        test.finger(ACTION_UP, stickX, stickY);
        assert test.page.marked() == MOVE;
        List<Float> zoom = inPlay("", ZOOM);
        test.finger(ACTION_DOWN, zoom.get(CENTER_X), zoom.get(CENTER_Y));
        test.finger(ACTION_UP, zoom.get(CENTER_X), zoom.get(CENTER_Y));
        int before = test.changes;
        test.page.resize(1);
        test.page.resize(1);
        test.page.resizeAll(-1);
        assert test.text().equals("ALL=90 ZOOM=120") && test.changes == before + 3 : test.text();
        assert inPlay(test.text(), ZOOM).get(RADIUS) > 1.05 * zoom.get(RADIUS);
        assert inPlay(test.text(), FIRE).get(RADIUS) < inPlay("", FIRE).get(RADIUS);
        test.page.reset();
        assert test.text().isEmpty() && inPlay(test.text()).equals(inPlay(""));
        System.out.println("PASS the keys resize the marked control or all, and bring the usual layout back");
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
        test.page.onTouchEvent(MotionEvent.touch(ACTION_POINTER_DOWN, 1, 1300, 600, FREE_X, FREE_Y));
        String kept = test.text();
        List<Float> now = inPlay(kept, A);
        assert Math.abs(now.get(CENTER_X) - 1300) < 1 && Math.abs(now.get(CENTER_Y) - 600) < 1;
        test.page.onTouchEvent(MotionEvent.touch(ACTION_POINTER_UP, 1, 1300, 600, FREE_X, FREE_Y));
        test.page.resize(WIDTH, HEIGHT);
        test.finger(ACTION_MOVE, 400, 300);
        test.finger(ACTION_UP, 400, 300);
        assert test.text().equals(kept) : "the finger let go when the screen changed";

        // The next page opens on what was kept, and its first finger takes hold of the button there.
        ArrangeTest next = new ArrangeTest(kept);
        next.finger(ACTION_DOWN, 1300, 600);
        assert next.page.marked() == A && next.text().equals(kept);
        // That finger's release is lost. Another one can still drag something else.
        List<Float> buttonB = inPlay("", B);
        next.finger(ACTION_DOWN, buttonB.get(CENTER_X), buttonB.get(CENTER_Y));
        assert next.page.marked() == B;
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
        test.page.onTouchEvent(MotionEvent.touch(ACTION_POINTER_DOWN, 1, FREE_X, HEIGHT - 10,
                jump.get(CENTER_X), jump.get(CENTER_Y)));
        assert test.page.marked() == A;
        // Only the second finger holds Jump. Ignore a move that lacks it.
        String before = test.text();
        int changes = test.changes;
        test.finger(ACTION_MOVE, FREE_X, FREE_Y);
        assert test.text().equals(before) && test.changes == changes;
        test.page.onTouchEvent(MotionEvent.touch(ACTION_MOVE, 0, FREE_X, FREE_Y, 1300, 600));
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
        boolean[] covered = test.page.covered();
        for (int i = 0; i < covered.length; i++)
            assert covered[i] == (i == A || i == FIRE) : i;
        test.finger(ACTION_MOVE, FREE_X, FREE_Y);
        for (boolean one : test.page.covered())
            assert !one;
        System.out.println("PASS the page knows which buttons lie over each other");
    }

    public static void main(String[] args) {
        sameAsInPlay();
        drags();
        sizes();
        takenBack();
        keepsButtonPositionAcrossResizeAndReopen();
        hidesKeys();
        reportsCover();
    }
}
