// Show the app's settings over the first page and keep what the player chooses.
// The choices take effect the next time the game starts. The game gets most of them directly.
// The touch controls get both camera speeds, the drag mode, Fire both, crouch choice, double taps and layout.
// The gamepads get the choice of buttons.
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

import static io.github.kirklandsig.halo2port.Touch.Action;

final class SettingsPage {
    private static final String SYSTEM_LINK = "system-link";
    private static final String WIDE_PICTURE = "wide-picture";
    private static final String STRETCHED_PICTURE = "stretched-picture";
    private static final String LANGUAGE = "language";
    private static final String OLD_ENGLISH = "english";     // The old "Play in English" tick.
    private static final String SHADING = "shading";
    private static final String SIMPLER_MODELS = "simpler-models";
    private static final String SECOND_CORE = "second-core";
    private static final String FAST_CORES = "fast-cores";
    private static final String DIRECT_WINDOW = "direct-window";
    private static final String CHIP_CORNERS = "chip-corners";
    private static final String SLIM_CONTROLLER = "slim-controller";
    private static final String TOUCH_VERTICAL = "touch-vertical";
    private static final String TOUCH_DIRECT = "touch-direct";
    private static final String TOUCH_SPEED = "touch-speed";
    private static final String FIRE_BOTH = "fire-both";
    private static final String TAP_TO_CROUCH = "tap-to-crouch";
    private static final String DOUBLE_TAP_LEFT = "double-tap-left";
    private static final String DOUBLE_TAP_RIGHT = "double-tap-right";
    private static final String TOUCH_LAYOUT = "touch-layout";
    private static final String TOUCH_HOLDS = "touch-holds";
    private static final String TILT_MODE = "tilt";
    private static final String TILT_SPEED = "tilt-speed";
    private static final String INVERT_HORIZONTAL = "tilt-invert-horizontal";
    private static final String INVERT_VERTICAL = "tilt-invert-vertical";

    // The request with which this page opens ArrangePage. Main gets the answer and has the other requests.
    static final int ARRANGE = 5;

    private final Activity activity;
    private final SharedPreferences preferences;
    private CheckBox crouch;    // While Settings is open, Arrange shares this choice, including an unsaved tick.

    SettingsPage(Activity activity, SharedPreferences preferences) {
        this.activity = activity;
        this.preferences = preferences;
    }

    // Play needs the same choice for the Wi-Fi lock and the setting it gives Bridge.start.
    boolean systemLink() {
        return preferences.getBoolean(SYSTEM_LINK, false);
    }

    void keepSystemLink(boolean on) {
        preferences.edit().putBoolean(SYSTEM_LINK, on).apply();
    }

