// Lay out the touch controls, track one finger per control until it lifts, and turn all that into a pad's state.
// A drag that looks around becomes the place of the right stick. A drag on the right side becomes a push of the
// right stick (sample). Above the usual camera speed a flick keeps the stick pushed for a moment after it (LookAxis).
// The first sixteen places follow Pad.key, including the four directions.
// Start at layout() for the places, at down(), move() and up() for the fingers, and at snapshot() for what the game reads.
package io.github.kirklandsig.halo2port;

final class Touch {
    static final int UP = 0, DOWN = 1, LEFT = 2, RIGHT = 3;
    static final int START = 4, BACK = 5, CROUCH = 6, ZOOM = 7;
    static final int A = 8, B = 9, X = 10, Y = 11;
    static final int NEXT = 12, LIGHT = 13, GRENADE = 14, FIRE = 15;
    static final int MOVE = 16, LOOK = 17;
    // The stick's place at rest, from the left and the lower edge, and the size of its circle, in layout units.
    private static final float STICK_X = 23, STICK_Y = 18, STICK_RADIUS = 9;
    // The least distance of the circle's middle from the left edge at which it lies beside all buttons of the left thumb,
    // however high it is. The arrow RIGHT reaches farthest: to 22, its middle at 17.5 and its radius of 4.5.
    private static final float BESIDE_BUTTONS = 22 + STICK_RADIUS;
    // The least distance of the circle's middle below that of the arrow DOWN. With at least STICK_X from the left edge
    // the two lie apart.
    private static final float BELOW_DOWN = 7.5f;
    // A tap is held for about two of the game's frames, so that the game sees it.
    private static final int SHORTEST_PRESS_MS = 66;

    static final class Place {
        float x, y, radius;
        int owner = -1;         // The ID of the finger that holds the control, or -1 for none.
        float lastX, lastY;     // Where that finger was last.
        long until;             // A button counts as pressed up to this time in milliseconds, even without a finger.

        boolean contains(float px, float py) {
            float dx = px - x, dy = py - y;
            return dx * dx + dy * dy <= radius * radius;
        }
    }

    // One axis of the right stick, and what a flick still has to turn there after the finger is gone.
    private static final class LookAxis {
        // The longest time that the view keeps turning after a flick, in seconds for each step of 1.0 above the usual
        // camera speed.
        private static final float FLICK_SECONDS = .2f;
        private float rest;     // in seconds of the full stick

        // Returns the stick's place, -1 to 1, for a drag over so many seconds. A drag of 1 takes the whole stick, and a
        // faster one leaves a rest. A finger on the screen has to keep up that pace, or the rest is dropped and the view
        // stops with the finger. Once the finger has flicked and gone, only a full drag the other way drops the rest.
        float push(float drag, float seconds, float speed, boolean flicked) {
            float alongRest = rest < 0 ? -drag : drag;
            if (alongRest < (flicked ? -1 : 1))
                rest = 0;
            float wanted = drag + rest / seconds;
            float push = Math.max(-1, Math.min(1, wanted));
            float longestRest = FLICK_SECONDS * Math.max(0, speed - 1);
            rest = Math.max(-longestRest, Math.min(longestRest, (wanted - push) * seconds));
            return push;
        }
    }

    final Place[] places = new Place[LOOK + 1];
    // The middle of the circle that is drawn round the stick. The stick itself is where the finger came down.
    float circleX, circleY;
    private final Pad pad = new Pad(true);
    private float left, top, bottom, middle, unit, pixelsPerMm;
    private float dx, dy;       // the drag that turns the view since the last sample, in pixels
    private boolean turning;
    private int fingers;        // a bit for each finger on the screen, by its number
    private final float speed;
    private final LookAxis yaw = new LookAxis(), pitch = new LookAxis();
    private boolean flicked;    // The finger that looked is gone, and its flick still turns the view.

    Touch() { this(1); }

    // Takes the player's camera speed, 1 for the usual one. At 2 half the drag does the same.
    Touch(float speed) {
        this.speed = speed;
        for (int i = 0; i < places.length; i++)
            places[i] = new Place();
    }

    private void place(int index, float x, float y, float radius) {
        Place p = places[index];
        p.x = x;
        p.y = y;
        p.radius = radius;
    }

    // Return how far down the picture's counters reach, on a surface of this size, whichever picture the player chose.
    // The game draws them in its two upper corners and ends them above the 80th of its 480 lines. A picture is
    // as high as the surface, or the wide one lies in the middle of a surface that is narrower than 16:9.
    static float countersEnd(float width, float height) {
        float wide = Math.min(height, width * 9 / 16);
        return Math.max(height / 6, (height - wide) / 2 + wide / 6);
    }

