// Test the settings page's saved choices on a host with the Android SDK.
// Start at main. reopened() reads a map of saved choices without opening the dialog.
// Check touch controls through touchForPlay() and the report. Only the game's settings belong in forGame().
// shadingOnThePage and dragChoices check button order. codes checks the controller buttons against Android's key codes.
package io.github.kirklandsig.halo2port;

import android.view.KeyEvent;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

public class SettingsPageTest {
    private static final int SPEED_2_5_IN_TENTHS = 25;

    // What the page kept in values, as the next start of the app finds it.
    private static SettingsPage reopened(Map<String, Object> values) {
        return new SettingsPage(null, Preferences.in(values));
    }

    // What the game gets of the player's choices at its start, on a phone that is set to English, without the language, which
    // is always there.
    private static String[] forGame(Map<String, Object> values) {
        String[] settings = reopened(values).forGame("en");
        assert settings[0].equals("LANG") && settings[1].equals("en");
        return Arrays.copyOfRange(settings, 2, settings.length);
    }

    // Check the default tilt settings, save a choice and return the saved preferences for the next tests.
    // Check that the preference names still match those used by earlier versions of the app.
    private static Map<String, Object> tilting() {
        Map<String, Object> values = new HashMap<>();
        SettingsPage page = reopened(values);
        assert forGame(values).length == 0 && page.forReport().equals("tilt aiming off");
        TiltChoice choice = new TiltChoice();
        assert choice.speedText().equals("1.0");
        choice.mode = TiltChoice.ZOOMED;
        choice.speed = SPEED_2_5_IN_TENTHS;
        assert choice.speedText().equals("2.5");
        choice.invertVertical = true;
        page.keep(choice);
        assert values.equals(Map.of("tilt", 2, "tilt-speed", 25,
                "tilt-invert-horizontal", false, "tilt-invert-vertical", true));
        assert Arrays.equals(forGame(values), choice.settings());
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
        String[] tilt = forGame(values);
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
            assert Arrays.asList(forGame(values)).equals(settings);
            assert reopened(values).forReport().equals(words + expected.report);
        }
    }

    // Only the language setting and its line in the report may change when the page opens again.
    private static void checkLanguage(Map<String, Object> values, String[] others, String words,
            int number, String name) {
        SettingsPage page = reopened(values);
        for (String phone : new String[] {"de", "ja", "sv"}) {
            String[] settings = page.forGame(phone);
            if (number == 0)
                assert settings[0].equals("LANG") && settings[1].equals(phone);
            else
                assert settings[0].equals("HALO2_PORT_LANGUAGE") && settings[1].equals(Integer.toString(number));
            assert Arrays.equals(Arrays.copyOfRange(settings, 2, settings.length), others);
        }
        assert page.forReport().equals(words + (number == 0 ? "" : "\nchosen: the game in " + name));
    }

    // The old tick takes effect before the player even opens Settings. A later choice always wins.
    private static void language(Map<String, Object> values) {
        String[] others = forGame(values);
        String words = reopened(values).forReport();
        checkLanguage(values, others, words, 0, "");
        values.put("english", false);
        checkLanguage(values, others, words, 0, "");
        values.put("english", true);
        checkLanguage(values, others, words, 1, "English");

        LanguageChoice choice = new LanguageChoice();
        choice.choose(5);
        reopened(values).keep(choice);
        assert values.get("language").equals(5);
        checkLanguage(values, others, words, 5, "Spanish");
        choice.choose(0);
        reopened(values).keep(choice);
        assert values.get("language").equals(0);
        checkLanguage(values, others, words, 0, "");

        for (Object invalid : new Object[] {-1, 9, 100, "de"}) {
            values.put("language", invalid);
            checkLanguage(values, others, words, 0, "");
        }
        reopened(values).keep(choice);
    }

    // Takes the named setting out of the list and returns its value, or null if the list does not have it.
    private static String takeOut(List<String> settings, String name) {
        int place = settings.indexOf(name);
        if (place < 0)
            return null;
        settings.remove(place);
        return settings.remove(place);
    }

    // Check that the game gets a setting for its way of drawing only while the player has chosen one of the two ways: none at
    // first, and none after a return to the automatic choice. The report names the choice, and the other choices stay as
    // they are.
    private static void shading(Map<String, Object> values) {
        List<String> others = Arrays.asList(forGame(values));
        String words = reopened(values).forReport();
        assert new ShadingChoice().way == ShadingChoice.AUTOMATIC && !others.contains("HALO2_PORT_VULKAN_LIGHT");
        for (int way : new int[] {ShadingChoice.FASTER, ShadingChoice.EXACT, ShadingChoice.AUTOMATIC}) {
            ShadingChoice choice = new ShadingChoice();
            choice.way = way;
            reopened(values).keep(choice);
            assert values.get("shading").equals(way);
            List<String> settings = new ArrayList<>(Arrays.asList(forGame(values)));
            String light = takeOut(settings, "HALO2_PORT_VULKAN_LIGHT");
            assert Objects.equals(light, way == ShadingChoice.FASTER ? "1" : way == ShadingChoice.EXACT ? "0" : null);
            assert settings.equals(others);
            String chosen = way == ShadingChoice.FASTER ? "\nchosen: the lighter, faster way of shading" :
                    way == ShadingChoice.EXACT ? "\nchosen: the exact way of shading" : "";
            assert reopened(values).forReport().equals(words + chosen);
        }
    }

    // The page shows the three ways in the order in which the choice counts them.
    private static void shadingOnThePage() throws Exception {
        String page = new String(Files.readAllBytes(Paths.get("res/layout/settings.xml")), StandardCharsets.UTF_8);
        String ways = page.substring(page.indexOf("@+id/shading_ways"));
        List<String> shown = new ArrayList<>();
        Matcher button = Pattern.compile("<RadioButton android:id=\"@\\+id/(\\w+)\"").matcher(ways.substring(0, ways.indexOf("</RadioGroup>")));
        while (button.find())
            shown.add(button.group(1));
        String[] counted = new String[3];
        counted[ShadingChoice.AUTOMATIC] = "shading_automatic";
        counted[ShadingChoice.FASTER] = "shading_faster";
        counted[ShadingChoice.EXACT] = "shading_exact";
        assert shown.equals(Arrays.asList(counted)) : shown;
    }

    // An upgrade leaves the setting alone until the player saves it. Unticking it restores full detail.
    private static void simplerModels(Map<String, Object> values) {
        List<String> others = Arrays.asList(forGame(values));
        String words = reopened(values).forReport();
        assert !others.contains("HALO2_PORT_MODEL_DETAIL");
        ModelDetailChoice choice = new ModelDetailChoice();
        assert !choice.simpler;
        for (boolean on : new boolean[] {true, false}) {
            choice.simpler = on;
            reopened(values).keep(choice);
            assert values.get("simpler-models").equals(on);
            List<String> settings = new ArrayList<>(Arrays.asList(forGame(values)));
            assert (on ? "four" : "full").equals(takeOut(settings, "HALO2_PORT_MODEL_DETAIL"));
            assert settings.equals(others);
            assert reopened(values).forReport().equals(words + (on ? "\nsimpler models (four-player detail)" : ""));
        }
        System.out.println("PASS Simpler models starts off, selects four-player detail and restores full detail");
    }

    // Try both switches together, then each alone, then clear both.
    private static void secondCore(Map<String, Object> values) {
        List<String> others = Arrays.asList(forGame(values));
        String words = reopened(values).forReport();
        assert !others.contains("HALO2_PORT_SECOND_THREAD") && !others.contains("HALO2_PORT_FAST_CORES");
        for (boolean second : new boolean[] {true, false}) {
            for (boolean fast : new boolean[] {true, false}) {
                SecondCoreChoice choice = new SecondCoreChoice();
                assert !choice.on && !choice.fast;
                choice.on = second;
                choice.fast = fast;
                reopened(values).keep(choice);
                assert values.get("second-core").equals(second) && values.get("fast-cores").equals(fast);
                List<String> settings = new ArrayList<>(Arrays.asList(forGame(values)));
                assert Objects.equals(takeOut(settings, "HALO2_PORT_SECOND_THREAD"), second ? "1" : null);
                assert Objects.equals(takeOut(settings, "HALO2_PORT_FAST_CORES"), fast ? "1" : null);
                assert settings.equals(others);
                assert reopened(values).forReport().equals(words +
                        (second ? "\nchosen: a second processor core for the drawing" : "") +
                        (fast ? "\nchosen: keep the game on the fast processor cores" : ""));
            }
        }
        System.out.println("PASS a second processor core for the drawing and the fast cores, each and both: off at first, kept, for the game and in the report");
    }

    private static void directWindow(Map<String, Object> values) {
        List<String> others = Arrays.asList(forGame(values));
        String words = reopened(values).forReport();
        assert !others.contains("HALO2_PORT_WINDOW_DIRECT");
        for (boolean on : new boolean[] {true, false}) {
            DirectWindowChoice choice = new DirectWindowChoice();
            assert !choice.on;
            choice.on = on;
            reopened(values).keep(choice);
            assert values.get("direct-window").equals(on);
            List<String> settings = new ArrayList<>(Arrays.asList(forGame(values)));
            assert Objects.equals(takeOut(settings, "HALO2_PORT_WINDOW_DIRECT"), on ? "1" : null);
            assert settings.equals(others);
            assert reopened(values).forReport().equals(words + (on ? "\nchosen: let the graphics chip show the picture" : ""));
        }
    }

    private static void chipCorners(Map<String, Object> values) {
        List<String> others = Arrays.asList(forGame(values));
        String words = reopened(values).forReport();
        assert !others.contains("HALO2_PORT_VULKAN_CORNERS");
        for (boolean on : new boolean[] {true, false}) {
            ChipCornersChoice choice = new ChipCornersChoice();
            assert !choice.on;
            choice.on = on;
            reopened(values).keep(choice);
            assert values.get("chip-corners").equals(on);
            List<String> settings = new ArrayList<>(Arrays.asList(forGame(values)));
            assert Objects.equals(takeOut(settings, "HALO2_PORT_VULKAN_CORNERS"), on ? "chip" : null);
            assert settings.equals(others);
            assert reopened(values).forReport().equals(words + (on ? "\nchosen: finish triangles on the graphics chip" : ""));
        }
    }

    // The game shows the big controller until the player ticks the slim one, and again once the tick is gone.
    // The other choices stay as they are.
    private static void controllerPictures(Map<String, Object> values) {
        List<String> others = Arrays.asList(forGame(values));
        String words = reopened(values).forReport();
        assert !others.contains("HALO2_PORT_GAMEPAD_KIND");
        for (boolean slim : new boolean[] {true, false}) {
            ControllerChoice choice = new ControllerChoice();
            assert !choice.slim;
            choice.slim = slim;
            reopened(values).keep(choice);
            assert values.get("slim-controller").equals(slim);
            List<String> settings = new ArrayList<>(Arrays.asList(forGame(values)));
            String kind = takeOut(settings, "HALO2_PORT_GAMEPAD_KIND");
            assert Objects.equals(kind, slim ? "slim" : "big");
            assert settings.equals(others);
            assert reopened(values).forReport().equals(words + (slim ? "\npictures of the slim controller" : ""));
        }
    }

    // The slider for the camera's speed by touch has the usual speed in its middle, slower ones to its left and faster ones
    // to its right. The speed goes to the touch controls and into the report, and not among the game's settings.
    // The saved speed is taken out again at the end: its line in the report would follow the one that buttons() expects last.
    private static void cameraSpeed(Map<String, Object> values) {
        String[] settings = forGame(values);
        String words = reopened(values).forReport();
        TouchChoice choice = new TouchChoice();
        int[] speeds = TouchChoice.SPEEDS;
        assert choice.place() == speeds.length / 2 && speeds.length % 2 == 1 && choice.speedText().equals("1.0");
        assert reopened(values).cameraSpeed() == 1;
        for (int place = 0; place < speeds.length; place++) {
            assert place == 0 || speeds[place - 1] < speeds[place];
            choice.speed = speeds[place];
            assert choice.place() == place;
            reopened(values).keep(choice);
            assert values.get("touch-speed").equals(speeds[place]);
            assert reopened(values).cameraSpeed() == speeds[place] / 10f;
            assert Arrays.equals(forGame(values), settings);
            boolean usual = place == speeds.length / 2;
            assert reopened(values).forReport().equals(words + (usual ? "" : "\ncamera speed by touch " + choice.speedText()));
        }
        assert choice.speedText().equals("6.0");
        values.remove("touch-speed");
    }

    // Check that the touch buttons use the default layout when no layout is saved, as in older versions of the app.
    // A saved layout goes to the game's process and into the report. It stays out of the game's settings.
    // A broken layout and a reset with "All as at first" both restore the default layout and add no line to the report.
    private static void touchLayout(Map<String, Object> values) {
        String[] settings = forGame(values);
        String words = reopened(values).forReport();
        assert !values.containsKey("touch-layout") && reopened(values).touchLayout().isEmpty();
        String text = "ALL=110 SCREEN=1389,535 START=100,-45,-60";
        reopened(values).keep(TouchLayout.read(text));
        assert values.get("touch-layout").equals(text) && reopened(values).touchLayout().equals(text);
        assert Arrays.equals(forGame(values), settings);
        assert reopened(values).forReport().equals(words + "\ntouch buttons: all at 110 %, START moved");
        for (String none : new String[] {"START=100,-45,-60", ""}) {
            values.put("touch-layout", none);
            assert reopened(values).touchLayout().isEmpty() && reopened(values).forReport().equals(words);
        }
    }

    // Both pages share the old Crouch preference. An older app can still read positions and hidden buttons.
    private static void tapToCrouch() {
        Map<String, Object> values = new HashMap<>();
        TouchChoice choice = new TouchChoice();
        assert !choice.tapToCrouch && reopened(values).touchLayout().isEmpty();
        String old = "FIRE=120 OFF=CROUCH";
        values.put("tap-to-crouch", true);
        values.put("touch-layout", old);
        values.put("double-tap-right", "CROUCH");
        SettingsPage page = reopened(values);
        assert page.touchLayout().equals(old + " TAP_CROUCH=1");
        assert page.touchForPlay().equals(old + " TAP_CROUCH=1 TAPS=NOTHING,CROUCH");
        assert page.forReport().contains("\ntap to crouch\n") && forGame(values).length == 0;
        values.put("touch-holds", "FIRE,START");
        assert reopened(values).touchLayout().equals(old + " TAP_CROUCH=1");

        TouchLayout buttons = TouchLayout.read(page.touchLayout());
        buttons.setTapToHold(Touch.CROUCH, false);
        buttons.setTapToHold(Touch.GRENADE, true);
        buttons.setTapToHold(Touch.FIRE, true);
        page.keep(buttons);
        assert values.get("touch-layout").equals(old) && values.get("tap-to-crouch").equals(false);
        assert reopened(values).touchLayout().equals(old + " HOLD=GRENADE,FIRE");
        assert reopened(values).touchForPlay().equals(old + " HOLD=GRENADE,FIRE TAPS=NOTHING,CROUCH");
        assert !page.forReport().contains("tap to crouch") && page.forReport().contains("GRENADE tap to hold");

        choice.tapToCrouch = true;
        choice.right = Touch.Action.CROUCH;
        page.keep(choice);
        buttons = TouchLayout.read(reopened(values).touchLayout());
        assert buttons.tapToHold(Touch.CROUCH) && buttons.tapToHold(Touch.FIRE);
        buttons.reset();
        page.keep(buttons);
        assert reopened(values).touchForPlay().equals("TAP_CROUCH=1 TAPS=NOTHING,CROUCH");
        choice.tapToCrouch = false;
        reopened(values).keep(choice);
        assert reopened(values).touchForPlay().equals("TAPS=NOTHING,CROUCH");
        assert !reopened(values).forReport().contains("tap to crouch");
        System.out.println("PASS Settings and Arrange share Tap to crouch and keep the old layout readable");
    }

    // Only Play gets this choice. Opening Arrange and saving a hold must leave it alone.
    private static void fireBoth() {
        Map<String, Object> values = new HashMap<>();
        TouchChoice choice = new TouchChoice();
        assert !choice.fireBoth && reopened(values).touchForPlay().isEmpty();
        choice.fireBoth = true;
        reopened(values).keep(choice);
        SettingsPage page = reopened(values);
        assert page.touchLayout().isEmpty() && page.forReport().contains("fire both weapons with one button");
        TouchLayout buttons = TouchLayout.read(page.touchLayout());
        buttons.setTapToHold(Touch.FIRE, true);
        page.keep(buttons);
        TouchLayout play = TouchLayout.read(reopened(values).touchForPlay());
        assert play.fireBoth && play.tapToHold(Touch.FIRE) && forGame(values).length == 0;
        choice.fireBoth = false;
        reopened(values).keep(choice);
        assert reopened(values).touchForPlay().equals("HOLD=FIRE");
        assert !reopened(values).forReport().contains("fire both");
        System.out.println("PASS Fire both starts off, survives Arrange, reaches only touch and turns off again");
    }

    // Follow both choices through preferences and the text Main sends to Play. An arrangement reset leaves
    // them alone and a hidden button can still be chosen for a double tap.
    private static void doubleTaps() {
        Map<String, Object> values = new HashMap<>();
        assert reopened(values).touchForPlay().isEmpty();
        TouchLayout layout = new TouchLayout();
        layout.toggle(Touch.A);
        reopened(values).keep(layout);
        TouchChoice choice = new TouchChoice();
        int[] buttons = {-1, Touch.A, Touch.B, Touch.X, Touch.Y, Touch.GRENADE, Touch.ZOOM, Touch.CROUCH, Touch.LIGHT};
        Touch.Action[] actions = Touch.Action.values();
        assert actions.length == buttons.length;
        for (int i = 0; i < actions.length; i++) {
            choice.left = actions[i];
            choice.right = actions[actions.length - 1 - i];
            reopened(values).keep(choice);
            SettingsPage page = reopened(values);
            TouchLayout play = TouchLayout.read(page.touchForPlay());
            assert play.doubleTapLeft.button == buttons[i] && play.doubleTapRight.button == buttons[buttons.length - 1 - i];
            assert play.hidden(Touch.A) && page.touchLayout().equals("OFF=A");
            assert forGame(values).length == 0;
        }
        choice.left = Touch.Action.JUMP;
        choice.right = Touch.Action.ZOOM;
        reopened(values).keep(choice);
        assert reopened(values).forReport().endsWith("double tap left: JUMP\ndouble tap right: ZOOM\ntouch buttons: A off");
        layout.reset();
        reopened(values).keep(layout);
        assert reopened(values).touchForPlay().equals("TAPS=JUMP,ZOOM");
        values.put("double-tap-left", "START");
        assert reopened(values).touchForPlay().equals("TAPS=NOTHING,ZOOM");
        values.put("double-tap-right", 99);
        assert reopened(values).touchForPlay().isEmpty();
        System.out.println("PASS both double taps default to Nothing, survive a layout reset and reach play independently");
    }

    // The buttons go to the game's process and into the report, and not among the game's settings.
    // A saved text that gives one controller button to two of the console's is broken and counts as no choice.
    private static void buttons(Map<String, Object> values) {
        String[] settings = forGame(values);
        String words = reopened(values).forReport();
        assert reopened(values).buttons().isEmpty();
        values.put("controller-buttons", "A=97 B=96");
        assert reopened(values).buttons().equals("A=97 B=96");
        assert Arrays.equals(forGame(values), settings);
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

    private static void dragChoices() throws Exception {
        String page = Files.readString(Path.of("res/layout/settings.xml"));
        int slider = page.indexOf("<SeekBar android:id=\"@+id/touch_vertical\"");
        assert slider >= 0;
        String range = page.substring(slider, page.indexOf("/>", slider));
        assert range.contains("android:min=\"5\"") && range.contains("android:max=\"40\"");
        int modes = page.indexOf("<RadioGroup android:id=\"@+id/touch_modes\"");
        assert modes >= 0;
        String group = page.substring(modes, page.indexOf("</RadioGroup>", modes));
        assert group.contains("@string/touch_stick");
        assert group.indexOf("@string/touch_direct") > group.indexOf("@string/touch_stick");

        Map<String, Object> values = new HashMap<>(Map.of("touch-speed", 15));
        SettingsPage old = reopened(values);
        String words = old.forReport();
        assert old.cameraSpeed() == 1.5f && old.touchForPlay().isEmpty();
        TouchChoice choice = new TouchChoice();
        assert !choice.direct && choice.vertical == 10;
        for (boolean direct : new boolean[]{true, false})
            for (int vertical : new int[]{5, 20, 40, 10}) {
                choice.speed = 15;
                choice.direct = direct;
                choice.vertical = vertical;
                reopened(values).keep(choice);
                SettingsPage saved = reopened(values);
                TouchLayout play = TouchLayout.read(saved.touchForPlay());
                assert play.direct == direct && play.vertical == vertical && saved.cameraSpeed() == 1.5f;
                assert saved.forReport().equals(words + (direct ? "\ndrag turns the view directly" : "") +
                        (vertical == 10 ? "" : "\nup and down by touch " + TiltChoice.tenthsText(vertical)));
                assert forGame(values).length == 0;
            }
        System.out.println("PASS both drag choices on the page, saved for play, reported and off for old settings");
    }

    private static void systemLink() {
        Map<String, Object> values = new HashMap<>();
        SettingsPage page = reopened(values);
        String usual = page.forReport();
        assert !page.systemLink();
        page.keepSystemLink(true);
        assert reopened(values).systemLink();
        assert reopened(values).forReport().equals(usual + "\nSystem Link in your Wi-Fi");
        reopened(values).keepSystemLink(false);
        assert !reopened(values).systemLink() && reopened(values).forReport().equals(usual);
        System.out.println("PASS System Link off at first, saved on and off again");
    }

    public static void main(String[] args) throws Exception {
        dragChoices();
        systemLink();
        Map<String, Object> values = tilting();
        pictures(values);
        language(values);
        shading(values);
        shadingOnThePage();
        simplerModels(values);
        secondCore(values);
        chipCorners(values);
        System.out.println("PASS triangles on the graphics chip: off by default, saved, reported and cleared");
        directWindow(values);
        System.out.println("PASS showing on the graphics chip is off by default, saved, reported and cleared");
        controllerPictures(values);
        cameraSpeed(values);
        touchLayout(values);
        fireBoth();
        tapToCrouch();
        doubleTaps();
        buttons(values);
        codes();
        System.out.println("PASS tilting, wide and stretched picture and controller buttons: off at first, kept, for the game and in the report");
        System.out.println("PASS the old English tick, Spanish, the phone again and broken choices, for the game and in the report");
        System.out.println("PASS the slim controller's pictures: off at first, kept, for the game and in the report");
        System.out.println("PASS the way of drawing: the game's own choice at first, faster or exact kept, for the game and in the report");
        System.out.println("PASS the camera's speed by touch: as usual at first, kept, for the touch controls and in the report");
        System.out.println("PASS the touch buttons' layout: the usual one at first and for a broken text, a changed one kept, for play and in the report");
    }
}
