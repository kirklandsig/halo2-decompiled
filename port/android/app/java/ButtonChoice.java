// Which button of the player's controller stands for each button of the console's.
// Each of the console's always has exactly one, and no button of the controller stands for two.
package io.github.kirklandsig.halo2port;

import java.util.Arrays;
import java.util.function.Function;
import java.util.stream.Collectors;

final class ButtonChoice {
    // Android's codes for the buttons of a controller, by the names that KeyEvent gives them.
    // They are repeated here because app/test/run.sh compiles this file without the Android SDK.
    static final int BUTTON_A = 96, BUTTON_B = 97, BUTTON_X = 99, BUTTON_Y = 100;
    static final int BUTTON_L1 = 102, BUTTON_R1 = 103, BUTTON_L2 = 104, BUTTON_R2 = 105;
    static final int BUTTON_THUMBL = 106, BUTTON_THUMBR = 107, BUTTON_START = 108, BUTTON_SELECT = 109, BUTTON_MODE = 110;
    // The buttons of a controller whose layout Android does not know.
    static final int BUTTON_1 = 188, BUTTON_16 = 203;
    // The names in the report, from BUTTON_A to BUTTON_MODE.
    private static final String[] WORDS =
            {"A", "B", "C", "X", "Y", "Z", "L1", "R1", "L2", "R2", "L3", "R3", "Start", "Select", "Mode"};

    private final int[] buttons = new int[ConsoleButton.values().length];

    ButtonChoice() { reset(); }

    // Whether a key code of Android's is that of a controller's button. The directions are none of these.
    static boolean isButton(int code) {
        return code >= BUTTON_A && code <= BUTTON_MODE || code >= BUTTON_1 && code <= BUTTON_16;
    }

    // Whether a controller's button has a name of its own. The others have a number alone.
    static boolean hasName(int button) { return button <= BUTTON_MODE; }

    // The place of a button's name in a list of names from BUTTON_A to BUTTON_MODE.
    static int nameIndex(int button) { return button - BUTTON_A; }

    // The number that a player reads for a button without a name, from 1 on.
    static int number(int button) { return button - BUTTON_1 + 1; }

    // The button of the controller that stands for one of the console's.
    int button(ConsoleButton wanted) { return buttons[wanted.ordinal()]; }

    // The console's button that a button of the controller stands for, or null if it stands for none.
    ConsoleButton consoleButton(int controllerButton) {
        for (ConsoleButton one : ConsoleButton.values())
            if (button(one) == controllerButton)
                return one;
        return null;
    }

    // Lets a button of the controller stand for one of the console's. If it stood for another, the two change places.
    void set(ConsoleButton wanted, int button) {
        ConsoleButton other = consoleButton(button);
        if (other != null)
            buttons[other.ordinal()] = button(wanted);
        buttons[wanted.ordinal()] = button;
    }

    // Puts every button back to where it was before the player chose any.
    void reset() {
        for (ConsoleButton one : ConsoleButton.values())
            buttons[one.ordinal()] = one.usual;
    }

    // Joins the texts that formatButton gives for those of the console's buttons that do not have their usual button.
    private String changed(Function<ConsoleButton, String> formatButton, String between) {
        return Arrays.stream(ConsoleButton.values()).filter(one -> button(one) != one.usual).map(formatButton)
                .collect(Collectors.joining(between));
    }

    // The choice as the app saves it: each button that is not the usual one, such as "A=97 B=96". Empty if all are usual.
    String text() {
        return changed(one -> one + "=" + button(one), " ");
    }

    // Reads what text() gave. Any other text, or none, gives the usual buttons and never a part of a choice.
    static ButtonChoice read(String text) {
        ButtonChoice choice = new ButtonChoice();
        if (text == null || text.isEmpty())
            return choice;
        try {
            for (String pair : text.split(" ")) {
                String[] sides = pair.split("=");
                choice.buttons[ConsoleButton.valueOf(sides[0]).ordinal()] = Integer.parseInt(sides[1]);
            }
        } catch (IllegalArgumentException | ArrayIndexOutOfBoundsException broken) {
            return new ButtonChoice();
        }
        boolean whole = Arrays.stream(choice.buttons).filter(ButtonChoice::isButton).distinct().count() == choice.buttons.length;
        return whole && choice.text().equals(text) ? choice : new ButtonChoice();
    }

    // The choice in words, for the report that a player shares. Empty as long as every button is the usual one.
    String words() {
        String changed = changed(one -> one.word() + " is " + word(button(one)), ", ");
        return changed.isEmpty() ? "" : "controller buttons: " + changed;
    }

    // A button of the controller in the report, such as "L1" or "button 3".
    private static String word(int button) {
        return hasName(button) ? WORDS[nameIndex(button)] : "button " + number(button);
    }
}
