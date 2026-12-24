package io.github.kirklandsig.halo2port;

// Keys and axes can describe the same control. Releasing one source
// must leave the other intact.
final class Pad {
    private int keys, hat;
    private final int[] axes = new int[6];
    private final int[] words = new int[13];

    void key(int bit, boolean down) {
        if (down)
            keys |= 1 << bit;
        else
            keys &= ~(1 << bit);
    }

    void direction(float x, float y) {
        hat = (y < -.5f ? 1 : y > .5f ? 2 : 0) | (x < -.5f ? 4 : x > .5f ? 8 : 0);
    }

    void stick(int index, float value, float flat) {
        float magnitude = Math.abs(value);
        float zone = Math.max(.08f, flat);
        float scaled = magnitude <= zone ? 0 : Math.min(1, (magnitude - zone) / (1 - zone));
        if (index == 1 || index == 3)
            value = -value;
        axes[index] = Math.round(scaled * (value < 0 ? -32768 : 32767));
    }

    void trigger(int index, float value) {
        axes[4 + index] = Math.round(255 * Math.max(0, Math.min(1, value)));
    }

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
