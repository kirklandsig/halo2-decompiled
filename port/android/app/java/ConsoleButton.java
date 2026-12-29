// The buttons of the console's controller that a player can set to other buttons, in the order in which the page lists them.
// Today's controllers have no white and no black button: the two shoulder buttons above the triggers stand for them.
package io.github.kirklandsig.halo2port;

import java.util.Locale;

import static io.github.kirklandsig.halo2port.ButtonChoice.*;

enum ConsoleButton {
    A(Touch.A, BUTTON_A), B(Touch.B, BUTTON_B), X(Touch.X, BUTTON_X), Y(Touch.Y, BUTTON_Y),
    WHITE(Touch.LIGHT, BUTTON_L1), BLACK(Touch.NEXT, BUTTON_R1),
    LEFT_TRIGGER(Touch.GRENADE, BUTTON_L2), RIGHT_TRIGGER(Touch.FIRE, BUTTON_R2),
    LEFT_STICK(Touch.CROUCH, BUTTON_THUMBL), RIGHT_STICK(Touch.ZOOM, BUTTON_THUMBR),
    START(Touch.START, BUTTON_START), BACK(Touch.BACK, BUTTON_SELECT);

    final int bit;      // The number of its bit, as Pad.key() takes it.
    final int usual;    // The button of today's controllers that stands for it until the player chooses another.

    ConsoleButton(int bit, int usual) {
        this.bit = bit;
        this.usual = usual;
    }

    // Its name in the report that a player shares, such as "A" or "left trigger".
    String word() {
        return name().length() == 1 ? name() : name().toLowerCase(Locale.ROOT).replace('_', ' ');
    }
}
