// Track one finger per touch control until it lifts, and turn all that into a pad's state. TouchLayout says where the
// controls lie.
// A drag either turns the view directly by distance (snapshot) or pushes the right stick by speed (sample).
// Above the usual speed a flick can keep that axis pushed for a moment (LookAxis).
// The first sixteen places follow Pad.key, including the four directions.
// Start at layOut() for the places, at down(), move() and up() for the fingers, and at snapshot() for what the game reads.
package io.github.kirklandsig.halo2port;

final class Touch {
    static final int UP = 0, DOWN = 1, LEFT = 2, RIGHT = 3;
    static final int START = 4, BACK = 5, CROUCH = 6, ZOOM = 7;
    static final int A = 8, B = 9, X = 10, Y = 11;
    static final int NEXT = 12, LIGHT = 13, GRENADE = 14, FIRE = 15;
    static final int MOVE = 16, LOOK = 17;
    // In TouchLayout.USUAL the right arrow reaches 22 units from the left edge. The stick needs another 9 for its radius.
    // Below the arrows its center can come as close as 23 units from the left, at least 7.5 below the center of Down.
    // Check both positions in TouchTest.stick() if you move or resize a button on the left.
    private static final float BESIDE_BUTTONS = 22 + 9, BELOW_ARROWS = 23, BELOW_DOWN = 7.5f;
    // An ordinary tap is held for at least this long unless canceled, about two game frames.
    private static final int SHORTEST_PRESS_MS = 66;

    // Only these actions are offered for a double tap. Their names travel between the two processes.
    enum Action {
        NOTHING(-1), JUMP(A), MELEE(B), RELOAD(X), WEAPON(Y), GRENADE(Touch.GRENADE),
        ZOOM(Touch.ZOOM), CROUCH(Touch.CROUCH), LIGHT(Touch.LIGHT);

        final int button;

        Action(int button) { this.button = button; }
    }

    static final class Place extends TouchLayout.Spot {
        int owner = -1;         // The ID of the finger that holds the control, or -1 for none.
        float lastX, lastY;     // Where that finger was last.
        boolean fingerPress;    // A finger on a trigger may be aiming without pressing it.
        boolean latched;        // A tap holds the button until the next tap, even after the finger lifts.
        long until;             // A button counts as pressed up to this time in milliseconds, even without a finger.
        boolean paired;         // Fire lights Grenade without taking its finger or changing its hold.

        boolean lit() { return fingerPress || latched || paired; }
    }

    // Each half watches its own free fingers. Count even a second finger that cannot take the stick
    // from the first. Neither can tap until both have lifted. A button never takes a free place.
    private final class DoubleTap {
        // Five game frames leave time to lift a thumb. A longer rest can be the start of a drag.
        private static final int TAP_MS = 160;
        // A quarter second between lifting and touching again allows a quick repeat without pairing separate touches.
        private static final int GAP_MS = 250;
        // Measure both distances in layout units before the layout shrinks to fit (Area.wantedUnit).
        private static final float DRIFT_UNITS = .35f;  // Allow a little tremor during a tap.
        private static final float APART_UNITS = 5;     // The second tap can land about a button radius away.

        private final boolean left;
        private final Action action;
        private int contacts;       // One bit per free finger on this half, including any that have dragged.
        private int finger = -1;    // The only finger that could complete this pair.
        private float startX, startY;
        private long started, lifted;
        private boolean released;

        DoubleTap(boolean left, Action action) {
            this.left = left;
            this.action = action;
        }

        void down(int id, int index, float x, float y, long now) {
            if (action == Action.NOTHING || index < MOVE || left != (x < area.screenMiddle)) {
                if (finger == id)
                    finger = -1;
                return;
            }
            contacts |= 1 << id;
            if (contacts != (1 << id)) {
                finger = -1;
                return;
            }
            // Waiting for the second lift costs up to 160 ms. A tap followed at once by a stroke
            // in the same spot now counts too. That is rare since steering usually starts with
            // a drag, without a short, still tap there first.
            if (finger == id && now - lifted <= GAP_MS
                    && Math.hypot(x - startX, y - startY) <= APART_UNITS * area.wantedUnit) {
                press(action.button, now);
                finger = -1;    // Its lift cannot start another pair.
                return;
            }
            finger = id;
            released = false;
            started = now;
            startX = x;
            startY = y;
        }

        // Once a stroke has left the starting spot it cannot become a tap by coming back.
        void move(int id, float x, float y) {
            if (finger == id && (Math.hypot(x - startX, y - startY) > DRIFT_UNITS * area.wantedUnit
                    || left != (x < area.screenMiddle) || hit(x, y) < MOVE))
                finger = -1;
        }