    // Return the size of a layout unit in pixels as layout() takes it: a millimeter by what the phone says of its screen,
    // but no less than a 120th and no more than a 50th of the picture's height. A phone may say something quite wrong. With
    // too few dots per inch the buttons would be too small for a finger. With too many, the margin at the edges, which
    // Overlay counts in these units, would leave them little or no room. The upper limit alone makes no button smaller,
    // since layout() fits 52 units into the height. On a tablet more than 120 mm high the buttons grow with the picture.
    static float wantedUnit(float screenPixelsPerMm, float pictureHeight) {
        return within(screenPixelsPerMm, pictureHeight / 120, pictureHeight / 50);
    }

    // Place controls along the safe edges. Return the pixels per layout unit.
    // That is the wanted unit unless the 96 by 52 layout needs to shrink. The caller's top is below
    // the game's counters (countersEnd), so no control hides them. The arrows and what is above them hang
    // from there, since on a high screen the game's motion sensor is lower down.
    // screenPixelsPerMm moves no control. It is what the phone says of its screen, and sample() measures drags by it.
    float layout(float left, float top, float right, float bottom, float wantedUnit, float screenPixelsPerMm) {
        this.left = left;
        this.top = top;
        this.bottom = bottom;
        middle = (left + right) / 2;
        pixelsPerMm = screenPixelsPerMm;
        unit = Math.min(wantedUnit, Math.min((right - left) / 96, (bottom - top) / 52));
        place(BACK, left + 5 * unit, top + 4.5f * unit, 4.5f * unit);
        place(LIGHT, left + 17 * unit, top + 4.5f * unit, 4.5f * unit);
        place(UP, left + 11 * unit, top + 12.5f * unit, 4.5f * unit);
        place(LEFT, left + 4.5f * unit, top + 19.5f * unit, 4.5f * unit);
        place(RIGHT, left + 17.5f * unit, top + 19.5f * unit, 4.5f * unit);
        place(DOWN, left + 11 * unit, top + 26.5f * unit, 4.5f * unit);
        place(CROUCH, left + 5 * unit, bottom - 5 * unit, 5 * unit);
        placeStickAtRest();

        place(START, right - 4.5f * unit, bottom - 47.5f * unit, 4.5f * unit);
        place(ZOOM, right - 13.9f * unit, bottom - 42.7f * unit, 5 * unit);
        place(NEXT, right - 23 * unit, bottom - 47.5f * unit, 4.5f * unit);
        place(FIRE, right - 7 * unit, bottom - 32 * unit, 7 * unit);
        place(GRENADE, right - 21 * unit, bottom - 32 * unit, 6 * unit);
        place(Y, right - 13.5f * unit, bottom - 19 * unit, 5 * unit);
        place(X, right - 22 * unit, bottom - 12 * unit, 5 * unit);
        place(B, right - 5 * unit, bottom - 12 * unit, 5 * unit);
        place(A, right - 13.5f * unit, bottom - 5 * unit, 5 * unit);
        place(LOOK, right - 39 * unit, bottom - 18 * unit, 9 * unit);
        return unit;
    }

    private static float within(float value, float least, float most) {
        return Math.max(least, Math.min(value, most));
    }

    // Place the stick's circle as near to the finger as it can be without covering a button. It has two regions: beside the
    // buttons, and below the arrows.
    private void placeCircle(float x, float y) {
        float lowest = bottom - STICK_RADIUS * unit;
        float besideX = Math.max(x, left + BESIDE_BUTTONS * unit);
        float besideY = within(y, top + STICK_RADIUS * unit, lowest);
        float belowX = Math.max(x, left + STICK_X * unit);
        float belowY = within(y, places[DOWN].y + BELOW_DOWN * unit, lowest);
        boolean beside = Math.hypot(besideX - x, besideY - y) < Math.hypot(belowX - x, belowY - y);
        circleX = beside ? besideX : belowX;
        circleY = beside ? besideY : belowY;
    }

    // Return the index of the control at a point.
    // Buttons take priority. Anywhere else, the left half moves and the right half looks.
    int hit(float x, float y) {
        for (int i = 0; i < MOVE; i++)
            if (places[i].contains(x, y))
                return i;
        return x < middle ? MOVE : LOOK;
    }

    // Returns whether a finger on this control turns the view. It can keep aiming while it holds either trigger.
    private boolean looks(Place p) {
        return p == places[LOOK] || p == places[GRENADE] || p == places[FIRE];
    }

