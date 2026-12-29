// Show the app's settings over the first page and keep what the player chooses.
// The choices take effect the next time the game starts. The game gets most of them directly.
// The touch controls get the camera speed and their layout. The gamepads get the choice of buttons.
// Start at show() for the page, forGame() for the settings the game receives and forReport() for the player's report.
package io.github.kirklandsig.halo2port;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.view.View;
import android.widget.*;
import java.util.*;
import java.util.function.IntConsumer;

final class SettingsPage {
    private static final String WIDE_PICTURE = "wide-picture";
    private static final String STRETCHED_PICTURE = "stretched-picture";
    private static final String ENGLISH = "english";
    private static final String SHADING = "shading";
    private static final String SECOND_CORE = "second-core";
    private static final String SLIM_CONTROLLER = "slim-controller";
    private static final String TOUCH_SPEED = "touch-speed";
    private static final String TOUCH_LAYOUT = "touch-layout";
    private static final String TILT_MODE = "tilt";
    private static final String TILT_SPEED = "tilt-speed";
    private static final String INVERT_HORIZONTAL = "tilt-invert-horizontal";
    private static final String INVERT_VERTICAL = "tilt-invert-vertical";

    // The request with which this page opens ArrangePage. Main gets the answer and has the other requests.
    static final int ARRANGE = 5;

    private final Activity activity;
    private final SharedPreferences preferences;

    SettingsPage(Activity activity, SharedPreferences preferences) {
        this.activity = activity;
        this.preferences = preferences;
    }

    // The settings for the game's start, names and values by turns. phone is the code of the phone's language, such as "de":
    // the game always gets a language. Any other choice that the player never saved is left out.
    // The way of shading and the second core need no check for that: they give no setting until the player wants one.
    String[] forGame(String phone) {
        List<String> settings = new ArrayList<>(Arrays.asList(language().settings(phone)));
        if (preferences.contains(WIDE_PICTURE))
            Collections.addAll(settings, picture().settings());
        Collections.addAll(settings, shading().settings());
        Collections.addAll(settings, secondCore().settings());
        if (preferences.contains(SLIM_CONTROLLER))
            Collections.addAll(settings, controller().settings());
        if (preferences.contains(TILT_MODE))
            Collections.addAll(settings, tilt().settings());
        return settings.toArray(new String[0]);
    }

    // What the player chose, for the report. Tilting always has a line, since the game's own line about it is soon pushed
    // out of the short log. Each other choice has a line only if it differs from the default.
    String forReport() {
        StringBuilder lines = new StringBuilder(tilt().words());
        for (String words : new String[] {picture().words(), language().words(), shading().words(), secondCore().words(),
                controller().words(), ButtonsPage.saved(preferences).words(), touch().words(), layout().words()})
            if (!words.isEmpty())
                lines.append('\n').append(words);
        return lines.toString();
    }

    // The player's choice of controller buttons, as the game's process reads it.
    String buttons() {
        return ButtonsPage.saved(preferences).text();
    }

    // The player's camera speed by touch, as Touch takes it: 1 is the usual one.
    float cameraSpeed() {
        return touch().speed / 10f;
    }

