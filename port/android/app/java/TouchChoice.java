// Touch uses these choices for looking around by stick or direct drag, firing both weapons, crouching and double tapping.
// Fire both sends a touch flag in the pad snapshot so mouse_look.cpp copies Fire onto the offhand weapon.
package io.github.kirklandsig.halo2port;

import java.util.StringJoiner;

import static io.github.kirklandsig.halo2port.Touch.Action;

final class TouchChoice {
    // The speeds that the slider on the Settings page offers, in tenths. The usual one is in the middle.
    static final int[] SPEEDS = {2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15, 20, 25, 30, 40, 50, 60};
    static final int USUAL = 10;

    int speed = USUAL, vertical = USUAL;
    boolean direct;
    boolean tapToCrouch, fireBoth;
    Action left = Action.NOTHING, right = Action.NOTHING;

    // Returns the index of the first speed in SPEEDS at least as fast as the saved speed.
    // If the saved speed exceeds them all, returns the last index.
    int place() {
        int place = 0;
        while (place < SPEEDS.length - 1 && SPEEDS[place] < speed)
            place++;
        return place;
    }

    // The speed as the page and the report show it.
    String speedText() {
        return TiltChoice.tenthsText(speed);
    }

    // The choices in words for the report. Leave out each one that is still at its usual setting.
    String words() {
        StringJoiner lines = new StringJoiner("\n");
        if (speed != USUAL)
            lines.add("camera speed by touch " + speedText());
        if (direct)
            lines.add("drag turns the view directly");
        if (vertical != USUAL)
            lines.add("up and down by touch " + TiltChoice.tenthsText(vertical));
        if (fireBoth) lines.add("fire both weapons with one button");
        if (tapToCrouch)
            lines.add("tap to crouch");
        if (left != Action.NOTHING)
            lines.add("double tap left: " + left);
        if (right != Action.NOTHING)
            lines.add("double tap right: " + right);
        return lines.toString();
    }
}