    // Returns whether any finger is on such a control now.
    private boolean looking() {
        return places[LOOK].owner >= 0 || places[GRENADE].owner >= 0 || places[FIRE].owner >= 0;
    }

    // Give a new finger the control under it. If another finger holds that control, the new one does nothing.
    // The center of the movement stick goes to where its finger comes down.
    void down(int id, float x, float y, long now) {
        int index = hit(x, y);
        Place p = places[index];
        if (p.owner >= 0 || (fingers & (1 << id)) != 0)
            return;
        fingers |= 1 << id;
        p.owner = id;
        p.lastX = x;
        p.lastY = y;
        if (looks(p))
            flicked = false;
        if (index == MOVE) {
            p.x = x;
            p.y = y;
            placeCircle(x, y);
        } else if (index < MOVE) {
            // A finger still on the button holds it past this deadline.
            p.until = now + SHORTEST_PRESS_MS;
        }
    }

    // Return true if a finger that holds a control is not on the screen any more.
    // present has a bit for each finger that is, by the finger's ID.
    boolean missing(int present) {
        return (fingers & ~present) != 0;
    }

    void move(int id, float x, float y) {
        for (int i = 0; i < places.length; i++) {
            Place p = places[i];
            if (p.owner != id)
                continue;
            if (looks(p)) {
                dx += x - p.lastX;
                dy += y - p.lastY;
            } else if (i == MOVE) {
                pad.stick(Pad.LEFT_X, (x - p.x) / p.radius);
                pad.stick(Pad.LEFT_Y, (y - p.y) / p.radius);
            }
            p.lastX = x;
            p.lastY = y;
            return;
        }
    }

    // A finger lifts, or Android takes it back (canceled), as it does with a palm.
    // Let go of the control that a finger holds. A short tap still counts until its deadline, unless it was canceled.
    void up(int id, boolean canceled) {
        fingers &= ~(1 << id);
        for (Place p : places) {
            if (p.owner == id) {
                p.owner = -1;
                if (canceled)
                    p.until = 0;
                if (p == places[MOVE])
                    placeStickAtRest();
                // A finger that leaves Look has flicked, even beside one that only fires. One that leaves a trigger has
                // not while another finger may still turn the view.
                if (looks(p))
                    flicked = !canceled && (p == places[LOOK] || !looking());
            }
        }
    }

    // Convert drag speed to right-stick position. At the usual camera speed each axis reaches
    // full deflection at 80 mm/s, whatever the screen's size and density, even on a scaled-down layout.
    // The game turns no faster than that. A flick is a finger that lifts while its drag asks for more.
    // Above the usual speed the view then keeps turning for a moment, or until a finger comes down to look.
    void sample(float seconds) {
        float travel = pixelsPerMm * 80 / speed * seconds;
        float x = yaw.push(dx / travel, seconds, speed, flicked);
        float y = pitch.push(dy / travel, seconds, speed, flicked);
        pad.look(x, y);
        turning = x != 0 || y != 0;
        flicked = flicked && (yaw.rest != 0 || pitch.rest != 0);
        dx = dy = 0;
    }

    // Return true if the timer needs another sample. Keep it running while
    // a finger holds Look or either trigger, until the last drag returns
    // to neutral and until every short tap expires. Times are in milliseconds.
    boolean needsSample(long now) {
        if (looking() || turning || dx != 0 || dy != 0)
            return true;
        for (Place p : places)
            if (p.owner < 0 && p.until > now)
                return true;
        return false;
    }

    // Return the current pad state with short taps held until their deadlines.
    // The next snapshot overwrites the returned array.
    int[] snapshot(long now) {
        for (int i = 0; i < MOVE; i++) {
            Place p = places[i];
            pad.key(i, p.owner >= 0 || now < p.until);
        }
        return pad.snapshot();
    }

    void cancel() {
        for (Place p : places) {
            p.owner = -1;
            p.until = 0;
        }
        fingers = 0;
        turning = false;
        dx = dy = 0;
        yaw.rest = pitch.rest = 0;
        flicked = false;
        placeStickAtRest();
        pad.look(0, 0);
    }

    // Put the stick in the middle, and its place back to where it is without a finger. The hint where to drag lies there.
    private void placeStickAtRest() {
        place(MOVE, left + STICK_X * unit, bottom - STICK_Y * unit, STICK_RADIUS * unit);
        placeCircle(places[MOVE].x, places[MOVE].y);
        pad.stick(Pad.LEFT_X, 0);
        pad.stick(Pad.LEFT_Y, 0);
    }
}