    // The player's layout of the touch controls, as the game's process reads it. Empty for the usual one.
    String touchLayout() {
        return layout().text();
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

    private LanguageChoice language() {
        LanguageChoice choice = new LanguageChoice();
        choice.english = preferences.getBoolean(ENGLISH, false);
        return choice;
    }

    void keep(LanguageChoice choice) {
        preferences.edit().putBoolean(ENGLISH, choice.english).apply();
    }

    private ShadingChoice shading() {
        ShadingChoice choice = new ShadingChoice();
        choice.way = preferences.getInt(SHADING, choice.way);
        return choice;
    }

    void keep(ShadingChoice choice) {
        preferences.edit().putInt(SHADING, choice.way).apply();
    }

    private SecondCoreChoice secondCore() {
        SecondCoreChoice choice = new SecondCoreChoice();
        choice.on = preferences.getBoolean(SECOND_CORE, false);
        return choice;
    }

    void keep(SecondCoreChoice choice) {
        preferences.edit().putBoolean(SECOND_CORE, choice.on).apply();
    }

    private ControllerChoice controller() {
        ControllerChoice choice = new ControllerChoice();
        choice.slim = preferences.getBoolean(SLIM_CONTROLLER, false);
        return choice;
    }

    void keep(ControllerChoice choice) {
        preferences.edit().putBoolean(SLIM_CONTROLLER, choice.slim).apply();
    }

    private TouchChoice touch() {
        TouchChoice choice = new TouchChoice();
        choice.speed = preferences.getInt(TOUCH_SPEED, choice.speed);
        return choice;
    }

    void keep(TouchChoice choice) {
        preferences.edit().putInt(TOUCH_SPEED, choice.speed).apply();
    }

    private TouchLayout layout() {
        return TouchLayout.read(preferences.getString(TOUCH_LAYOUT, null));
    }

    // Saves the layout that the page "Arrange the touch buttons" gave back.
    void keep(TouchLayout layout) {
        preferences.edit().putString(TOUCH_LAYOUT, layout.text()).apply();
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

    // Opens the page. Only OK keeps the changes. The page of the controller's buttons and the one that arranges the touch
    // buttons open over it and keep their own.
    void show() {
        View page = activity.getLayoutInflater().inflate(R.layout.settings, null);
        Runnable keepPicture = showPicture(page);
        Runnable keepLanguage = showLanguage(page);
        Runnable keepShading = showShading(page);
        Runnable keepSecondCore = showSecondCore(page);
        Runnable keepController = showController(page);
        Runnable keepTouch = showTouch(page);
        Runnable keepTilt = showTilt(page);
        new AlertDialog.Builder(activity).setTitle(R.string.settings).setView(page)
                .setNegativeButton(R.string.cancel, null).setPositiveButton(android.R.string.ok, (shown, which) -> {
                    keepPicture.run();
                    keepLanguage.run();
                    keepShading.run();
                    keepSecondCore.run();
                    keepController.run();
                    keepTouch.run();
                    keepTilt.run();
                }).show();
    }

    // Fills in the page's part about the picture and returns the step that saves the player's changes there.
    // show() runs that step when the player taps OK.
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

    // Fills in the page's part about the game's language and returns the step that saves the player's choice there.
    private Runnable showLanguage(View page) {
        LanguageChoice choice = language();
        CheckBox english = page.findViewById(R.id.english);
        english.setChecked(choice.english);
        return () -> {
            choice.english = english.isChecked();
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

    // Fills in the page's part about the way of drawing and returns the step that saves the player's choice there.
    private Runnable showShading(View page) {
        ShadingChoice choice = shading();
        RadioGroup ways = page.findViewById(R.id.shading_ways);
        checkPlace(ways, choice.way);
        return () -> {
            choice.way = checkedPlace(ways);
            keep(choice);
        };
    }

    // Fills in the page's part about the second core and returns what keeps the player's choice there.
    private Runnable showSecondCore(View page) {
        SecondCoreChoice choice = secondCore();
        CheckBox tick = page.findViewById(R.id.second_core);
        tick.setChecked(choice.on);
        return () -> {
            choice.on = tick.isChecked();
            keep(choice);
        };
    }

    // Fills in the page's part about the controller and returns the step that saves which controller the game shows.
    // The page of the controller's buttons saves its own changes.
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

    // Fills in the page's part about touch: the button that opens the page "Arrange the touch buttons", with the picture that
    // is ticked at that moment, and how fast a drag looks around. Returns what keeps the player's speed.
    private Runnable showTouch(View page) {
        page.findViewById(R.id.arrange).setOnClickListener(v -> {
            PictureChoice shown = new PictureChoice();
            shown.wide = page.<CheckBox>findViewById(R.id.wide_picture).isChecked();
            shown.stretched = page.<CheckBox>findViewById(R.id.stretched_picture).isChecked();
            activity.startActivityForResult(ArrangePage.intent(activity, touchLayout(), shown), ARRANGE);
        });
        TouchChoice choice = touch();
        TextView number = page.findViewById(R.id.touch_speed_text);
        SeekBar slider = page.findViewById(R.id.touch_speed);
        slider.setMax(TouchChoice.SPEEDS.length - 1);
        followSlider(slider, choice.place(), place -> {
            choice.speed = TouchChoice.SPEEDS[place];
            number.setText(activity.getString(R.string.touch_speed, choice.speedText()));
        });
        return () -> keep(choice);
    }

    // Fills in the page's part about tilting and returns the step that saves the player's changes there.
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
        TextView number = page.findViewById(R.id.tilt_speed_text);
        followSlider(page.findViewById(R.id.tilt_speed), choice.speed, speed -> {
            choice.speed = speed;
            number.setText(activity.getString(R.string.tilt_speed, choice.speedText()));
        });
        return () -> {
            choice.mode = checkedPlace(modes);
            choice.invertHorizontal = horizontal.isChecked();
            choice.invertVertical = vertical.isChecked();
            keep(choice);
        };
    }

    // Puts the slider at a place and tells follow of it, now and whenever it moves.
    private static void followSlider(SeekBar slider, int place, IntConsumer follow) {
        slider.setProgress(place);
        follow.accept(place);
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar bar, int progress, boolean player) {
                follow.accept(progress);
            }

            public void onStartTrackingTouch(SeekBar bar) {}
            public void onStopTrackingTouch(SeekBar bar) {}
        });
    }
}
