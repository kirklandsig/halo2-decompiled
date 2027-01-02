// Where the touch controls lie and how large they are: the usual layout, and what the player has changed of it.
// Touch takes the places from here in play, and the page "Arrange the touch buttons" (ArrangeView) shows and changes them.
// Lengths are in pixels or in layout units. A layout unit is about a millimeter on a phone, and less where the usual layout
// would not fit otherwise (wantedUnit() and Area.unit).
// Start at arrange() for positions, moveTo(), resize() and resizeAll() for changes, and toggle() for visibility.
// text() and read() send the layout between pages. The copy for Play also carries drag, Fire both and double tap choices.
package io.github.kirklandsig.halo2port;

import java.util.Arrays;
import java.util.List;
import java.util.StringJoiner;
import java.util.function.BooleanSupplier;

import static io.github.kirklandsig.halo2port.Touch.*;

final class TouchLayout {
    // A control's place on the screen, in pixels.
    static class Spot {
        float x, y, radius;
        boolean hidden;   // Still drawn and selectable on the arrangement page.
        float unit;       // The pixels per layout unit in this control, which grows with it. Its label is drawn in these.

        boolean contains(float px, float py) {
            float dx = px - x, dy = py - y;
            return dx * dx + dy * dy <= radius * radius;
        }
    }

    // Distances in saved layouts count from these four edges, in tenths of a layout unit.
    static class Bounds {
        final float left, highest, right, bottom, cornerRadius;

        Bounds(float left, float highest, float right, float bottom) {
            this(left, highest, right, bottom, 0);
        }

        Bounds(float left, float highest, float right, float bottom, float cornerRadius) {
            this.cornerRadius = cornerRadius;
            this.left = left;
            this.highest = highest;
            this.right = right;
            this.bottom = bottom;
        }

        boolean contains(float x, float y) {
            return left <= x && x < right && highest <= y && y < bottom;
        }

        float middle() { return (left + right) / 2; }
        int width(float unit) { return (int)((right - left) / unit * 10); }
        int height(float unit) { return (int)((bottom - highest) / unit * 10); }
    }

    // The usual layout keeps its margins. A moved button can reach farther than a drag can start.
    static final class Area extends Bounds {
        final Bounds screen, drags;
        // In play the view also tells Touch when control returns to a menu and can redraw between taps.
        BooleanSupplier mayLook = () -> true;
        BooleanSupplier twoWeapons = () -> false;
        Runnable redraw = () -> {};
        final float screenMiddle;   // Double taps split the view here. The sticks keep their old split at middle().
        final float top;            // The usual layout starts below the game's counters (countersEnd).
        final float wantedUnit;     // the size of a layout unit where the layout has room enough (wantedUnit())
        final float unit;           // the size that it has here
        // Touch measures drags at the reported density. Margins and layout use the limits in wantedUnit().
        final float pixelsPerMm;

        Area(Bounds margins, Bounds screen, Bounds drags, float screenMiddle, float top, float wantedUnit, float pixelsPerMm) {
            super(margins.left, margins.highest, margins.right, margins.bottom);
            this.screen = screen;
            this.drags = drags;
            this.screenMiddle = screenMiddle;
            this.top = top;
            this.wantedUnit = wantedUnit;
            this.pixelsPerMm = pixelsPerMm;
            unit = Math.min(wantedUnit, Math.min((right - left) / WIDTH, (bottom - top) / HEIGHT));
        }
    }

