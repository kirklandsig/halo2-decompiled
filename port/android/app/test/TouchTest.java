// Exercise the touch layout and input without an Android display.
// Simulate timed drags and check the pad snapshots the game reads.
package io.github.kirklandsig.halo2port;

import java.util.Arrays;

import static io.github.kirklandsig.halo2port.Test.*;
import static io.github.kirklandsig.halo2port.Touch.*;

final class TouchTest {
    private static final float PIXELS_PER_MM = 480 / 25.4f;
    private static final int STICK_DEAD_ZONE = 9000;
    private static final int[] neutral = new int[TOUCH_FLAG + 1];
    static { neutral[TOUCH_FLAG] = 1; }

    private static Touch phone() {
        Touch touch = new Touch();
        touch.layout(144, 80, 2992 - 72, 1344 - 80, PIXELS_PER_MM);
        return touch;
    }

    private static void press(Touch touch, int id, int index) {
        Place p = touch.places[index];
        touch.down(id, p.x, p.y, 0);
    }

    private static void screens() {
        for (int[] phone : new int[][]{{1280, 720, 320}, {2992, 1344, 480}, {3200, 1440, 420}}) {
            for (boolean reverse : new boolean[]{false, true}) {
                float pixelsPerMm = phone[2] / 25.4f;
                float left = (reverse ? 4 : 8) * pixelsPerMm, right = phone[0] - (reverse ? 8 : 4) * pixelsPerMm;
                float top = 4 * pixelsPerMm, bottom = phone[1] - 5 * pixelsPerMm;
                Touch touch = new Touch();
                touch.layout(left, top, right, bottom, pixelsPerMm);
                for (int i = 0; i < touch.places.length; i++) {
                    Place p = touch.places[i];
                    assert touch.hit(p.x, p.y) == i;
                    if (i >= MOVE)
                        continue;
                    assert p.x - p.radius >= left - .01 && p.x + p.radius <= right + .01;
                    assert p.y - p.radius >= top - .01 && p.y + p.radius <= bottom + .01;
                    assert 2 * p.radius >= 7 * pixelsPerMm;
                    if (phone[0] == 2992 && !reverse) {
                        float bar = (2992 - 1344 * 4 / 3) / 2f;
                        assert p.x + p.radius <= bar || p.x - p.radius >= 2992 - bar;
                    }
                    for (int j = 0; j < i; j++) {
                        Place q = touch.places[j];
                        assert Math.hypot(p.x - q.x, p.y - q.y) >= p.radius + q.radius;
                    }
                }
            }
        }
        System.out.println("PASS three screen sizes, both landscapes, insets and separate targets");
    }

    private static void menus() {
        // Sample on either side of the 66 ms minimum tap in Touch.down().
        final int beforeTapEndsMs = 60, afterTapEndsMs = 70;
        for (int i = 0; i < MOVE; i++) {
            Touch touch = phone();
            press(touch, 31, i);
            int[] expected = neutral.clone();
            if (i < A)
                expected[BUTTONS] = 1 << i;
            else
                expected[A_PRESSURE + i - A] = 255;
            assert Arrays.equals(touch.snapshot(0), expected);
            touch.up(31);
            assert Arrays.equals(touch.snapshot(beforeTapEndsMs), expected);
            assert touch.needsSample(beforeTapEndsMs);
            assert Arrays.equals(touch.snapshot(afterTapEndsMs), neutral);
            assert !touch.needsSample(afterTapEndsMs);
        }
        Touch touch = phone();
        press(touch, 3, LEFT);
        press(touch, 1, A);
        touch.up(1);
        assert touch.snapshot(500)[BUTTONS] == (1 << LEFT) && touch.snapshot(500)[A_PRESSURE] == 0;
        touch.up(3);
        assert Arrays.equals(touch.snapshot(501), neutral);
        System.out.println("PASS all 16 buttons, short menu taps and held direction with A");
    }

