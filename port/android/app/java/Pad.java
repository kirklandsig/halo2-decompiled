package io.github.kirklandsig.halo2port;

// Combine a controller's keys and axes into the state the game reads.
// Keep them separate until snapshot() so releasing one leaves the other intact.
final class Pad {
    private int keys, hat;
    private final int[] axes = new int[6];
    private final int[] words = new int[14];

    // The touch controls send the same state as a gamepad and say so in its last word.
    Pad(boolean touch) { words[13] = touch ? 1 : 0; }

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
        int magnitude = 9000 + Math.round(Math.min(1, Math.abs(value)) * (limit - 9000));
        return value < 0 ? -magnitude : magnitude;
    }

    void trigger(int index, float value) {
        axes[4 + index] = Math.round(255 * Math.max(0, Math.min(1, value)));
    }

    // Return the controller's current state as 14 words. The next snapshot
    // overwrites the array. JNI copies it before returning.
    // The words hold the button bits, eight pressures, four stick axes
    // and a final flag that is 1 for touch and 0 for a physical controller.
    int[] snapshot() {
        words[0] = (keys & 255) | hat;
        for (int i = 0; i < 8; i++)
            words[1 + i] = (keys & (256 << i)) != 0 ? 255 : 0;
        words[7] = Math.max(words[7], axes[4]);
        words[8] = Math.max(words[8], axes[5]);
        System.arraycopy(axes, 0, words, 9, 4);
        return words;
    }
}