    // The room that the usual layout needs, in layout units.
    private static final int WIDTH = 96, HEIGHT = 52;
    // Bounds.width() and height() truncate to tenths. Rounding can put a dimension one tenth below its minimum.
    private static final int DIMENSION_ALLOWANCE = 1;
    private static final int OFFSET_X = 0, OFFSET_Y = 1, RADIUS = 2;
    // Each entry gives the center's x and y offsets and the touch radius in layout units, in Touch order.
    // Negative offsets count from the right or bottom. Positive ones count from the left or area.top, below the counters.
    // The arrows hang from the top to stay clear of the motion sensor on tall screens.
    // TouchLayoutTest.USUAL checks the result in pixels. Touch.placeCircle relies on the space beside the arrows.
    private static final float[][] USUAL = {
        {11, 12.5f, 4.5f}, {11, 26.5f, 4.5f}, {4.5f, 19.5f, 4.5f}, {17.5f, 19.5f, 4.5f},    // up, down, left, right
        {-4.5f, -47.5f, 4.5f}, {5, 4.5f, 4.5f}, {5, -5, 5}, {-13.9f, -42.7f, 5},            // Start, Back, Crouch, Zoom
        {-13.5f, -5, 5}, {-5, -12, 5}, {-22, -12, 5}, {-13.5f, -19, 5},                     // A, B, X, Y
        {-23, -47.5f, 4.5f}, {17, 4.5f, 4.5f}, {-21, -32, 6}, {-7, -32, 7},                 // Next, Light, Grenade, Fire
        {23, -18, 9}, {-39, -18, 9}                                                         // the stick, Look
    };
    // The words for the controls in a saved layout and in the report. Look has no individual setting or name.
    private static final List<String> NAMES = Arrays.asList("UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "CROUCH", "ZOOM",
            "A", "B", "X", "Y", "NEXT", "LIGHT", "GRENADE", "FIRE", "STICK");
    // The least radius for a finger, in layout units, so about 7 mm across. A button that is smaller in the usual layout,
    // on a small screen, keeps its size.
    private static final float LEAST_RADIUS = 3.5f;
    // The sizes that the player can choose, in percent of the usual one: of one control and of all together.
    static final int USUAL_SIZE = 100, SIZE_STEP = 10;
    private static final int SMALLEST = 50, LARGEST = 200, SMALLEST_ALL = 80, LARGEST_ALL = 130;

    private int all = USUAL_SIZE;
    private final int[] sizes = new int[NAMES.size()];
    // The places of moved controls in tenths of a layout unit. moveTo counts from the nearer side and uses the
    // usual choice of upper or lower edge. Both offsets are 0 for a control that has not been moved.
    private final int[] across = new int[NAMES.size()], down = new int[NAMES.size()];
    // The width and the height of the area in which they were moved, also in tenths of a layout unit, or 0.
    private int madeWidth, madeHeight;
    // The two older formats counted from the usual margins or from the edges clear of system gestures.
    private enum Frame { SCREEN, EDGES, VISIBLE }
    private Frame frame;
    private final boolean[] hidden = new boolean[MOVE];
    private final boolean[] hold = new boolean[MOVE];

    // Main sends drag, Fire both and double tap choices to Play with the layout. Arranging buttons leaves them alone.
    boolean fireBoth, direct;
    int vertical = 10;  // Up and down in tenths of the usual speed.
    Action doubleTapLeft = Action.NOTHING, doubleTapRight = Action.NOTHING;

    TouchLayout() { reset(); }

    static boolean canHide(int button) { return button >= 0 && button < MOVE && button != START; }

    boolean hidden(int button) { return canHide(button) && hidden[button]; }

    void toggle(int button) {
        if (canHide(button))
            hidden[button] = !hidden[button];
    }

    // The arrows, Start and Back come before Crouch. The stick and Look follow Fire.
    static boolean canHold(int button) { return button >= CROUCH && button <= FIRE; }

    boolean tapToHold(int button) { return canHold(button) && hold[button]; }

    void setTapToHold(int button, boolean on) {
        if (canHold(button))
            hold[button] = on;
    }

    // As before, resetting the layout leaves the Settings choice for Crouch alone.
    void reset() {
        all = USUAL_SIZE;
        Arrays.fill(sizes, USUAL_SIZE);
        Arrays.fill(across, 0);
        Arrays.fill(down, 0);
        madeWidth = madeHeight = 0;
        frame = Frame.SCREEN;
        Arrays.fill(hidden, false);
        Arrays.fill(hold, CROUCH + 1, MOVE, false);
    }

    // Return how much room to leave at the top for the counters, whichever picture the player chose.
    // The game draws them in its two upper corners and ends them above the 80th of its 480 lines.
    // An unstretched picture sits between bars above and below if the surface is narrower than its shape.
    // The wide picture puts the counters lowest in that case.
    static float countersEnd(float width, float height) {
        float wide = Math.min(height, width * 9 / 16);
        return Math.max(height / 6, (height - wide) / 2 + wide / 6);
    }

