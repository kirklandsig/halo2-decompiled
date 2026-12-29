// Track one finger per touch control until it lifts, and turn all that into a pad's state. TouchLayout says where the
// controls lie.
// A drag that looks around becomes a push of the right stick (sample). Above the usual camera speed a flick keeps the stick
// pushed for a moment after it (LookAxis).
// The first sixteen places follow Pad.key, including the four directions.
// Start at layOut() for the places, at down(), move() and up() for the fingers, and at snapshot() for what the game reads.
package io.github.kirklandsig.halo2port;

final class Touch {
    static final int UP = 0, DOWN = 1, LEFT = 2, RIGHT = 3;
    static final int START = 4, BACK = 5, CROUCH = 6, ZOOM = 7;
    static final int A = 8, B = 9, X = 10, Y = 11;
    static final int NEXT = 12, LIGHT = 13, GRENADE = 14, FIRE = 15;
    static final int MOVE = 16, LOOK = 17;
    // Where the circle round the stick lies apart from the buttons of the usual layout, in layout units: its middle this far
    // from the left edge, however high it is, or this far from it and this far below the middle of the arrow DOWN. The arrow
    // RIGHT reaches farthest among the left thumb's buttons, to 22 from the left edge. The circle's radius is 9.
    private static final float BESIDE_BUTTONS = 22 + 9, BELOW_ARROWS = 23, BELOW_DOWN = 7.5f;
    // A tap is held for about two of the game's frames, so that the game sees it.
    private static final int SHORTEST_PRESS_MS = 66;

    static final class Place extends TouchLayout.Spot {
        int owner = -1;         // The ID of the finger that holds the control, or -1 for none.
        float lastX, lastY;     // Where that finger was last.
        long until;             // A button counts as pressed up to this time in milliseconds, even without a finger.
    }

    // One axis of the right stick, and what a flick still has to turn there after the finger is gone.
    private static final class LookAxis {
        // The longest time that the view keeps turning after a flick, in seconds for each step of 1.0 above the usual
        // camera speed.
        private static final float FLICK_SECONDS = .2f;
        private float rest;     // in seconds of the full stick

        // Returns the stick position from -1 to 1 for a drag over the given number of seconds.
        // With no turn left over, a drag of 1 moves the stick all the way.
        // A faster drag can leave part of the turn for later.
        // While the finger stays down, it must keep the stick all the way over in the same direction
        // to keep that turn. After a flick, a drag the other way must exceed full deflection to cancel
        // the remaining turn. At exactly full deflection the two turns still add together.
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
    private final Place[] lookControls;
    // The middle of the circle that is drawn round the stick. The stick itself is where the finger came down.
    float circleX, circleY;
    private final Pad pad = new Pad(true);
    private final TouchLayout layout;
    private TouchLayout.Area area;
    private float restX, restY;     // the stick's place without a finger
    private float dx, dy;       // the drag that turns the view since the last sample, in pixels
    private boolean turning;
    private int fingers;        // a bit for each finger that holds a control, by its ID
    private final float speed;
    private final LookAxis yaw = new LookAxis(), pitch = new LookAxis();
    private boolean flicked;    // A finger has lifted and any remaining turn may continue.

    // Takes the player's camera speed, 1 for the usual one, and the layout. At 2 half the drag does the same.
    Touch(float speed, TouchLayout layout) {
        this.speed = speed;
        this.layout = layout;
        for (int i = 0; i < places.length; i++)
            places[i] = new Place();
        lookControls = new Place[]{places[LOOK], places[GRENADE], places[FIRE]};
    }

    // Lay out the controls in the free part of the screen.
    void layOut(TouchLayout.Area area) {
        this.area = area;
        layout.arrange(area, places);
        restX = places[MOVE].x;
        restY = places[MOVE].y;
        placeStickAtRest();
    }

    // Place the stick's circle near the finger. In the usual layout use the nearer
    // of two positions, beside the buttons or below the arrows. In a changed layout start at the finger and keep
    // the circle inside the left, top and bottom edges. Use the nearer usual position instead only if that avoids
    // a button overlap at the first position.
    private void placeCircle(float x, float y) {
        float radius = places[MOVE].radius, lowest = area.bottom - radius;
        float besideX = Math.max(x, area.left + BESIDE_BUTTONS * area.unit);
        float besideY = TouchLayout.within(y, area.top + radius, lowest);
        float belowX = Math.max(x, area.left + BELOW_ARROWS * area.unit);
        float belowY = TouchLayout.within(y, places[DOWN].y + BELOW_DOWN * area.unit, lowest);
        boolean beside = Math.hypot(besideX - x, besideY - y) < Math.hypot(belowX - x, belowY - y);
        circleX = beside ? besideX : belowX;
        circleY = beside ? besideY : belowY;
        float ownX = Math.max(x, area.left + radius);
        if (!layout.usual() && (offButtons(ownX, besideY) || !offButtons(circleX, circleY))) {
            circleX = ownX;
            circleY = besideY;
        }
    }

    // Returns whether the stick's circle covers no button with its middle at this point.
    private boolean offButtons(float x, float y) {
        for (int i = 0; i < MOVE; i++)
            if (Math.hypot(places[i].x - x, places[i].y - y) < places[i].radius + places[MOVE].radius)
                return false;
        return true;
    }

    // Return the index of the control at a point.
    // Buttons take priority. Anywhere else, the left half moves and the right half looks.
    int hit(float x, float y) {
        int button = TouchLayout.buttonAt(places, x, y);
        return button >= 0 ? button : x < area.middle() ? MOVE : LOOK;
    }

    // Returns whether a finger on this control turns the view. It can keep aiming while it holds either trigger.
    private boolean looks(Place p) {
        for (Place control : lookControls)
            if (control == p)
                return true;
        return false;
    }

    // Returns whether any finger is on such a control now.
    private boolean looking() {
        for (Place control : lookControls)
            if (control.owner >= 0)
                return true;
        return false;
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

    // Release the control that the finger holds. A short tap still counts until its deadline
    // unless Android cancels the touch, as it does when it detects a palm.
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
    // The game turns no faster than that. A drag beyond full deflection can leave part of the turn for later.
    // Above the usual speed the view can keep turning for a moment after the finger lifts.
    // When another finger comes down to look, the combined drag on Look and both triggers must
    // reach full deflection in the same direction on an axis to keep the remaining turn on that axis.
    void sample(float seconds) {
        float travel = area.pixelsPerMm * 80 / speed * seconds;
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
        if (area != null) {
            places[MOVE].x = restX;
            places[MOVE].y = restY;
            placeCircle(restX, restY);
        }
        pad.stick(Pad.LEFT_X, 0);
        pad.stick(Pad.LEFT_Y, 0);
    }
}