        // Reject a tap if its finger holds Look and has moved from the start at sample time.
        // A turn from a trigger or a previous flick says nothing about this finger.
        void sample(Place look) {
            if (finger >= 0 && finger == look.owner && (look.lastX != startX || look.lastY != startY))
                finger = -1;
        }

        void up(int id, boolean canceled) {
            contacts &= ~(1 << id);
            if (finger == id) {
                if (canceled)
                    finger = -1;
                else
                    released = true;
            }
        }

        // Only the first touch must be a tap. Overlay takes a timed snapshot on every release.
        void snapshot(long now) {
            if (!released || finger < 0)
                return;
            released = false;
            if (now - started > TAP_MS)
                finger = -1;
            else
                lifted = now;
        }

        void cancel() {
            contacts = 0;
            finger = -1;
        }
    }

    // One axis of the right stick, and what a flick still has to turn there after the finger is gone.
    private static final class LookAxis {
        // How much of a turn a flick can leave, in seconds at full deflection for each step of 1.0 above the usual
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
    private final Pad pad;
    private final TouchLayout layout;
    private final DoubleTap[] taps;
    private TouchLayout.Area area;
    private float restX, restY;     // the stick's place without a finger
    private float dx, dy;       // unsent drag in pixels
    private boolean turning;
    private int fingers;        // Includes fingers that landed on a control already taken.
    private final float speed, vertical;
    private final boolean direct;
    private final LookAxis yaw = new LookAxis(), pitch = new LookAxis();
    private boolean flicked;    // A finger has lifted and any remaining turn may continue.
    private boolean interruptedFlick;    // A new aiming finger can land and lift between samples.

    // Takes the player's camera speed, 1 for the usual one, and the layout. At 2 half the drag does the same.
    Touch(float speed, TouchLayout layout) {
        direct = layout.direct;
        pad = new Pad(true, direct);
        this.speed = speed;
        vertical = layout.vertical / 10f;
        this.layout = layout;
        taps = new DoubleTap[]{new DoubleTap(true, layout.doubleTapLeft), new DoubleTap(false, layout.doubleTapRight)};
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
            if (!places[i].hidden && Math.hypot(places[i].x - x, places[i].y - y) < places[i].radius + places[MOVE].radius)
                return false;
        return true;
    }