    // Return the size of a layout unit in pixels where there is room enough: a millimeter by what the phone says of its
    // screen, but no less than a 120th and no more than a 50th of the picture's height. A phone may say something quite
    // wrong. With too few dots per inch the buttons would be too small for a finger. With too many, the margin at the edges,
    // which TouchPicture counts in these units, would leave them little or no room. The upper limit alone makes no button
    // smaller, since the area fits 52 units into its height. On a tablet more than 120 mm high the buttons grow with the
    // picture.
    static float wantedUnit(float screenPixelsPerMm, float pictureHeight) {
        return within(screenPixelsPerMm, pictureHeight / 120, pictureHeight / 50);
    }

    static float within(float value, float least, float most) {
        return Math.max(least, Math.min(value, most));
    }

    // Return the place at a distance from the first edge, or from the second one if the distance is below zero.
    private static float from(float first, float second, float distance) {
        return (distance < 0 ? second : first) + distance;
    }

    // Return how far from its edge a moved control lies in an area of this length. distance is how far it lay in the area
    // where the player moved it, and made is the length of that area. All of them are in the same unit. A distance from the
    // second edge is below zero, here and in the result.
    // In a shorter area the control keeps its share of the way between the two places where it touches an edge. In any other
    // area the distance stays as it is.
    private static float shrunk(float distance, float radius, float made, float length) {
        if (length >= made)
            return distance;
        float rest = (Math.abs(distance) - radius) * (length - 2 * radius) / (made - 2 * radius);
        return Math.copySign(radius + rest, distance);
    }

    private Bounds savedBounds(Area area) {
        switch (frame) {
            case SCREEN: return area;
            case EDGES: return area.drags;
            default: return area.screen;
        }
    }

    // Lay out the controls inside the area in the order given by Touch.
    // When the player enlarges all controls, their usual distances grow as far as the area allows
    // to keep the buttons apart. A moved control keeps its distance from each edge it uses
    // unless the area shrinks or the control needs room to fit.
    // In a smaller area, shrunk() scales each distance separately. The checks for buttons
    // too close together run when the player edits the layout. They do not run here.
    void arrange(Area area, Spot[] spots) {
        Bounds bounds = savedBounds(area);
        float grown = all / 100f;
        float unitAcross = Math.min(area.unit * grown, (area.right - area.left) / WIDTH);
        float unitDown = Math.min(area.unit * grown, (area.bottom - area.top) / HEIGHT);
        for (int i = 0; i < spots.length; i++) {
            Spot spot = spots[i];
            spot.hidden = hidden(i);
            float[] usual = USUAL[i];
            float size = i < sizes.length ? sizes[i] / 100f : 1;
            float minimumUnit = Math.min(area.unit, LEAST_RADIUS * area.wantedUnit / usual[RADIUS]);
            spot.unit = Math.max(area.unit * grown * size, minimumUnit);
            spot.radius = usual[RADIUS] * spot.unit;
            if (moved(i)) {
                float radius = spot.radius / area.unit * 10;
                float x = shrunk(across[i], radius, madeWidth, bounds.width(area.unit));
                float y = shrunk(down[i], radius, madeHeight, bounds.height(area.unit));
                spot.x = from(bounds.left, bounds.right, x / 10 * area.unit);
                spot.y = from(bounds.highest, bounds.bottom, y / 10 * area.unit);
                Bounds limit = i == MOVE && frame == Frame.VISIBLE ? area.drags : bounds;
                keepInside(i, spot, limit, limit.highest, area.middle());
            } else {
                spot.x = from(area.left, area.right, usual[OFFSET_X] * unitAcross);
                spot.y = from(area.top, area.bottom, usual[OFFSET_Y] * unitDown);
                keepInside(i, spot, area, area.top, area.middle());
            }
        }
    }

    // Return whether every control still has its usual place, size and visibility.
    boolean usual() {
        if (all != USUAL_SIZE)
            return false;
        for (int i = 0; i < sizes.length; i++)
            if (sizes[i] != USUAL_SIZE || moved(i) || hidden(i))
                return false;
        return true;
    }

    private boolean moved(int control) { return control < across.length && across[control] != 0; }

