// The page "Controller buttons": a line for each button of the console's, with the one of the player's controller that
// stands for it. The player taps a line and presses the button that they want for it. Every change is kept at once.
// The page can be used by touch or with the controller, and Android's own Back leaves it at any time.
package io.github.kirklandsig.halo2port;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.content.res.Resources;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class ButtonsPage extends AlertDialog {
    private static final String BUTTONS = "controller-buttons";
    // A trigger that is an axis counts as pulled from half way on, and as let go below a third.
    private static final float PULLED = 1 / 2f, LET_GO = 1 / 3f;

    private final SharedPreferences preferences;
    private final ButtonChoice choice;
    private final Button[] lines = new Button[ConsoleButton.values().length];
    private ConsoleButton waiting;      // The button whose line waits for a press, or null.
    // The triggers that the page saw let go and not pulled since, each as its controller's number and its button.
    private final Set<List<Integer>> letGo = new HashSet<>();

    // What the player chose before, or the buttons of the start.
    static ButtonChoice saved(SharedPreferences preferences) {
        return ButtonChoice.read(preferences.getString(BUTTONS, null));
    }

    ButtonsPage(Context context, SharedPreferences preferences) {
        super(context);
        this.preferences = preferences;
        choice = saved(preferences);
        View page = getLayoutInflater().inflate(R.layout.controller_buttons, null);
        LinearLayout list = page.findViewById(R.id.console_buttons);
        for (ConsoleButton one : ConsoleButton.values()) {
            Button line = (Button)getLayoutInflater().inflate(R.layout.button_line, list, false);
            line.setOnClickListener(v -> waitFor(waiting == one ? null : one));
            list.addView(line);
            lines[one.ordinal()] = line;
        }
        page.findViewById(R.id.default_buttons).setOnClickListener(v -> {
            choice.reset();
            keep();
        });
        setTitle(R.string.controller_buttons);
        setView(page);
        setButton(BUTTON_POSITIVE, getContext().getString(android.R.string.ok), (DialogInterface.OnClickListener)null);
        waitFor(null);
    }

    // Lets one line wait for a press, or none, and writes all lines anew.
    private void waitFor(ConsoleButton wanted) {
        waiting = wanted;
        String[] names = getContext().getResources().getStringArray(R.array.console_buttons);
        for (ConsoleButton one : ConsoleButton.values())
            lines[one.ordinal()].setText(getContext().getString(R.string.button_line, names[one.ordinal()],
                    one == waiting ? getContext().getString(R.string.press_button) : name(choice.button(one))));
    }

    // The name of a button of the controller, as the page shows it.
    private String name(int button) {
        Resources texts = getContext().getResources();
        return ButtonChoice.hasName(button) ?
                texts.getStringArray(R.array.controller_buttons)[ButtonChoice.nameIndex(button)] :
                getContext().getString(R.string.numbered_button, ButtonChoice.number(button));
    }

    // Saves the choice as it is now and shows it.
    private void keep() {
        preferences.edit().putString(BUTTONS, choice.text()).apply();
        waitFor(null);
    }

    // Gives the waiting line the button that the player has pressed.
    private void take(int button) {
        choice.set(waiting, button);
        keep();
    }

    // Gives the waiting line the button that a controller's key stands for. While a line waits, this page keeps every
    // event of a controller's button, repeats and releases too. Once the line has its answer, what follows goes on to
    // Android, which does nothing with a release alone. All other keys go to Android, and the phone's own Back closes the page.
    public boolean dispatchKeyEvent(KeyEvent event) {
        int button = Pads.button(event);
        if (waiting == null || !ButtonChoice.isButton(button) || !Pads.controller(event.getDevice()))
            return super.dispatchKeyEvent(event);
        if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0)
            take(button);
        return true;
    }

    // Checks both trigger axes for a pull that answers the waiting line.
    // Returns true and keeps the whole event if either trigger answers, even if a stick also moves.
    // Otherwise passes the event to Android and returns its result.
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        InputDevice device = event.getDevice();
        if (!event.isFromSource(InputDevice.SOURCE_JOYSTICK) || !Pads.controller(device))
            return super.dispatchGenericMotionEvent(event);
        boolean left = answers(device.getId(), ButtonChoice.BUTTON_L2, Pads.leftTrigger(device, event));
        boolean right = answers(device.getId(), ButtonChoice.BUTTON_R2, Pads.rightTrigger(device, event));
        return left || right || super.dispatchGenericMotionEvent(event);
    }

    // Returns true if a new pull of this trigger answers the waiting line.
    // The pull ranges from 0 to 1. The page must see this trigger released before it accepts a pull.
    // A pull counts as used even when no line waits. A trigger held when the page opens or when
    // the player taps a line must be released before it can answer.
    private boolean answers(int controller, int trigger, float place) {
        List<Integer> which = List.of(controller, trigger);
        if (place < LET_GO)
            letGo.add(which);
        if (place < PULLED)
            return false;
        boolean wasReleased = letGo.remove(which);      // Also while no line waits: this pull is over for the next one.
        if (!wasReleased || waiting == null)
            return false;
        take(trigger);
        return true;
    }
}
