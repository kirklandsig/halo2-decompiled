// Show the app's settings over the first page and keep what the player chooses.
// The game gets them at its next start.
package io.github.kirklandsig.halo2port;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.view.View;
import android.widget.*;

final class SettingsPage {
    private static final String TILT_MODE = "tilt";
    private static final String TILT_SPEED = "tilt-speed";
    private static final String INVERT_HORIZONTAL = "tilt-invert-horizontal";
    private static final String INVERT_VERTICAL = "tilt-invert-vertical";

    private final Activity activity;
    private final SharedPreferences preferences;

    SettingsPage(Activity activity, SharedPreferences preferences) {
        this.activity = activity;
        this.preferences = preferences;
    }

    // The settings for the game's start, names and values by turns. Empty until the player has saved this page once.
    String[] forGame() {
        return preferences.contains(TILT_MODE) ? tilt().settings() : new String[0];
    }

    // What the player chose, for the report. The game's own line about it is soon pushed out of the short log.
    String forReport() {
        return tilt().words();
    }

    private TiltChoice tilt() {
        TiltChoice choice = new TiltChoice();
        choice.mode = preferences.getInt(TILT_MODE, choice.mode);
        choice.speed = preferences.getInt(TILT_SPEED, choice.speed);
        choice.invertHorizontal = preferences.getBoolean(INVERT_HORIZONTAL, false);
        choice.invertVertical = preferences.getBoolean(INVERT_VERTICAL, false);
        return choice;
    }

    void keep(TiltChoice choice) {
        preferences.edit().putInt(TILT_MODE, choice.mode).putInt(TILT_SPEED, choice.speed)
                .putBoolean(INVERT_HORIZONTAL, choice.invertHorizontal)
                .putBoolean(INVERT_VERTICAL, choice.invertVertical).apply();
    }

    // Opens the page. Only OK keeps the changes. Without a gyroscope the page says so and offers no choice.
    void show() {
        View page = activity.getLayoutInflater().inflate(R.layout.settings, null);
        AlertDialog.Builder dialog = new AlertDialog.Builder(activity).setTitle(R.string.settings).setView(page);
        if (activity.getSystemService(SensorManager.class).getDefaultSensor(Sensor.TYPE_GYROSCOPE) == null) {
            page.findViewById(R.id.tilt_choices).setVisibility(View.GONE);
            page.findViewById(R.id.tilt_missing).setVisibility(View.VISIBLE);
            dialog.setPositiveButton(android.R.string.ok, null).show();
            return;
        }
        TiltChoice choice = tilt();
        RadioGroup modes = page.findViewById(R.id.tilt_modes);
        modes.check(modes.getChildAt(choice.mode).getId());
        CheckBox horizontal = page.findViewById(R.id.tilt_invert_horizontal);
        CheckBox vertical = page.findViewById(R.id.tilt_invert_vertical);
        horizontal.setChecked(choice.invertHorizontal);
        vertical.setChecked(choice.invertVertical);
        followSpeed(page, choice);
        dialog.setNegativeButton(R.string.cancel, null).setPositiveButton(android.R.string.ok, (shown, which) -> {
            choice.mode = modes.indexOfChild(modes.findViewById(modes.getCheckedRadioButtonId()));
            choice.invertHorizontal = horizontal.isChecked();
            choice.invertVertical = vertical.isChecked();
            keep(choice);
        }).show();
    }

    // Puts the slider at the chosen speed. As it moves, the choice and the number above it follow.
    private void followSpeed(View page, TiltChoice choice) {
        TextView number = page.findViewById(R.id.tilt_speed_text);
        SeekBar slider = page.findViewById(R.id.tilt_speed);
        number.setText(activity.getString(R.string.tilt_speed, choice.speedText()));
        slider.setProgress(choice.speed);
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar bar, int progress, boolean player) {
                choice.speed = progress;
                number.setText(activity.getString(R.string.tilt_speed, choice.speedText()));
            }

            public void onStartTrackingTouch(SeekBar bar) {}
            public void onStopTrackingTouch(SeekBar bar) {}
        });
    }
}
