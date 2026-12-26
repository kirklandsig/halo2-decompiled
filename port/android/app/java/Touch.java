// Lay out the touch controls and track each finger until it lifts.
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
    private final Pad pad = new Pad();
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

    // Pack from the two safe edges into the bars beside the picture.
    // Only shrink the controls when the two groups would run together.
    float layout(float left, float top, float right, float bottom, float mm) {
        middle = (left + right) / 2;
        pixelsPerMm = mm;
        float u = Math.min(mm, Math.min((right - left) / 96, (bottom - top) / 60));
        place(BACK, left + 5 * u, top + 5 * u, 4.5f * u);
        place(LIGHT, left + 16 * u, top + 5 * u, 4.5f * u);
        place(UP, left + 11 * u, top + 16 * u, 4.5f * u);
        place(LEFT, left + 4.5f * u, top + 23 * u, 4.5f * u);
        place(RIGHT, left + 17.5f * u, top + 23 * u, 4.5f * u);
        place(DOWN, left + 11 * u, top + 30 * u, 4.5f * u);
        place(CROUCH, left + 5 * u, bottom - 5 * u, 5 * u);
        place(MOVE, left + 23 * u, bottom - 18 * u, 9 * u);

        place(START, right - 5 * u, top + 5 * u, 4.5f * u);
        place(NEXT, right - 16 * u, top + 5 * u, 4.5f * u);
        place(ZOOM, right - 6 * u, bottom - 45 * u, 5 * u);
        place(FIRE, right - 7 * u, bottom - 32 * u, 7 * u);
        place(GRENADE, right - 21 * u, bottom - 32 * u, 6 * u);
        place(Y, right - 13.5f * u, bottom - 19 * u, 5 * u);
        place(X, right - 22 * u, bottom - 12 * u, 5 * u);
        place(B, right - 5 * u, bottom - 12 * u, 5 * u);
        place(A, right - 13.5f * u, bottom - 5 * u, 5 * u);
        place(LOOK, right - 39 * u, bottom - 18 * u, 9 * u);
        return u;
    }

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
            if (i == LOOK || i == GRENADE || i == FIRE) {
                dx += x - p.lastX;
                dy += y - p.lastY;
            } else if (i == MOVE) {
                pad.stick(0, (x - p.x) / p.radius, 0);
                pad.stick(1, (y - p.y) / p.radius, 0);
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
                if (p == places[MOVE]) {
                    pad.stick(0, 0, 0);
                    pad.stick(1, 0, 0);
                }
            }
        }
    }

    // Convert travel since the last sample to stick speed. Each axis
    // reaches full travel at 80 mm/s.
    void sample(float seconds) {
        float travel = pixelsPerMm * 80 * seconds;
        pad.look(dx / travel, dy / travel);
        turning = dx != 0 || dy != 0;
        dx = dy = 0;
    }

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
        pad.stick(0, 0, 0);
        pad.stick(1, 0, 0);
        pad.look(0, 0);
    }
}