    // Move a control inside the area below the upper edge top. The stick stays in the left half, where a drag moves the
    // player. A drag in the right half looks around.
    private static void keepInside(int control, Spot spot, Bounds area, float top, float middle) {
        float right = control == MOVE ? middle : area.right;
        spot.x = within(spot.x, area.left + spot.radius, right - spot.radius);
        spot.y = within(spot.y, top + spot.radius, area.bottom - spot.radius);

        // A small button can touch a straight edge even on a phone with rounded corners.
        // At a corner its center follows the same arc, one button radius inside it.
        float r = area.cornerRadius;
        if (r > spot.radius) {
            float x = within(spot.x, area.left + r, area.right - r);
            float y = within(spot.y, top + r, area.bottom - r);
            double distance = Math.hypot(spot.x - x, spot.y - y);
            if (distance > r - spot.radius) {
                float scale = (float)((r - spot.radius) / distance);
                spot.x = x + scale * (spot.x - x);
                spot.y = y + scale * (spot.y - y);
            }
        }
    }

    // Return new places for all controls, laid out in the area.
    Spot[] spots(Area area) {
        Spot[] spots = new Spot[USUAL.length];
        for (int i = 0; i < spots.length; i++)
            spots[i] = new Spot();
        arrange(area, spots);
        return spots;
    }

    // Return true if the middle of this button is so close to that of another that one of them is hard to press.
    // Keep the centers of faint buttons reachable too, so the player can bring each one back.
    // The stick is exempt because movement can start at any free point in the drag area left of the layout's middle.
    private static boolean meetsAnother(int control, Spot[] spots, Area area) {
        if (control == MOVE)
            return false;
        Spot spot = spots[control];
        for (int i = 0; i < MOVE; i++)
            if (i != control && Math.hypot(spots[i].x - spot.x, spots[i].y - spot.y) < LEAST_RADIUS * area.unit)
                return true;
        return false;
    }

    // Move the middle of a control to a point of the screen, or as near to it as the area allows. A button stays where it is
    // if it would meet another one there.
    // Controls that were moved on another screen are kept from now on as they lie on this one.
    void moveTo(int control, float x, float y, Area area) {
        Spot[] spots = spots(area);
        Spot spot = spots[control];
        spot.x = x;
        spot.y = y;
        Bounds screen = area.screen;
        Bounds limit = control == MOVE ? area.drags : screen;
        keepInside(control, spot, limit, limit.highest, area.middle());
        if (meetsAnother(control, spots, area))
            return;
        // Count all moved places from the new edges together, leaving the other buttons where they were drawn.
        frame = Frame.VISIBLE;
        for (int i = 0; i < across.length; i++) {
            if (i != control && !moved(i))
                continue;
            boolean rightHalf = spots[i].x > screen.middle();
            boolean hangs = USUAL[i][OFFSET_Y] > 0;
            across[i] = Math.round((spots[i].x - (rightHalf ? screen.right : screen.left)) / area.unit * 10);
            down[i] = Math.round((spots[i].y - (hangs ? screen.highest : screen.bottom)) / area.unit * 10);
        }
        madeWidth = screen.width(area.unit);
        madeHeight = screen.height(area.unit);
    }

    // Make a control larger by so many steps, or smaller if that is below zero. At the ends its size stays as it is, also
    // where a finger needs it that large, and where it would be pushed off the edge onto another button.
    void resize(int control, int steps, Area area) {
        int before = sizes[control];
        float radius = spots(area)[control].radius;
        sizes[control] = Math.max(SMALLEST, Math.min(before + steps * SIZE_STEP, LARGEST));
        Spot[] spots = spots(area);
        // After shrinking all buttons, several sizes can still give the same minimum radius.
        while (steps > 0 && spots[control].radius == radius && sizes[control] < LARGEST) {
            sizes[control] += SIZE_STEP;
            arrange(area, spots);
        }
        if (spots[control].radius == radius || meetsAnother(control, spots, area))
            sizes[control] = before;
    }

    // Make all controls larger by so many steps, or smaller if that is below zero.
    // Reject the change if a button that was clear of the others now fails the distance test.
    void resizeAll(int steps, Area area) {
        int before = all;
        Spot[] old = spots(area);
        all = Math.max(SMALLEST_ALL, Math.min(all + steps * SIZE_STEP, LARGEST_ALL));
        Spot[] spots = spots(area);
        for (int i = 0; i < MOVE; i++)
            if (meetsAnother(i, spots, area) && !meetsAnother(i, old, area))
                all = before;
    }

