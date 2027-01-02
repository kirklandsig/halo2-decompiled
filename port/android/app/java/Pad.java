package io.github.kirklandsig.halo2port;

// Combine the keys and axes of a controller, or of the touch controls, into the state the game reads.
// A direct drag gets two additional words in the snapshot.
// Keep the keys and axes separate until snapshot() so releasing one leaves the other intact.
final class Pad {
    private static final int DEAD_ZONE = 9000;
    // The sticks' axes, for stick().
    static final int LEFT_X = 0, LEFT_Y = 1, RIGHT_X = 2, RIGHT_Y = 3;
    private static final int STICK_AXES = 4;
    // Pad.key bits 8 through 15 have a word each in snapshot() for how far they are down. Those below are only up or down.
    private static final int FIRST_PRESSURE = 8, PRESSURE_COUNT = 8;
    // Where the words of snapshot() begin: the button bits, the pressures, the sticks, the touch flag and any drag.
    private static final int BUTTONS = 0, PRESSURES = 1;
    static final int STICKS = PRESSURES + PRESSURE_COUNT, TOUCH = STICKS + STICK_AXES;
    static final int DRAG_RIGHT = TOUCH + 1, DRAG_DOWN = TOUCH + 2;
    private static final int FULL = 255, HALF = 128, THIRD = 85;

    // keys holds buttons reported as keys, including directions. hat holds the directions that some
    // controllers report as two axes. Both use the bit positions from Touch.
    private int keys, hat;
    // How far each button is down, 0 to 255, that the controller reports as a trigger's axis, by its bit in key().
    private final int[] pulls = new int[FIRST_PRESSURE + PRESSURE_COUNT];
    private final int[] axes = new int[STICK_AXES];
    private final int[] words;

    Pad(boolean touch) { this(touch, false); }

    Pad(boolean touch, boolean direct) {
        words = new int[direct ? DRAG_DOWN + 1 : TOUCH + 1];
        words[TOUCH] = touch ? 1 : 0;
    }

    void key(int bit, boolean down) {
        if (down)
            keys |= 1 << bit;
        else
            keys &= ~(1 << bit);
    }

    // Takes the directions that the controller reports as two axes, -1 to 1. Up and left are negative.
    void direction(float x, float y) {
        hat = (y < -.5f ? 1 << Touch.UP : y > .5f ? 1 << Touch.DOWN : 0) |
                (x < -.5f ? 1 << Touch.LEFT : x > .5f ? 1 << Touch.RIGHT : 0);
    }

    // Hands a stick's axis on as it is, with Y reversed. The game takes a dead zone off each axis, 9000
    // of 32767, so one here would only shorten the stick's travel. A pad that
    // drifts further than that when it is let go is no case the app looks after.
    void stick(int index, float value) {
        if (index == LEFT_Y || index == RIGHT_Y)
            value = -value;
        axes[index] = Math.round(Math.max(-1, Math.min(1, value)) * (value < 0 ? 32768 : 32767));
    }

    // Sets the right stick from a touch drag. x and y are the drag's speed to the right and down.
    // At 1 the stick goes the whole way.
    void look(float x, float y) {
        axes[RIGHT_X] = lookAxis(x);
        axes[RIGHT_Y] = lookAxis(-y);
    }

    // Return the stick's place on one axis for a drag's speed, 1 for the whole way.
    // For a nonzero drag it adds back the 9000 counts that input_gamepads.cpp
    // removes from each stick axis. This preserves slow drags.
    private static int lookAxis(float value) {
        if (value == 0)
            return 0;
        int limit = value < 0 ? 32768 : 32767;
        int magnitude = DEAD_ZONE + Math.round(Math.min(1, Math.abs(value)) * (limit - DEAD_ZONE));
        return value < 0 ? -magnitude : magnitude;
    }

    // Takes how far the player pulls a trigger, 0 to 1, for the button that the trigger stands for. The console told the
    // game how hard A, B, X, Y, white, black and its triggers were pressed, so these get it all. Start, Back and the
    // stick buttons go down half way and come up again below a third, so that a finger at rest there does not repeat them.
    void pull(int bit, float value) {
        int pulled = Math.round(FULL * Math.max(0, Math.min(1, value)));
        if (bit < FIRST_PRESSURE) {
            int threshold = pulls[bit] == 0 ? HALF : THIRD;
            pulled = pulled >= threshold ? FULL : 0;
        }
        pulls[bit] = pulled;
    }

    // Return the controller's current state as 14 words plus any drag. The next snapshot
    // overwrites the array. The native bridge copies it before returning.
    // The words hold the button bits, eight pressures, four stick axes
    // and a flag that is 1 for touch and 0 for a physical controller.
    // Touch.snapshot changes that 1 to 2 when Fire both is on.
    int[] snapshot() {
        words[BUTTONS] = hat;
        for (int bit = 0; bit < pulls.length; bit++) {
            int pressure = (keys & 1 << bit) != 0 ? FULL : pulls[bit];
            if (bit >= FIRST_PRESSURE)
                words[PRESSURES + bit - FIRST_PRESSURE] = pressure;
            else if (pressure != 0)
                words[BUTTONS] |= 1 << bit;
        }
        System.arraycopy(axes, 0, words, STICKS, STICK_AXES);
        return words;
    }
}
