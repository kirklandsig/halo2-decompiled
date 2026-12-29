// The page "Arrange the touch buttons": the controls on the whole screen as in play (ArrangeView), and a few keys in its
// middle. The settings page opens it with the layout and picture shape the player has chosen, and gets the new layout
// back when the player taps Done.
package io.github.kirklandsig.halo2port;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.view.*;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.TextView;

import static io.github.kirklandsig.halo2port.Touch.MOVE;

public final class ArrangePage extends Activity {
    static final String LAYOUT = "layout";      // a layout as TouchLayout.text() gives it, in both directions
    private static final String WIDE = "wide", STRETCHED = "stretched";

    private ArrangeView view;
    private String[] names;     // Button names by their numbers in Touch. The stick has a separate name.

    // Return the intent that previews this layout over the chosen picture shape and counter positions.
    // If the player keeps the layout, the page returns RESULT_OK and an intent with the new layout as LAYOUT.
    static Intent intent(Context context, String layout, PictureChoice picture) {
        return new Intent(context, ArrangePage.class).putExtra(LAYOUT, layout).putExtra(WIDE, picture.wide)
                .putExtra(STRETCHED, picture.stretched);
    }

    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setDecorFitsSystemWindows(false);
        setContentView(R.layout.arrange);
        PictureChoice picture = new PictureChoice();
        picture.wide = getIntent().getBooleanExtra(WIDE, false);
        picture.stretched = getIntent().getBooleanExtra(STRETCHED, false);
        names = TouchPicture.singleLineLabels(getResources());
        String layout = state == null ? opened() : state.getString(LAYOUT);
        view = new ArrangeView(this, TouchLayout.read(layout), picture, findViewById(R.id.arrange_keys), this::describe);
        ((FrameLayout)findViewById(R.id.arrange_screen)).addView(view, 0);
        onTap(R.id.smaller, () -> view.resize(-1));
        onTap(R.id.larger, () -> view.resize(1));
        onTap(R.id.all_smaller, () -> view.resizeAll(-1));
        onTap(R.id.all_larger, () -> view.resizeAll(1));
        onTap(R.id.toggle_button, view::toggleButton);
        onTap(R.id.tap_to_hold, view::toggleHold);
        onTap(R.id.arrange_reset, view::reset);
        onTap(R.id.arrange_done, this::keep);
        describe();
    }

    private void onTap(int key, Runnable action) { findViewById(key).setOnClickListener(tapped -> action.run()); }

    // The layout with which the page was opened.
    private String opened() { return getIntent().getStringExtra(LAYOUT); }

    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused)
            TouchPicture.hideSystemBars(getWindow());
    }

    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putString(LAYOUT, view.layout().text());
    }

    private String name(int control) {
        return control == MOVE ? getString(R.string.stick) : names[control];
    }

    // Write the sizes, and which controls lie over each other.
    private void describe() {
        int marked = view.marked();
        this.<TextView>findViewById(R.id.marked_size).setText(marked < 0 ? getString(R.string.none_marked) :
                getString(R.string.size, name(marked), view.layout().size(marked)));
        this.<Button>findViewById(R.id.smaller).setEnabled(marked >= 0);
        this.<Button>findViewById(R.id.larger).setEnabled(marked >= 0);
        Button toggle = findViewById(R.id.toggle_button);
        toggle.setEnabled(TouchLayout.canHide(marked));
        toggle.setText(view.layout().hidden(marked) ? R.string.show_button : R.string.hide_button);
        Button hold = findViewById(R.id.tap_to_hold);
        hold.setVisibility(TouchLayout.canHold(marked) ? View.VISIBLE : View.GONE);
        hold.setText(view.layout().tapToHold(marked) ? R.string.hold_on : R.string.hold_off);
        this.<TextView>findViewById(R.id.all_size).setText(getString(R.string.size, getString(R.string.all),
                view.layout().sizeOfAll()));
        StringBuilder covered = new StringBuilder();
        boolean[] covers = view.covered();
        for (int i = 0; i < covers.length; i++)
            if (covers[i])
                covered.append(covered.length() == 0 ? "" : ", ").append(name(i));
        TextView warning = findViewById(R.id.covered);
        warning.setText(getString(R.string.covered, covered));
        warning.setVisibility(covered.length() == 0 ? View.GONE : View.VISIBLE);
    }

    // Close the page and give the layout back.
    private void keep() {
        setResult(RESULT_OK, new Intent().putExtra(LAYOUT, view.layout().text()));
        finish();
    }

    // Leave the page. A swipe from the edge of the screen can be meant for a button there, so ask first if anything has
    // changed.
    public void onBackPressed() {
        if (view.layout().text().equals(opened()))
            finish();
        else
            new AlertDialog.Builder(this).setMessage(R.string.arrange_leave)
                    .setPositiveButton(R.string.arrange_keep, (dialog, which) -> keep())
                    .setNegativeButton(R.string.arrange_drop, (dialog, which) -> finish()).show();
    }
}