    int size(int control) { return sizes[control]; }

    int sizeOfAll() { return all; }

    // Return the button at a point, or -1. Where two lie over each other it is the one whose middle is nearer, so that each
    // of them can be pressed.
    static int buttonAt(Spot[] spots, float x, float y, boolean arranging) {
        int nearest = -1;
        for (int i = 0; i < MOVE; i++)
            if ((arranging || !spots[i].hidden) && spots[i].contains(x, y)
                    && (nearest < 0 || Math.hypot(spots[i].x - x, spots[i].y - y)
                            < Math.hypot(spots[nearest].x - x, spots[nearest].y - y)))
                nearest = i;
        return nearest;
    }

    // Return for each button and the stick whether it lies over another one. Ignore hidden buttons and overlaps
    // of no more than a layout unit.
    static boolean[] covered(Spot[] spots, Area area) {
        boolean[] covered = new boolean[MOVE + 1];
        for (int i = 0; i <= MOVE; i++)
            for (int j = 0; j < i; j++) {
                if (spots[i].hidden || spots[j].hidden)
                    continue;
                double apart = Math.hypot(spots[i].x - spots[j].x, spots[i].y - spots[j].y);
                if (apart < spots[i].radius + spots[j].radius - area.unit)
                    covered[i] = covered[j] = true;
            }
        return covered;
    }

    // A saved layout can read "ALL=110 VISIBLE=1389,535 START=100,-400,-300 FIRE=120 OFF=LIGHT". Empty for the usual one.
    // A control has its size in percent and, if the player has moved it, its place. The frame gives the size of
    // the area in which controls were moved. OFF lists the buttons left out.
    // Older versions reject the whole layout for one unknown word, so keep new choices in a separate preference.
    String arrangement() {
        StringBuilder text = new StringBuilder();
        if (all != USUAL_SIZE)
            text.append(" ALL=").append(all);
        if (Arrays.stream(across).anyMatch(one -> one != 0))
            text.append(' ').append(frame).append('=').append(madeWidth).append(',').append(madeHeight);
        for (int i = 0; i < sizes.length; i++) {
            if (moved(i))
                text.append(' ').append(NAMES.get(i)).append('=').append(sizes[i]).append(',').append(across[i])
                        .append(',').append(down[i]);
            else if (sizes[i] != USUAL_SIZE)
                text.append(' ').append(NAMES.get(i)).append('=').append(sizes[i]);
        }
        String off = names(hidden, 0);
        if (!off.isEmpty())
            text.append(" OFF=").append(off);
        return text.toString().trim();
    }

    private static String names(boolean[] chosen, int first) {
        StringJoiner names = new StringJoiner(",");
        for (int i = first; i < MOVE; i++)
            if (chosen[i])
                names.add(NAMES.get(i));
        return names.toString();
    }

    // Crouch keeps its own preference and its old spelling on the way to Play.
    String holds() { return names(hold, CROUCH + 1); }

    // Reject a broken list without losing the player's positions or the separate Crouch choice.
    void readHolds(String names) {
        Arrays.fill(hold, CROUCH + 1, MOVE, false);
        if (names.isEmpty())
            return;
        for (String name : names.split(",")) {
            int button = NAMES.indexOf(name);
            if (button != CROUCH)
                setTapToHold(button, true);
        }
        if (!holds().equals(names))
            Arrays.fill(hold, CROUCH + 1, MOVE, false);
    }

    // Both pages get the layout and holds. The copy for Play also includes how to drag, fire and double tap.
    String text() {
        StringBuilder text = new StringBuilder(arrangement());
        String holds = holds();
        if (!holds.isEmpty())
            text.append(" HOLD=").append(holds);
        if (tapToHold(CROUCH))
            text.append(" TAP_CROUCH=1");
        if (direct) text.append(" DIRECT=1");
        if (vertical != 10) text.append(" VERTICAL=").append(vertical);
        if (fireBoth) text.append(" FIRE_BOTH=1");
        if (doubleTapLeft != Action.NOTHING || doubleTapRight != Action.NOTHING)
            text.append(" TAPS=").append(doubleTapLeft).append(',').append(doubleTapRight);
        return text.toString().trim();
    }