    private static void fingers() {
        Touch touch = phone();
        touch.down(21, 600, 900, 0);
        touch.down(0, 1900, 900, 0);
        press(touch, 7, X);
        press(touch, 8, FIRE);
        touch.up(8, true);
        assert touch.snapshot(10)[X_PRESSURE] == 255 && touch.snapshot(10)[RIGHT_TRIGGER] == 0;
        assert touch.places[MOVE].owner == 21 && touch.places[LOOK].owner == 0;
        touch.move(21, 600, 600);
        touch.move(7, touch.places[A].x, touch.places[A].y);
        touch.move(0, 1920, 895);
        touch.sample(1f / 30);
        int[] state = touch.snapshot(100);
        assert state[LEFT_Y] == 32767 && state[RIGHT_X] > STICK_DEAD_ZONE && state[RIGHT_Y] > STICK_DEAD_ZONE;
        assert state[X_PRESSURE] == 255 && state[A_PRESSURE] == 0;
        touch.up(7);
        touch.sample(1f / 30);
        state = touch.snapshot(101);
        assert state[X_PRESSURE] == 0 && state[RIGHT_X] == 0 && state[RIGHT_Y] == 0;
        touch.move(21, 2000, 900);
        state = touch.snapshot(102);
        assert state[LEFT_X] == 32767 && state[LEFT_Y] == 0;
        assert !touch.missing((1 << 21) | 1);
        assert touch.missing(1);
        touch.cancel();

        for (int i = 0; i < touch.places.length; i++)
            press(touch, i, i);
        // Every control has an owner. Extra fingers must leave FIRE
        // pressed without contributing to the drag.
        for (int id = touch.places.length; id < 32; id++) {
            press(touch, id, FIRE);
            touch.move(id, 500, 800);
            touch.up(id);
        }
        touch.sample(1f / 30);
        state = touch.snapshot(100);
        assert state[BUTTONS] == 255 && state[RIGHT_TRIGGER] == 255 && state[RIGHT_X] == 0;
        touch.move(FIRE, 500, 800);
        touch.move(MOVE, 50, 800);
        touch.sample(1f / 30);
        state = touch.snapshot(101);
        assert state[RIGHT_X] == -32768 && state[LEFT_X] == -32768;
        touch.move(LOOK, 300, 200);
        touch.cancel();
        touch.move(FIRE, 500, 900);
        assert !touch.needsSample(0) && Arrays.equals(touch.snapshot(0), neutral);
        System.out.println("PASS two thumbs and X, slide, lost finger, excess fingers and cancel");
    }

    private static void handoff() {
        Touch touch = phone();
        Slots slots = new Slots(touch::cancel);
        assert slots.touch();
        for (int trigger : new int[]{GRENADE, FIRE}) {
            press(touch, 5, trigger);
            Place p = touch.places[trigger];
            touch.move(5, p.x - 10, p.y + 20);
            touch.sample(1f / 30);
            int[] state = touch.snapshot(1);
            int pressure = trigger == FIRE ? RIGHT_TRIGGER : LEFT_TRIGGER;
            assert state[pressure] == 255 && state[RIGHT_X] < -STICK_DEAD_ZONE && state[RIGHT_Y] < -STICK_DEAD_ZONE;
            assert slots.connect(9, "one") == 0 && !slots.touch();
            assert !touch.needsSample(1) && Arrays.equals(touch.snapshot(1), neutral);
            assert slots.connect(10, "two") == 1;
            slots.remove(9);
            assert slots.touch() && slots.find(10) == 1;
            touch.move(5, 100, 200);
            assert !touch.needsSample(2);
        }
        slots.remove(10);
        assert slots.connect(42, "two") == 0 && !slots.touch();
        System.out.println("PASS aim on either trigger, handoff mid-drag and player two stays put");
    }

    // Return the turn in degrees for a drag at speed mm/s, sampled at hz.
    // Feed 240 positions/s and lift before the last sample. Apply the game's
    // dead zone and the 160 degrees/s base rate for sensitivity 5.
    private static double yaw(int hz, int frames, float speed) {
        Touch touch = phone();
        touch.down(2, 1850, 800, 0);
        double degrees = 0;
        int step = 240 / hz;
        for (int frame = 1; frame <= frames; frame++) {
            for (int j = 1; j <= step; j++) {
                float distance = speed * ((frame - 1) * step + j) / 240;
                touch.move(2, 1850 + distance * PIXELS_PER_MM, 800);
            }
            if (frame == frames)
                touch.up(2);
            touch.sample(1f / hz);
            int raw = touch.snapshot(1000)[RIGHT_X];
            assert raw > STICK_DEAD_ZONE;
            degrees += 160.0 * (raw - STICK_DEAD_ZONE) / (32767 - STICK_DEAD_ZONE) / hz;
        }
        touch.sample(1f / hz);
        assert Arrays.equals(touch.snapshot(1001), neutral) && !touch.needsSample(1001);
        return degrees;
    }

    static void run() {
        screens();
        menus();
        fingers();
        handoff();
        for (int hz : new int[]{30, 60}) {
            double turn = yaw(hz, hz / 2, 40);
            assert Math.abs(turn - 40) < .01;
            assert Math.abs(yaw(hz, hz, 40) - 2 * turn) < .01;
            assert Math.abs(yaw(hz, hz / 2, 2) - 2) < .01;
            assert Math.abs(yaw(hz, hz / 2, 120) - 80) < .01;
            System.out.printf("PASS %d Hz, 20 mm in 0.5 s gives %.3f base degrees, slow drag, cap and stop%n",
                    hz, turn);
        }
    }
}
