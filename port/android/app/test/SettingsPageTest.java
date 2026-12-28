// Exercise the settings page's saved choices on a host with the Android SDK.
package io.github.kirklandsig.halo2port;

import android.view.KeyEvent;
import java.util.*;

public class SettingsPageTest {
    private static final int ZOOMED = 2, SPEED_2_5_IN_TENTHS = 25;

    // What the page kept in values, as the next start of the app finds it.
    private static SettingsPage reopened(Map<String, Object> values) {
        return new SettingsPage(null, Preferences.in(values));
    }

    // Check the default tilt settings, save a choice and return the saved preferences for the next tests.
    // Check that the preference names still match those used by earlier versions of the app.
    private static Map<String, Object> tilting() {
        Map<String, Object> values = new HashMap<>();
        SettingsPage page = reopened(values);
        assert page.forGame().length == 0 && page.forReport().equals("tilt aiming off");
        TiltChoice choice = new TiltChoice();
        assert choice.speedText().equals("1.0");
        choice.mode = ZOOMED;
        choice.speed = SPEED_2_5_IN_TENTHS;
        assert choice.speedText().equals("2.5");
        choice.invertVertical = true;
        page.keep(choice);
        assert values.equals(Map.of("tilt", 2, "tilt-speed", 25,
                "tilt-invert-horizontal", false, "tilt-invert-vertical", true));
        assert Arrays.equals(reopened(values).forGame(), choice.settings());
        assert reopened(values).forReport().equals(choice.words());
        return values;
    }

    // A choice for the picture, with what the game's two settings and the report have to say of it.
    private record PictureCase(boolean wide, boolean stretched, String widescreen, String fit, String report) {}

    private static final PictureCase[] PICTURES = {
        new PictureCase(true, false, "1", "any", "\nwide picture"),
        new PictureCase(false, true, "0", "stretch", "\nnormal picture, stretched over the whole screen"),
        new PictureCase(true, true, "1", "stretch", "\nwide picture, stretched over the whole screen"),
        new PictureCase(false, false, "0", "any", "")
    };

    // Check that all four combinations of wide and stretched survive saving without changing the tilt settings.
    // The default picture is normal and keeps its shape. The last case restores that choice.
    private static void pictures(Map<String, Object> values) {
        String[] tilt = reopened(values).forGame();
        String words = reopened(values).forReport();
        for (PictureCase expected : PICTURES) {
            PictureChoice picture = new PictureChoice();
            assert !picture.wide && !picture.stretched;
            picture.wide = expected.wide;
            picture.stretched = expected.stretched;
            reopened(values).keep(picture);
            List<String> settings = new ArrayList<>(Arrays.asList(
                    "HALO2_PORT_WIDESCREEN", expected.widescreen, "HALO2_PORT_WINDOW_FIT", expected.fit));
            Collections.addAll(settings, tilt);
            assert Arrays.asList(reopened(values).forGame()).equals(settings);
            assert reopened(values).forReport().equals(words + expected.report);
        }
    }

    // The game shows the big controller until the player ticks the slim one, and again once the tick is gone.
    // The other choices stay as they are.
    private static void controllerPictures(Map<String, Object> values) {
        List<String> others = Arrays.asList(reopened(values).forGame());
        String words = reopened(values).forReport();
        assert !others.contains("HALO2_PORT_GAMEPAD_KIND");
        for (boolean slim : new boolean[] {true, false}) {
            ControllerChoice choice = new ControllerChoice();
            assert !choice.slim;
            choice.slim = slim;
            reopened(values).keep(choice);
            assert values.get("slim-controller").equals(slim);
            List<String> settings = new ArrayList<>(Arrays.asList(reopened(values).forGame()));
            int name = settings.indexOf("HALO2_PORT_GAMEPAD_KIND");
            assert name >= 0 && settings.get(name + 1).equals(slim ? "slim" : "big");
            settings.subList(name, name + 2).clear();
            assert settings.equals(others);
            assert reopened(values).forReport().equals(words + (slim ? "\npictures of the slim controller" : ""));
        }
    }

    // The buttons go to the game's process and into the report, and not among the game's settings.
    private static void buttons(Map<String, Object> values) {
        String[] settings = reopened(values).forGame();
        String words = reopened(values).forReport();
        assert reopened(values).buttons().isEmpty();
        values.put("controller-buttons", "A=97 B=96");
        assert reopened(values).buttons().equals("A=97 B=96");
        assert Arrays.equals(reopened(values).forGame(), settings);
        assert reopened(values).forReport().equals(words + "\ncontroller buttons: A is B, B is A");
        values.put("controller-buttons", "A=97");
        assert reopened(values).buttons().isEmpty() && reopened(values).forReport().equals(words);
    }

    // The buttons have the codes that Android gives them.
    private static void codes() {
        int[] android = {KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_BUTTON_Y,
                KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_BUTTON_L2, KeyEvent.KEYCODE_BUTTON_R2,
                KeyEvent.KEYCODE_BUTTON_THUMBL, KeyEvent.KEYCODE_BUTTON_THUMBR, KeyEvent.KEYCODE_BUTTON_START,
                KeyEvent.KEYCODE_BUTTON_SELECT};
        for (ConsoleButton one : ConsoleButton.values())
            assert one.usual == android[one.ordinal()] : one;
        assert ButtonChoice.BUTTON_MODE == KeyEvent.KEYCODE_BUTTON_MODE;
        assert ButtonChoice.BUTTON_1 == KeyEvent.KEYCODE_BUTTON_1 && ButtonChoice.BUTTON_16 == KeyEvent.KEYCODE_BUTTON_16;
    }

    public static void main(String[] args) {
        Map<String, Object> values = tilting();
        pictures(values);
        controllerPictures(values);
        buttons(values);
        codes();
        System.out.println("PASS tilting, wide and stretched picture and controller buttons: off at first, kept, for the game and in the report");
        System.out.println("PASS the slim controller's pictures: off at first, kept, for the game and in the report");
    }
}
