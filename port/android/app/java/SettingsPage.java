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
import java.util.*;

final class SettingsPage {
    private static final String WIDE_PICTURE = "wide-picture";
    private static final String STRETCHED_PICTURE = "stretched-picture";
    private static final String SHADING = "shading";
    private static final String SLIM_CONTROLLER = "slim-controller";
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

    // The settings for the game's start, names and values by turns. A choice that the player never saved is left out.
    // The way of shading needs no check for that: ShadingChoice gives no setting while the game chooses, saved or not.
    String[] forGame() {
        List<String> settings = new ArrayList<>();
        if (preferences.contains(WIDE_PICTURE))
            Collections.addAll(settings, picture().settings());
        Collections.addAll(settings, shading().settings());
        if (preferences.contains(SLIM_CONTROLLER))
            Collections.addAll(settings, controller().settings());
        if (preferences.contains(TILT_MODE))
            Collections.addAll(settings, tilt().settings());
        return settings.toArray(new String[0]);
    }

    // What the player chose, for the report. Tilting always has a line, since the game's own line about it is soon pushed
    // out of the short log. The other choices have one each where they differ from the start.
    String forReport() {
        StringBuilder lines = new StringBuilder(tilt().words());
        for (String words : new String[] {picture().words(), shading().words(), controller().words(),
                ButtonsPage.saved(preferences).words()})
            if (!words.isEmpty())
                lines.append('\n').append(words);
        return lines.toString();
    }

    // The player's choice of controller buttons, as the game's process reads it.
    String buttons() {
        return ButtonsPage.saved(preferences).text();
    }

    private PictureChoice picture() {
        PictureChoice choice = new PictureChoice();
        choice.wide = preferences.getBoolean(WIDE_PICTURE, false);
        choice.stretched = preferences.getBoolean(STRETCHED_PICTURE, false);
        return choice;
    }

    void keep(PictureChoice choice) {
        preferences.edit().putBoolean(WIDE_PICTURE, choice.wide).putBoolean(STRETCHED_PICTURE, choice.stretched).apply();
    }

    private ShadingChoice shading() {
        ShadingChoice choice = new ShadingChoice();
        choice.way = preferences.getInt(SHADING, choice.way);
        return choice;
    }

    void keep(ShadingChoice choice) {
        preferences.edit().putInt(SHADING, choice.way).apply();
    }

    private ControllerChoice controller() {
        ControllerChoice choice = new ControllerChoice();
        choice.slim = preferences.getBoolean(SLIM_CONTROLLER, false);
        return choice;
    }

    void keep(ControllerChoice choice) {
        preferences.edit().putBoolean(SLIM_CONTROLLER, choice.slim).apply();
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

    // Opens the page. Only OK keeps the changes. The page of the controller's buttons opens over it and keeps its own.
    void show() {
        View page = activity.getLayoutInflater().inflate(R.layout.settings, null);
        Runnable keepPicture = showPicture(page);
        Runnable keepShading = showShading(page);
        Runnable keepController = showController(page);
        Runnable keepTilt = showTilt(page);
        new AlertDialog.Builder(activity).setTitle(R.string.settings).setView(page)
                .setNegativeButton(R.string.cancel, null).setPositiveButton(android.R.string.ok, (shown, which) -> {
                    keepPicture.run();
                    keepShading.run();
                    keepController.run();
                    keepTilt.run();
                }).show();
    }

    // Fills in the page's part about the picture and returns what keeps the player's changes there.
    private Runnable showPicture(View page) {
        PictureChoice choice = picture();
        CheckBox wide = page.findViewById(R.id.wide_picture);
        CheckBox stretched = page.findViewById(R.id.stretched_picture);
        wide.setChecked(choice.wide);
        stretched.setChecked(choice.stretched);
        return () -> {
            choice.wide = wide.isChecked();
            choice.stretched = stretched.isChecked();
            keep(choice);
        };
    }

    // Checks the button at this place in the group.
    private static void checkPlace(RadioGroup group, int place) {
        group.check(group.getChildAt(place).getId());
    }

    // Returns the place in the group of the button that is checked.
    private static int checkedPlace(RadioGroup group) {
        return group.indexOfChild(group.findViewById(group.getCheckedRadioButtonId()));
    }

    // Fills in the page's part about the way of drawing and returns what keeps the player's choice there.
    private Runnable showShading(View page) {
        ShadingChoice choice = shading();
        RadioGroup ways = page.findViewById(R.id.shading_ways);
        checkPlace(ways, choice.way);
        return () -> {
            choice.way = checkedPlace(ways);
            keep(choice);
        };
    }

    // Fills in the page's part about the controller and returns what keeps the choice of its pictures.
    private Runnable showController(View page) {
        ControllerChoice choice = controller();
        page.findViewById(R.id.controller_buttons).setOnClickListener(v -> new ButtonsPage(activity, preferences).show());
        CheckBox slim = page.findViewById(R.id.slim_controller);
        slim.setChecked(choice.slim);
        return () -> {
            choice.slim = slim.isChecked();
            keep(choice);
        };
    }

    // Fills in the page's part about tilting and returns what keeps the player's changes there.
    // Without a gyroscope the page says so and offers no choice.
    private Runnable showTilt(View page) {
        if (activity.getSystemService(SensorManager.class).getDefaultSensor(Sensor.TYPE_GYROSCOPE) == null) {
            page.findViewById(R.id.tilt_choices).setVisibility(View.GONE);
            page.findViewById(R.id.tilt_missing).setVisibility(View.VISIBLE);
            return () -> {};
        }
        TiltChoice choice = tilt();
        RadioGroup modes = page.findViewById(R.id.tilt_modes);
        checkPlace(modes, choice.mode);
        CheckBox horizontal = page.findViewById(R.id.tilt_invert_horizontal);
        CheckBox vertical = page.findViewById(R.id.tilt_invert_vertical);
        horizontal.setChecked(choice.invertHorizontal);
        vertical.setChecked(choice.invertVertical);
        followSpeed(page, choice);
        return () -> {
            choice.mode = checkedPlace(modes);
            choice.invertHorizontal = horizontal.isChecked();
            choice.invertVertical = vertical.isChecked();
            keep(choice);
        };
    }

    // Show the chosen tilt speed above the slider.
    private void showSpeed(TextView number, TiltChoice choice) {
        number.setText(activity.getString(R.string.tilt_speed, choice.speedText()));
    }

    // Puts the slider at the chosen speed. As it moves, the choice and the number above it follow.
    private void followSpeed(View page, TiltChoice choice) {
        TextView number = page.findViewById(R.id.tilt_speed_text);
        SeekBar slider = page.findViewById(R.id.tilt_speed);
        showSpeed(number, choice);
        slider.setProgress(choice.speed);
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar bar, int progress, boolean player) {
                choice.speed = progress;
                showSpeed(number, choice);
            }

            public void onStartTrackingTouch(SeekBar bar) {}
            public void onStopTrackingTouch(SeekBar bar) {}
        });
    }
}
