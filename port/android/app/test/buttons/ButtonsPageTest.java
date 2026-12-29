// Use the page of the controller's buttons with made-up taps, keys and triggers.
// The window, its parts and the controllers are stand-ins. The page and the choice behind it are the app's own.
package io.github.kirklandsig.halo2port;

import android.content.Context;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.widget.Button;
import java.util.HashMap;
import java.util.Map;

import static android.view.KeyEvent.*;
import static android.view.MotionEvent.*;
import static io.github.kirklandsig.halo2port.ButtonChoice.*;

public class ButtonsPageTest {
    private static final int CONTROLLER = 0, SECOND_CONTROLLER = 1, PHONE = -1;
    private static final String SAVED = "controller-buttons";
    private final Map<String, Object> values = new HashMap<>();
    private ButtonsPage page = open();

    // The page as the player opens it, with what was saved before.
    private ButtonsPage open() {
        ButtonsPage opened = new ButtonsPage(new Context(), Preferences.in(values));
        opened.show();
        return opened;
    }

    private Button line(ConsoleButton wanted) {
        ViewGroup list = page.view.findViewById(R.id.console_buttons);
        assert list.children.size() == ConsoleButton.values().length;
        return (Button)list.children.get(wanted.ordinal());
    }

    private boolean waits(ConsoleButton wanted) {
        return line(wanted).text.contains("text " + R.string.press_button);
    }

    // Returns true if the line shows this named controller button. The stand-in numbers the names from A, starting at zero.
    private boolean shows(ConsoleButton wanted, int button) {
        return line(wanted).text.endsWith("name " + (button - BUTTON_A) + "]");
    }

    // Whether A shows the controller's B and B its A.
    private boolean showsSwappedAB() {
        return shows(ConsoleButton.A, BUTTON_B) && shows(ConsoleButton.B, BUTTON_A);
    }

    // Press and release a key on the open page. Return whether the page kept the press to itself.
    private boolean press(int device, int code) {
        assert page.isShowing();
        int before = page.passedOn;
        page.dispatchKeyEvent(new KeyEvent(device, KeyEvent.ACTION_DOWN, code));
        boolean kept = page.passedOn == before;
        assert page.isShowing();
        page.dispatchKeyEvent(new KeyEvent(device, KeyEvent.ACTION_UP, code));
        return kept;
    }

    // Say how far both triggers of a controller are pulled now. Return whether the page took that for an answer.
    private boolean pull(int controller, float left, float right) {
        assert page.isShowing();
        return page.dispatchGenericMotionEvent(new MotionEvent(controller).with(AXIS_BRAKE, left).with(AXIS_GAS, right));
    }

    // Check the saved text. It has each of the console's buttons that the player changed, with Android's code for the
    // button that stands for it now (ButtonChoice.text).
    private void saved(String text) {
        assert values.get(SAVED).equals(text) : values;
        assert ButtonsPage.saved(Preferences.in(values)).text().equals(text);
    }

    private void restoreDefaults() {
        page.view.findViewById(R.id.default_buttons).tap();
        saved("");
    }

    private void chooses() {
        assert !press(CONTROLLER, BUTTON_X) && values.isEmpty();
        line(ConsoleButton.A).tap();
        assert waits(ConsoleButton.A) && !waits(ConsoleButton.B);
        assert press(CONTROLLER, BUTTON_B) && !waits(ConsoleButton.A) && page.isShowing();
        saved("A=97 B=96");
        assert showsSwappedAB();
        // What the player chose is there when the page opens again.
        page = open();
        assert showsSwappedAB();
        line(ConsoleButton.WHITE).tap();
        assert press(CONTROLLER, BUTTON_16);
        saved("A=97 B=96 WHITE=203");
        restoreDefaults();
        System.out.println("PASS a tap and a press change a line, kept at once, and Restore default buttons brings all back");
    }

