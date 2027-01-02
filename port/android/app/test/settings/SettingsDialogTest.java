// Both taps on Settings reach Main before its dialog gets focus.
package io.github.kirklandsig.halo2port;

import android.app.Activity;
import android.app.AlertDialog;
import android.widget.CheckBox;
import java.util.HashMap;

public class SettingsDialogTest {
    public static void main(String[] args) {
        for (boolean keep : new boolean[]{true, false}) {
            SettingsPage page = new SettingsPage(new Activity(), Preferences.in(new HashMap<>()));
            page.show();
            AlertDialog first = AlertDialog.latest;
            page.show();
            if (AlertDialog.latest != first)
                AlertDialog.latest.cancel();
            first.view.<CheckBox>findViewById(R.id.tap_to_crouch).setChecked(true);
            if (keep)
                first.ok();
            else
                first.cancel();
            assert AlertDialog.latest == first && !first.isShowing();
            assert TouchLayout.read(page.touchForPlay()).tapToHold(Touch.CROUCH) == keep;
            page.show();
            assert AlertDialog.latest != first;
            assert AlertDialog.latest.view.<CheckBox>findViewById(R.id.tap_to_crouch).isChecked() == keep;
            AlertDialog.latest.cancel();
        }
        System.out.println("PASS Settings opens once on two taps, Cancel discards the tick and OK keeps it");
    }
}