    // The settings for the game's start, names and values by turns. phone is the code of the phone's language, such as "de":
    // the game always gets a language. Any other choice that the player never saved is left out.
    // The way of shading and the try-outs need no check for that: they give no setting until the player wants one.
    String[] forGame(String phone) {
        List<String> settings = new ArrayList<>(Arrays.asList(language().settings(phone)));
        if (preferences.contains(WIDE_PICTURE))
            Collections.addAll(settings, picture().settings());
        Collections.addAll(settings, shading().settings());
        if (preferences.contains(SIMPLER_MODELS))
            Collections.addAll(settings, modelDetail().settings());
        Collections.addAll(settings, secondCore().settings());
        Collections.addAll(settings, chipCorners().settings());
        Collections.addAll(settings, directWindow().settings());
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
        for (String words : new String[] {picture().words(), language().words(), shading().words(), modelDetail().words(),
                secondCore().words(), chipCorners().words(), directWindow().words(), controller().words(),
                ButtonsPage.saved(preferences).words(), touch().words(), layout().words()})
            if (!words.isEmpty())
                lines.append('\n').append(words);
        if (systemLink())
            lines.append("\nSystem Link in your Wi-Fi");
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

    // Arrange previews the open page's Crouch checkbox. Play gets only saved choices through touchForPlay().
    String touchLayout() {
        TouchLayout layout = layout();
        if (crouch != null)
            layout.setTapToHold(Touch.CROUCH, crouch.isChecked());
        return layout.text();
    }

    // Return the layout with drag choices, Fire both, Tap to crouch and the two double tap actions for Play.
    // Play gets the camera speed separately from cameraSpeed().
    String touchForPlay() {
        TouchLayout layout = layout();
        TouchChoice choice = touch();
        layout.direct = choice.direct;
        layout.vertical = choice.vertical;
        layout.fireBoth = choice.fireBoth;
        layout.doubleTapLeft = choice.left;
        layout.doubleTapRight = choice.right;
        return layout.text();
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

    // Read the saved language. Use the old Play in English checkbox only if there is no saved list choice.
    private LanguageChoice language() {
        LanguageChoice choice = new LanguageChoice();
        try {
            if (preferences.contains(LANGUAGE))
                choice.choose(preferences.getInt(LANGUAGE, LanguageChoice.PHONE));
            else if (preferences.getBoolean(OLD_ENGLISH, false))
                choice.choose(LanguageChoice.ENGLISH);
        } catch (ClassCastException wrongType) {
            // A value of the wrong kind also leaves the choice at the phone's language.
        }
        return choice;
    }

    void keep(LanguageChoice choice) {
        preferences.edit().putInt(LANGUAGE, choice.number()).apply();
    }

    private ShadingChoice shading() {
        ShadingChoice choice = new ShadingChoice();
        choice.way = preferences.getInt(SHADING, choice.way);
        return choice;
    }

    void keep(ShadingChoice choice) {
        preferences.edit().putInt(SHADING, choice.way).apply();
    }

    private ModelDetailChoice modelDetail() {
        ModelDetailChoice choice = new ModelDetailChoice();
        choice.simpler = preferences.getBoolean(SIMPLER_MODELS, false);
        return choice;
    }

    void keep(ModelDetailChoice choice) {
        preferences.edit().putBoolean(SIMPLER_MODELS, choice.simpler).apply();
    }

    private SecondCoreChoice secondCore() {
        SecondCoreChoice choice = new SecondCoreChoice();
        choice.on = preferences.getBoolean(SECOND_CORE, false);
        choice.fast = preferences.getBoolean(FAST_CORES, false);
        return choice;
    }

    void keep(SecondCoreChoice choice) {
        preferences.edit().putBoolean(SECOND_CORE, choice.on).putBoolean(FAST_CORES, choice.fast).apply();
    }

    private ChipCornersChoice chipCorners() {
        ChipCornersChoice choice = new ChipCornersChoice();
        choice.on = preferences.getBoolean(CHIP_CORNERS, false);
        return choice;
    }

    void keep(ChipCornersChoice choice) {
        preferences.edit().putBoolean(CHIP_CORNERS, choice.on).apply();
    }

    private DirectWindowChoice directWindow() {
        DirectWindowChoice choice = new DirectWindowChoice();
        choice.on = preferences.getBoolean(DIRECT_WINDOW, false);
        return choice;
    }

    void keep(DirectWindowChoice choice) {
        preferences.edit().putBoolean(DIRECT_WINDOW, choice.on).apply();
    }

    private ControllerChoice controller() {
        ControllerChoice choice = new ControllerChoice();
        choice.slim = preferences.getBoolean(SLIM_CONTROLLER, false);
        return choice;
    }

    void keep(ControllerChoice choice) {
        preferences.edit().putBoolean(SLIM_CONTROLLER, choice.slim).apply();
    }

    private Action doubleTap(String key) {
        try {
            return Action.valueOf(preferences.getString(key, Action.NOTHING.name()));
        } catch (IllegalArgumentException | ClassCastException broken) {
            return Action.NOTHING;
        }
    }

    private TouchChoice touch() {
        TouchChoice choice = new TouchChoice();
        choice.speed = preferences.getInt(TOUCH_SPEED, choice.speed);
        choice.direct = preferences.getBoolean(TOUCH_DIRECT, false);
        choice.vertical = preferences.getInt(TOUCH_VERTICAL, choice.vertical);
        choice.fireBoth = preferences.getBoolean(FIRE_BOTH, false);
        choice.tapToCrouch = preferences.getBoolean(TAP_TO_CROUCH, false);
        choice.left = doubleTap(DOUBLE_TAP_LEFT);
        choice.right = doubleTap(DOUBLE_TAP_RIGHT);
        return choice;
    }

    void keep(TouchChoice choice) {
        preferences.edit().putInt(TOUCH_SPEED, choice.speed).putBoolean(FIRE_BOTH, choice.fireBoth)
                .putBoolean(TOUCH_DIRECT, choice.direct).putInt(TOUCH_VERTICAL, choice.vertical)
                .putBoolean(TAP_TO_CROUCH, choice.tapToCrouch)
                .putString(DOUBLE_TAP_LEFT, choice.left.name()).putString(DOUBLE_TAP_RIGHT, choice.right.name()).apply();
    }

    private TouchLayout layout() {
        TouchLayout layout = TouchLayout.read(preferences.getString(TOUCH_LAYOUT, null));
        layout.readHolds(preferences.getString(TOUCH_HOLDS, ""));
        layout.setTapToHold(Touch.CROUCH, preferences.getBoolean(TAP_TO_CROUCH, false));
        return layout;
    }

    // Main calls this when Arrange returns a layout. Done saves positions, sizes and hidden buttons together.
    // Compare Crouch with the open checkbox. A change made only in Settings must still wait for OK.
    void keep(TouchLayout layout) {
        SharedPreferences.Editor edit = preferences.edit().putString(TOUCH_LAYOUT, layout.arrangement())
                .putString(TOUCH_HOLDS, layout.holds());
        boolean on = layout.tapToHold(Touch.CROUCH);
        if (crouch == null || crouch.isChecked() != on) {
            edit.putBoolean(TAP_TO_CROUCH, on);
            if (crouch != null)
                crouch.setChecked(on);
        }
        edit.apply();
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
        if (crouch != null)
            return;
        View page = activity.getLayoutInflater().inflate(R.layout.settings, null);
        CheckBox link = page.findViewById(R.id.system_link);
        link.setChecked(systemLink());
        Runnable keepPicture = showPicture(page);
        Runnable keepLanguage = showLanguage(page);
        Runnable keepShading = showShading(page);
        Runnable keepModelDetail = showModelDetail(page);
        Runnable keepSecondCore = showSecondCore(page);
        Runnable keepChipCorners = showChipCorners(page);
        Runnable keepDirectWindow = showDirectWindow(page);
        Runnable keepController = showController(page);
        Runnable keepTouch = showTouch(page);
        Runnable keepTilt = showTilt(page);
        new AlertDialog.Builder(activity).setTitle(R.string.settings).setView(page)
                .setOnDismissListener(dialog -> crouch = null)
                .setNegativeButton(R.string.cancel, null).setPositiveButton(android.R.string.ok, (shown, which) -> {
                    keepSystemLink(link.isChecked());
                    keepPicture.run();
                    keepLanguage.run();
                    keepShading.run();
                    keepModelDetail.run();
                    keepSecondCore.run();
                    keepChipCorners.run();
                    keepDirectWindow.run();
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

    // Set up the language picker and return the save action that show() runs on OK.
    // Picking a language updates the button immediately.
    private Runnable showLanguage(View page) {
        LanguageChoice choice = language();
        Button button = page.findViewById(R.id.language);
        String[] names = activity.getResources().getStringArray(R.array.languages);
        Runnable showChoice = () -> button.setText(activity.getString(R.string.language_button, names[choice.number()]));
        showChoice.run();
        button.setOnClickListener(v -> new AlertDialog.Builder(activity).setTitle(R.string.language)
                .setSingleChoiceItems(names, choice.number(), (dialog, number) -> {
                    choice.choose(number);
                    showChoice.run();
                    dialog.dismiss();
                }).setNegativeButton(R.string.cancel, null).show());
        return () -> keep(choice);
    }

    private static void checkPlace(RadioGroup group, int place) {
        group.check(group.getChildAt(place).getId());
    }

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

    private Runnable showModelDetail(View page) {
        ModelDetailChoice choice = modelDetail();
        CheckBox tick = page.findViewById(R.id.simpler_models);
        tick.setChecked(choice.simpler);
        return () -> {
            choice.simpler = tick.isChecked();
            keep(choice);
        };
    }

    // The fast cores can be tried with or without a second drawing thread.
    private Runnable showSecondCore(View page) {
        SecondCoreChoice choice = secondCore();
        CheckBox second = page.findViewById(R.id.second_core);
        CheckBox fast = page.findViewById(R.id.fast_cores);
        second.setChecked(choice.on);
        fast.setChecked(choice.fast);
        return () -> {
            choice.on = second.isChecked();
            choice.fast = fast.isChecked();
            keep(choice);
        };
    }

    private Runnable showChipCorners(View page) {
        ChipCornersChoice choice = chipCorners();
        CheckBox tick = page.findViewById(R.id.chip_corners);
        tick.setChecked(choice.on);
        return () -> {
            choice.on = tick.isChecked();
            keep(choice);
        };
    }

    private Runnable showDirectWindow(View page) {
        DirectWindowChoice choice = directWindow();
        CheckBox tick = page.findViewById(R.id.direct_window);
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

    // Fill and return a menu of double tap actions with the player's choice selected.
    private Spinner tapMenu(View page, int id, Action selected) {
        String[] controls = TouchPicture.singleLineLabels(activity.getResources());
        List<String> labels = new ArrayList<>();
        for (Action action : Action.values())
            labels.add(action == Action.NOTHING ? activity.getString(R.string.tap_nothing) : controls[action.button]);
        Spinner menu = page.findViewById(id);
        ArrayAdapter<String> adapter = new ArrayAdapter<>(activity, android.R.layout.simple_spinner_item, labels);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        menu.setAdapter(adapter);
        menu.setSelection(selected.ordinal());
        return menu;
    }

    // Fill in the touch settings and return the action that saves them on OK.
    // The arrangement preview uses the picture settings in effect when the player taps Arrange.
    private Runnable showTouch(View page) {
        page.findViewById(R.id.arrange).setOnClickListener(v -> {
            PictureChoice shown = new PictureChoice();
            shown.wide = page.<CheckBox>findViewById(R.id.wide_picture).isChecked();
            shown.stretched = page.<CheckBox>findViewById(R.id.stretched_picture).isChecked();
            activity.startActivityForResult(ArrangePage.intent(activity, touchLayout(), shown), ARRANGE);
        });
        TouchChoice choice = touch();
        CheckBox fireBoth = page.findViewById(R.id.fire_both);
        fireBoth.setChecked(choice.fireBoth);
        CheckBox tapToCrouch = page.findViewById(R.id.tap_to_crouch);
        tapToCrouch.setChecked(choice.tapToCrouch);
        crouch = tapToCrouch;
        Spinner left = tapMenu(page, R.id.double_tap_left, choice.left);
        Spinner right = tapMenu(page, R.id.double_tap_right, choice.right);
        TextView number = page.findViewById(R.id.touch_speed_text);
        SeekBar slider = page.findViewById(R.id.touch_speed);
        slider.setMax(TouchChoice.SPEEDS.length - 1);
        followSlider(slider, choice.place(), place -> {
            choice.speed = TouchChoice.SPEEDS[place];
            number.setText(activity.getString(R.string.touch_speed, choice.speedText()));
        });
        RadioGroup modes = page.findViewById(R.id.touch_modes);
        checkPlace(modes, choice.direct ? 1 : 0);
        TextView vertical = page.findViewById(R.id.touch_vertical_text);
        followSlider(page.findViewById(R.id.touch_vertical), choice.vertical, value -> {
            choice.vertical = value;
            vertical.setText(activity.getString(R.string.touch_vertical, TiltChoice.tenthsText(value)));
        });
        return () -> {
            choice.direct = checkedPlace(modes) == 1;
            choice.fireBoth = fireBoth.isChecked();
            choice.tapToCrouch = tapToCrouch.isChecked();
            choice.left = Action.values()[left.getSelectedItemPosition()];
            choice.right = Action.values()[right.getSelectedItemPosition()];
            keep(choice);
        };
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