    private void triggers() {
        line(ConsoleButton.BLACK).tap();
        assert !pull(CONTROLLER, .3f, 0) && waits(ConsoleButton.BLACK);
        assert pull(CONTROLLER, .7f, 0);
        saved("BLACK=104 LEFT_TRIGGER=103");
        // Some controllers send a key event after the trigger axis event, when no row is waiting for a key.
        assert !press(CONTROLLER, BUTTON_L2);
        line(ConsoleButton.X).tap();
        assert press(CONTROLLER, BUTTON_R2);
        saved("X=105 BLACK=104 LEFT_TRIGGER=103 RIGHT_TRIGGER=99");
        restoreDefaults();
        System.out.println("PASS a trigger answers as an axis and as a key");
    }

    // A trigger that is down when a line begins to wait has to be let go before it can answer.
    private void heldTriggers() {
        // Both triggers of the first controller are held before the page opens. Its first events show neither at rest.
        page = open();
        line(ConsoleButton.Y).tap();
        assert !pull(CONTROLLER, .8f, .8f) && !pull(CONTROLLER, 1, .9f);
        // The other controller's triggers are at rest, which says nothing about those that are held.
        assert !pull(SECOND_CONTROLLER, 0, 0) && !pull(CONTROLLER, .9f, 1);
        // One is let go and the other still held. A finger that trembles at half way does not let go.
        assert !pull(CONTROLLER, 0, 1) && !pull(CONTROLLER, 0, .45f) && !pull(CONTROLLER, 0, .55f);
        assert waits(ConsoleButton.Y);
        assert pull(CONTROLLER, .8f, 1);
        saved("Y=104 LEFT_TRIGGER=100");

        // Now both are held again, and the second controller answers with a trigger of its own.
        line(ConsoleButton.X).tap();
        assert !pull(CONTROLLER, 1, 1) && waits(ConsoleButton.X);
        assert pull(SECOND_CONTROLLER, 0, 1);
        saved("X=105 Y=104 LEFT_TRIGGER=100 RIGHT_TRIGGER=99");
        line(ConsoleButton.A).tap();
        assert !pull(CONTROLLER, 1, 1) && !pull(SECOND_CONTROLLER, 0, 1) && waits(ConsoleButton.A);

        // A trigger that is a key and held sends its press again and again.
        KeyEvent held = new KeyEvent(SECOND_CONTROLLER, KeyEvent.ACTION_DOWN, BUTTON_L2);
        held.repeats = 1;
        page.dispatchKeyEvent(held);
        assert waits(ConsoleButton.A);
        restoreDefaults();
        System.out.println("PASS a held trigger is no answer: two controllers, both triggers, before the page opened and as a key");
    }

    private void leaves() {
        line(ConsoleButton.B).tap();
        // The page passes direction keys and the phone's own buttons to Android.
        // Neither answers the waiting line.
        assert !press(CONTROLLER, KEYCODE_DPAD_DOWN) && !press(PHONE, BUTTON_A) && waits(ConsoleButton.B);
        // The controller's Back answers the waiting line and leaves the page open.
        // Pads.button treats it as Select, so the saved code is 109.
        assert press(CONTROLLER, KEYCODE_BACK) && page.isShowing() && !waits(ConsoleButton.B);
        saved("B=109 BACK=97");
        // A second tap ends the waiting, and then the same button leaves.
        line(ConsoleButton.B).tap();
        line(ConsoleButton.B).tap();
        assert !waits(ConsoleButton.B) && page.isShowing();
        assert !press(CONTROLLER, KEYCODE_BACK) && !page.isShowing();

        page = open();
        line(ConsoleButton.B).tap();
        assert waits(ConsoleButton.B) && !press(PHONE, KEYCODE_BACK) && !page.isShowing();
        page = open();
        assert !waits(ConsoleButton.B) && !press(PHONE, KEYCODE_BACK) && !page.isShowing();
        saved("B=109 BACK=97");
        System.out.println("PASS the phone's Back leaves the page at any time, the controller's when no line waits");
    }

    public static void main(String[] args) {
        ButtonsPageTest test = new ButtonsPageTest();
        test.chooses();
        test.triggers();
        test.heldTriggers();
        test.leaves();
    }
}
