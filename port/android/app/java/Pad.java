package io.github.kirklandsig.halo2port;

// Combine a controller's keys and axes into the state the game reads.
// Keep them separate until snapshot() so releasing one leaves the other intact.
final class Pad {
    private static final int DEAD_ZONE = 9000;
    private static final int STICK_AXES = 4;
    private static final int LEFT_TRIGGER_AXIS = STICK_AXES, RIGHT_TRIGGER_AXIS = LEFT_TRIGGER_AXIS + 1;
    // Pad.key bits 8 through 15 become pressure words in bridge.c.
    private static final int FIRST_PRESSURE_BIT = 1 << 8;
    private static final int BUTTONS = 0, PRESSURES = 1, PRESSURE_COUNT = 8, LEFT_TRIGGER = 7, RIGHT_TRIGGER = 8;
    private static final int STICKS = PRESSURES + PRESSURE_COUNT, TOUCH = STICKS + STICK_AXES;

    private int keys, hat;
    private final int[] axes = new int[RIGHT_TRIGGER_AXIS + 1];
    private final int[] words = new int[TOUCH + 1];

    // The touch controls send the same state as a gamepad and say so in its last word.
    Pad(boolean touch) { words[TOUCH] = touch ? 1 : 0; }

    void key(int bit, boolean down) {
        if (down)
            keys |= 1 << bit;
        else
            keys &= ~(1 << bit);
    }

    void direction(float x, float y) {
        hat = (y < -.5f ? 1 : y > .5f ? 2 : 0) | (x < -.5f ? 4 : x > .5f ? 8 : 0);
    }

    // Hands a stick's axis on as it is, with Y reversed. Indices 0 to 3 are left X,
    // left Y, right X and right Y. The game takes a dead zone off each axis, 9000
    // of 32767, so one here would only shorten the stick's travel. A pad that
    // drifts further than that when it is let go is no case the app looks after.
    void stick(int index, float value) {
        if (index == 1 || index == 3)
            value = -value;
        axes[index] = Math.round(Math.max(-1, Math.min(1, value)) * (value < 0 ? 32768 : 32767));
    }

    void look(float x, float y) {
        axes[2] = lookAxis(x);
        axes[3] = lookAxis(-y);
    }

    // Offset touch input by the 9000 counts that input_gamepads.cpp
    // removes from each stick axis. This preserves slow drags.
    private static int lookAxis(float value) {
        if (value == 0)
            return 0;
        int limit = value < 0 ? 32768 : 32767;
        int magnitude = DEAD_ZONE + Math.round(Math.min(1, Math.abs(value)) * (limit - DEAD_ZONE));
        return value < 0 ? -magnitude : magnitude;
    }

    void trigger(int index, float value) {
        axes[LEFT_TRIGGER_AXIS + index] = Math.round(255 * Math.max(0, Math.min(1, value)));
    }

    // Return the controller's current state as 14 words. The next snapshot
    // overwrites the array. The native bridge copies it before returning.
    // The words hold the button bits, eight pressures, four stick axes
    // and a final flag that is 1 for touch and 0 for a physical controller.
    int[] snapshot() {
        words[BUTTONS] = (keys & (FIRST_PRESSURE_BIT - 1)) | hat;
        for (int i = 0; i < PRESSURE_COUNT; i++)
            words[PRESSURES + i] = (keys & (FIRST_PRESSURE_BIT << i)) != 0 ? 255 : 0;
        words[LEFT_TRIGGER] = Math.max(words[LEFT_TRIGGER], axes[LEFT_TRIGGER_AXIS]);
        words[RIGHT_TRIGGER] = Math.max(words[RIGHT_TRIGGER], axes[RIGHT_TRIGGER_AXIS]);
        System.arraycopy(axes, 0, words, STICKS, STICK_AXES);
        return words;
    }
}