    // Read what text() gave. Any other text, or none, gives the usual layout and never a part of another one.
    static TouchLayout read(String text) {
        TouchLayout layout = new TouchLayout();
        if (text == null || text.isEmpty())
            return layout;
        try {
            for (String word : text.split(" "))
                layout.take(word);
        } catch (IllegalArgumentException | ArrayIndexOutOfBoundsException broken) {
            return new TouchLayout();
        }
        return layout.valid() && layout.text().equals(text) ? layout : new TouchLayout();
    }

    // Take one word of a saved layout. read() rejects unknown names and checks the values and their order.
    private void take(String word) {
        String[] sides = word.split("=");
        String[] parts = sides[1].split(",");
        if (sides[0].equals("HOLD"))
            readHolds(sides[1]);
        else if (word.equals("DIRECT=1"))
            direct = true;
        else if (sides[0].equals("VERTICAL"))
            vertical = Math.max(5, Math.min(40, Integer.parseInt(sides[1])));
        else if (word.equals("FIRE_BOTH=1"))
            fireBoth = true;
        else if (word.equals("TAP_CROUCH=1"))
            setTapToHold(CROUCH, true);
        else if (sides[0].equals("OFF")) {
            for (String name : parts)
                toggle(NAMES.indexOf(name));
        } else if (sides[0].equals("TAPS")) {
            doubleTapLeft = Action.valueOf(parts[0]);
            doubleTapRight = Action.valueOf(parts[1]);
        } else
            takeNumbers(sides[0], parts);
    }

    // Read a size, the frame in which the buttons were moved or a button's size and position.
    private void takeNumbers(String name, String[] parts) {
        int[] numbers = new int[parts.length];
        for (int i = 0; i < parts.length; i++)
            numbers[i] = Integer.parseInt(parts[i]);
        int control = NAMES.indexOf(name);
        if (name.equals("ALL")) {
            all = numbers[0];
        } else if (control < 0) {
            frame = Frame.valueOf(name);
            madeWidth = numbers[0];
            madeHeight = numbers[1];
        } else {
            sizes[control] = numbers[0];
            if (numbers.length > 1) {
                across[control] = numbers[1];
                down[control] = numbers[2];
            }
        }
    }

    private static boolean isSize(int size, int smallest, int largest) {
        return size >= smallest && size <= largest && size % SIZE_STEP == 0;
    }

    // Return whether all sizes are among those that the player can choose and all saved centers are in the area.
    private boolean valid() {
        boolean valid = isSize(all, SMALLEST_ALL, LARGEST_ALL) && (madeWidth == 0) == (madeHeight == 0)
                && (madeWidth == 0 || madeWidth >= 10 * WIDTH - DIMENSION_ALLOWANCE
                        && madeHeight >= 10 * HEIGHT - DIMENSION_ALLOWANCE);
        for (int i = 0; i < sizes.length; i++)
            valid &= isSize(sizes[i], SMALLEST, LARGEST) && (across[i] == 0) == (down[i] == 0)
                    && Math.abs((long)across[i]) <= madeWidth && Math.abs((long)down[i]) <= madeHeight;
        return valid;
    }

    // The layout and holds for the report. TouchChoice reports Fire both, Crouch and double taps separately.
    String words() {
        StringBuilder words = new StringBuilder();
        if (all != USUAL_SIZE)
            words.append(", all at ").append(all).append(" %");
        for (int i = 0; i < sizes.length; i++) {
            if (hidden(i))
                words.append(", ").append(NAMES.get(i)).append(" off");
            if (i != CROUCH && tapToHold(i))
                words.append(", ").append(NAMES.get(i)).append(" tap to hold");
            if (moved(i))
                words.append(", ").append(NAMES.get(i)).append(" moved");
            if (sizes[i] != USUAL_SIZE)
                words.append(", ").append(NAMES.get(i)).append(" at ").append(sizes[i]).append(" %");
        }
        return words.length() == 0 ? "" : "touch buttons: " + words.toString().substring(2);
    }
}