    // Return the control at this point. Visible buttons take priority, even outside the drag area.
    // With no button, return -1 outside that area, MOVE to the left of the layout's middle and LOOK to the right.
    int hit(float x, float y) {
        int button = TouchLayout.buttonAt(places, x, y, false);
        if (button >= 0 || !area.drags.contains(x, y))
            return button;
        return x < area.middle() ? MOVE : LOOK;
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

    // Give a new finger the control under it. A second finger cannot take it over but can affect a double tap.
    // The center of the movement stick goes to where its finger comes down.
    void down(int id, float x, float y, long now) {
        int index = hit(x, y);
        if ((fingers & (1 << id)) != 0)
            return;
        for (DoubleTap tap : taps)
            tap.down(id, index, x, y, now);
        if (index < 0)
            return;
        fingers |= 1 << id;
        Place p = places[index];
        if (p.owner >= 0)
            return;
        p.owner = id;
        p.lastX = x;
        p.lastY = y;
        if (looks(p) && flicked) {
            interruptedFlick = true;
            flicked = false;
        }
        if (index == MOVE) {
            p.x = x;
            p.y = y;
            placeCircle(x, y);
        } else if (index < MOVE) {
            press(index, now);
        }
    }

    // A hidden button can still get a short press from a double tap. Never hold it out of sight.
    // In menus the player needs ordinary presses even on buttons set to stay down in play.
    private void press(int button, long now) {
        Place place = places[button];
        if (layout.tapToHold(button) && !layout.hidden(button) && area.mayLook.getAsBoolean()) {
            place.until = 0;
            place.latched = !place.latched;
        } else {
            place.fingerPress = place.owner >= 0;
            place.until = now + SHORTEST_PRESS_MS;
        }
    }

    // Return true if a tracked finger is not on the screen any more.
    // present has a bit for each finger that is, by the finger's ID.
    boolean missing(int present) {
        return (fingers & ~present) != 0;
    }

    void move(int id, float x, float y) {
        for (DoubleTap tap : taps)
            tap.move(id, x, y);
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
        for (DoubleTap tap : taps)
            tap.up(id, canceled);
        fingers &= ~(1 << id);
        for (Place p : places) {
            if (p.owner == id) {
                p.owner = -1;
                p.fingerPress = false;
                if (canceled) {
                    p.latched = false;
                    p.until = 0;
                }
                if (p == places[MOVE])
                    placeStickAtRest();
                // Lifting from Look counts as a flick even beside a finger that only fires. Lifting from a trigger
                // counts only if no other finger can aim. A canceled lift never counts.
                if (looks(p))
                    flicked = !canceled && (p == places[LOOK] || !looking());
            }
        }
    }

    // Let go of every toggled button together. Return whether the game needs a fresh snapshot.
    boolean releaseHolds() {
        boolean changed = false;
        for (Place p : places)
            if (p.latched) {
                changed = true;
                p.latched = false;
            }
        if (changed)
            area.redraw.run();
        return changed;
    }

    private boolean holding() {
        for (Place p : places)
            if (p.latched)
                return true;
        return false;
    }

    // Check held buttons and double taps, then in stick mode convert drag speed to right-stick position.
    // At 1.0 on an axis full deflection is 80 mm/s, whatever the screen's size and density, even on a scaled-down layout.
    // The game turns no faster than that. A drag beyond full deflection can leave part of the turn for later.
    // Above 1.0 on an axis (speed sideways, speed * vertical up and down) a flick can keep turning after the finger lifts.
    // When another finger comes down to look, the combined drag on Look and both triggers must
    // reach full deflection in the same direction on an axis to keep the remaining turn on that axis.
    void sample(float seconds) {
        // A hold can outlast every finger. Check even on a still screen.
        if (holding() && !area.mayLook.getAsBoolean())
            releaseHolds();
        // Even movement within the tap tolerance can steer the view. Never count that stroke as a tap.
        for (DoubleTap tap : taps)
            tap.sample(places[LOOK]);
        if (direct)
            return;
        float travel = area.pixelsPerMm * 80 / speed * seconds;
        boolean coasting = flicked && !interruptedFlick;
        interruptedFlick = false;
        float x = yaw.push(dx / travel, seconds, speed, coasting);
        float y = pitch.push(dy * vertical / travel, seconds, speed * vertical, coasting);
        pad.look(x, y);
        turning = x != 0 || y != 0;
        flicked = flicked && (yaw.rest != 0 || pitch.rest != 0);
        dx = dy = 0;
    }

    // Keep sampling until all holds end, the last drag returns to neutral and every short tap expires.
    boolean needsSample(long now) {
        if (looking() || turning || dx != 0 || dy != 0)
            return true;
        for (Place p : places)
            if (p.latched || p.owner < 0 && p.until > now)
                return true;
        return false;
    }

    // Return the current pad state with short taps held until their deadlines.
    // Keep the full movement here. Several snapshots can precede a single read.
    // host/pads.c eases the stick when the game first reads Crouch.
    // The next snapshot overwrites the returned array.
    int[] snapshot(long now) {
        for (DoubleTap tap : taps)
            tap.snapshot(now);
        for (int i = 0; i < MOVE; i++) {
            Place p = places[i];
            if (p.latched && (!layout.tapToHold(i) || layout.hidden(i))) {
                p.latched = false;
                area.redraw.run();
            }
            pad.key(i, p.fingerPress || p.latched || now < p.until);
        }
        // Keep Grenade independent. The game copies Fire only after checking the weapons in that frame.
        int[] words = pad.snapshot();
        words[Pad.TOUCH] = layout.fireBoth ? 2 : 1;
        // Send distance on each event, including the lift. The game adds the angles between reads.
        if (direct && area != null) {
            float radiansPerPixel = (float)Math.toRadians(1.5) * speed / area.pixelsPerMm;
            words[Pad.DRAG_RIGHT] = Float.floatToRawIntBits(dx * radiansPerPixel);
            words[Pad.DRAG_DOWN] = Float.floatToRawIntBits(dy * radiansPerPixel * vertical);
            dx = dy = 0;
        }
        boolean paired = layout.fireBoth && places[FIRE].lit() && area.twoWeapons.getAsBoolean();
        if (places[GRENADE].paired != paired) {
            places[GRENADE].paired = paired;
            area.redraw.run();
        }
        return words;
    }

    void cancel() {
        for (DoubleTap tap : taps)
            tap.cancel();
        for (Place p : places) {
            p.owner = -1;
            p.fingerPress = false;
            p.paired = false;
            p.latched = false;
            p.until = 0;
        }
        fingers = 0;
        turning = false;
        dx = dy = 0;
        yaw.rest = pitch.rest = 0;
        flicked = interruptedFlick = false;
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
