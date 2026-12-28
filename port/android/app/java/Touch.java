// Lay out the touch controls and track one finger per control until it lifts.
// The first sixteen places follow Pad.key, including the four directions.
package io.github.kirklandsig.halo2port;

final class Touch {
    static final int UP = 0, DOWN = 1, LEFT = 2, RIGHT = 3;
    static final int START = 4, BACK = 5, CROUCH = 6, ZOOM = 7;
    static final int A = 8, B = 9, X = 10, Y = 11;
    static final int NEXT = 12, LIGHT = 13, GRENADE = 14, FIRE = 15;
    static final int MOVE = 16, LOOK = 17;

    static final class Place {
        float x, y, radius;
        int owner = -1;
        float lastX, lastY;
        long until;

        boolean contains(float px, float py) {
            float dx = px - x, dy = py - y;
            return dx * dx + dy * dy <= radius * radius;
        }
    }

    final Place[] places = new Place[LOOK + 1];
    private final Pad pad = new Pad(true);
    private float middle, pixelsPerMm;
    private float dx, dy;
    private boolean turning;
    private int fingers;

    Touch() {
        for (int i = 0; i < places.length; i++)
            places[i] = new Place();
    }

    private void place(int index, float x, float y, float radius) {
        Place p = places[index];
        p.x = x;
        p.y = y;
        p.radius = radius;
    }

    // Place controls along the safe edges. Return the pixels per layout unit.
    // A unit is one millimetre unless the 96 by 60 layout needs to shrink.
    float layout(float left, float top, float right, float bottom, float screenPixelsPerMm) {
        middle = (left + right) / 2;
        pixelsPerMm = screenPixelsPerMm;
        float unit = Math.min(screenPixelsPerMm, Math.min((right - left) / 96, (bottom - top) / 60));
        place(BACK, left + 5 * unit, top + 5 * unit, 4.5f * unit);
        place(LIGHT, left + 16 * unit, top + 5 * unit, 4.5f * unit);
        place(UP, left + 11 * unit, top + 16 * unit, 4.5f * unit);
        place(LEFT, left + 4.5f * unit, top + 23 * unit, 4.5f * unit);
        place(RIGHT, left + 17.5f * unit, top + 23 * unit, 4.5f * unit);
        place(DOWN, left + 11 * unit, top + 30 * unit, 4.5f * unit);
        place(CROUCH, left + 5 * unit, bottom - 5 * unit, 5 * unit);
        place(MOVE, left + 23 * unit, bottom - 18 * unit, 9 * unit);

        place(START, right - 5 * unit, top + 5 * unit, 4.5f * unit);
        place(NEXT, right - 16 * unit, top + 5 * unit, 4.5f * unit);
        place(ZOOM, right - 6 * unit, bottom - 45 * unit, 5 * unit);
        place(FIRE, right - 7 * unit, bottom - 32 * unit, 7 * unit);
        place(GRENADE, right - 21 * unit, bottom - 32 * unit, 6 * unit);
        place(Y, right - 13.5f * unit, bottom - 19 * unit, 5 * unit);
        place(X, right - 22 * unit, bottom - 12 * unit, 5 * unit);
        place(B, right - 5 * unit, bottom - 12 * unit, 5 * unit);
        place(A, right - 13.5f * unit, bottom - 5 * unit, 5 * unit);
        place(LOOK, right - 39 * unit, bottom - 18 * unit, 9 * unit);
        return unit;
    }

    // Buttons take priority. Anywhere else, the left half moves and the right half looks.
    int hit(float x, float y) {
        for (int i = 0; i < MOVE; i++)
            if (places[i].contains(x, y))
                return i;
        return x < middle ? MOVE : LOOK;
    }

    void down(int id, float x, float y, long now) {
        int index = hit(x, y);
        Place p = places[index];
        if (p.owner >= 0 || (fingers & (1 << id)) != 0)
            return;
        fingers |= 1 << id;
        p.owner = id;
        p.lastX = x;
        p.lastY = y;
        if (index == MOVE) {
            p.x = x;
            p.y = y;
        } else if (index < MOVE) {
            // Keep short taps down for about two frames from the first touch.
            // A finger still on the button holds it past that deadline.
            p.until = now + 66;
        }
    }

    boolean missing(int present) {
        return (fingers & ~present) != 0;
    }

    void move(int id, float x, float y) {
        for (int i = 0; i < places.length; i++) {
            Place p = places[i];
            if (p.owner != id)
                continue;
            // A finger can keep aiming while it holds either trigger.
            if (i == LOOK || i == GRENADE || i == FIRE) {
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

    void up(int id) {
        up(id, false);
    }

    void up(int id, boolean canceled) {
        fingers &= ~(1 << id);
        for (Place p : places) {
            if (p.owner == id) {
                p.owner = -1;
                if (canceled)
                    p.until = 0;
                if (p == places[MOVE])
                    centerMovement();
            }
        }
    }

    // Convert drag speed to right-stick position. Each axis reaches
    // full deflection at 80 mm/s, even on a scaled-down layout.
    void sample(float seconds) {
        float travel = pixelsPerMm * 80 * seconds;
        pad.look(dx / travel, dy / travel);
        turning = dx != 0 || dy != 0;
        dx = dy = 0;
    }

    // Return true if the timer needs another sample. Keep it running while
    // a finger holds Look or either trigger, until the last drag returns
    // to neutral and until every short tap expires. Times are in milliseconds.
    boolean needsSample(long now) {
        if (places[LOOK].owner >= 0 || places[FIRE].owner >= 0 || places[GRENADE].owner >= 0)
            return true;
        if (turning || dx != 0 || dy != 0)
            return true;
        for (Place p : places)
            if (p.owner == -1 && p.until > now)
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
        centerMovement();
        pad.look(0, 0);
    }

    private void centerMovement() {
        pad.stick(Pad.LEFT_X, 0);
        pad.stick(Pad.LEFT_Y, 0);
    }
}
