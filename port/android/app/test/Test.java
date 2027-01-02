// Test on the host what the app does around the game: the copy of the player's files, map packs, disc images, saved
// reports, direct drags, touch controls and gamepads. Then start, pause, resume and stop a game through the native bridge,
// and check what reaches it and what its report tells.
// Folder stands in for the player's files. game.c stands in for the game across JNI.
// Start at main() for the order of the tests. resume() goes on with the copy that copy() interrupts.
package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

public class Test {
    private static final int LEVEL_BYTES = 900_000;
    // Folder supplies one byte for each required file in addition to the level.
    private static final int GAME_BYTES = LEVEL_BYTES + GameFiles.required.length;
    // copy() stops in the middle of the level, once less than this is left.
    private static final int STOP_BYTES = 800_000;
    private static final int ENOUGH_SPACE = 1_000_000;
    // For copies whose progress is not looked at.
    private static final Copy.Progress NO_PROGRESS = (total, left) -> {};

    // Offsets in Pad.snapshot() shared by the controller and touch tests.
    static final int BUTTONS = 0, A_PRESSURE = 1, X_PRESSURE = 3, NEXT_PRESSURE = 5;
    static final int LEFT_TRIGGER = 7, RIGHT_TRIGGER = 8;
    static final int LEFT_X = 9, LEFT_Y = 10, RIGHT_X = 11, RIGHT_Y = 12, TOUCH_FLAG = 13;

    static final int DRAG_RIGHT = 14, DRAG_DOWN = 15;

    private static final class Folder implements GameFiles.Tree {
        final Map<String, byte[]> files = new HashMap<>();
        final Map<String, Long> sizes = new HashMap<>();
        final Set<String> opened = new HashSet<>();
        String extra;
        boolean shortRead;

        Folder() {
            for (String path : GameFiles.required)
                files.put(path, new byte[] {1});
            files.put("maps/level.map", new byte[LEVEL_BYTES]);
            files.put("other", new byte[] {42});
        }

        public String name(String folder) {
            return folder.isEmpty() ? "Chosen" : new File(folder).getName();
        }

        public List<GameFiles.Entry> children(String folder) {
            List<GameFiles.Entry> list = new ArrayList<>();
            Set<String> names = new HashSet<>();
            for (String path : files.keySet()) {
                if (!path.startsWith(folder))
                    continue;
                String name = path.substring(folder.length()).split("/")[0];
                if (!names.add(name))
                    continue;
                boolean directory = !path.equals(folder + name);
                list.add(new GameFiles.Entry(name.toUpperCase(Locale.ROOT), folder + name + (directory ? "/" : ""),
                        directory, sizes.getOrDefault(path, (long)files.get(path).length), 0));
            }
            list.add(new GameFiles.Entry(null, "empty", false, 0, 0));
            list.add(new GameFiles.Entry("no-id", null, true, 0, 0));
            if (folder.equals("maps/") && extra != null)
                list.add(new GameFiles.Entry(extra, extra, false, 1, 0));
            return list;
        }

        public InputStream open(String file) {
            opened.add(file);
            byte[] data = files.get(file);
            return new ByteArrayInputStream(data, 0, shortRead ? 0 : data.length);
        }
    }

    // Check that scanning the selection fails before copying can begin.
    private static void expectInvalidFolder(Folder folder) {
        try {
            new GameFiles(folder, "");
            throw new AssertionError("accepted an invalid folder");
        } catch (IOException expected) {}
    }

    // Check required files, names, file sizes and free space before copying.
    // Interrupt the copy with an InterruptedIOException and leave it for resume().
    private static void copy(File parent) throws IOException {
        Folder folder = new Folder();
        for (String missing : GameFiles.required) {
            byte[] saved = folder.files.remove(missing);
            assert new GameFiles(folder, "").missing().equals(missing);
            folder.files.put(missing, saved);
        }
        for (String unsafe : new String[] {"..", "a/b", "foo\\bar", "mainmenu.map"}) {
            folder.extra = unsafe;
            expectInvalidFolder(folder);
        }
        folder.extra = null;
        for (long invalid : new long[] {-1, Long.MAX_VALUE}) {
            folder.sizes.put("maps/shared.map", invalid);
            expectInvalidFolder(folder);
        }
        folder.sizes.clear();

        // The 512-character limit includes the slashes around the folder name.
        String prefix = "maps/";
        String longest = prefix + "a".repeat(512 - prefix.length() - 1);
        folder.files.put(longest + "/file", new byte[1]);
        assert new GameFiles(folder, "").files.containsKey(longest + "/file");
        folder.files.remove(longest + "/file");
        folder.files.put(longest + "b/file", new byte[1]);
        expectInvalidFolder(folder);
        folder.files.remove(longest + "b/file");

        byte[] level = folder.files.remove("maps/level.map");
        assert new GameFiles(folder, "").missing().equals("maps/*.map");
        folder.files.put("maps/level.map", level);
        GameFiles source = new GameFiles(folder, "");
        assert source.missing() == null;
        Copy first = new Copy(parent);
        File game = first.installed();
        int available = 10;
        try {
            first.installGame(source, "one", () -> available, NO_PROGRESS);
            throw new AssertionError();
        } catch (Copy.NoRoom expected) {
            assert expected.shortfall == GAME_BYTES - available;
        }
        assert game.equals(new File(parent, "game")) && game.equals(Copy.gameFolder(parent));
        assert !game.exists();
        System.out.println("PASS missing files, unsafe names, duplicates, optional films and free space");

        first.installGame(source, "one", () -> ENOUGH_SPACE, (total, left) -> {
            if (left < STOP_BYTES)
                first.stopRequested = true;
        });
    }

    // Go on with the interrupted copy. Before that the phone lost its power: the half file of the level has kept its
    // length and has other bytes than the player's. Then let a replacement fail at a file that is too short, recover the
    // game from its backup, replace it and delete everything.
    private static void resume(File parent) throws IOException {
        Folder folder = new Folder();
        Copy next = new Copy(parent);
        File game = next.installed();
        assert !game.exists();
        assert !new File(parent, "incoming/ready/maps/level.map").exists();
        File half = new File(parent, "incoming/parts/maps/level.map");
        byte[] lost = new byte[(int)half.length()];
        assert lost.length > 0 && lost.length < LEVEL_BYTES;
        Arrays.fill(lost, (byte)0xff);
        Files.write(half.toPath(), lost);
        int finished = 0;
        for (String path : GameFiles.required)
            finished += new File(parent, "incoming/ready/" + path).length();
        assert finished > 0;
        int toCopy = GAME_BYTES - finished;
        long[] previous = {toCopy};
        next.installGame(new GameFiles(folder, ""), "one", () -> toCopy, (total, left) -> {
            assert total == GAME_BYTES && left <= previous[0];
            previous[0] = left;
        });
        assert previous[0] == 0;
        assert GameFiles.check(game) == null && !new File(game, "other").exists();
        // Each required file has one byte, so finished is also the number of finished files. The 1 is the level.
        assert folder.opened.size() == GameFiles.required.length - finished + 1;
        System.out.println("PASS cancellation, finished files not copied again, progress, cable check and published files");
        File level = new File(game, "maps/level.map");
        assert Arrays.equals(folder.files.get("maps/level.map"), Files.readAllBytes(level.toPath()));
        System.out.println("PASS a half file is copied from its start again, whatever is in it");

        folder.shortRead = true;
        folder.files.put("bink/movie.bik", new byte[] {1,2,3});
        try {
            next.installGame(new GameFiles(folder, ""), "two", () -> ENOUGH_SPACE, NO_PROGRESS);
            throw new AssertionError();
        } catch (EOFException expected) {}
        assert level.exists() && !new File(game, "bink").exists();
        assert game.renameTo(new File(parent, "previous"));
        assert next.installed().exists();
        folder.shortRead = false;
        File discarded = new File(parent, "incoming/parts/bink/movie.bik");
        assert discarded.isFile();
        next.installGame(new GameFiles(folder, ""), "three", () -> discarded.exists() ? 0 : ENOUGH_SPACE,
                NO_PROGRESS);
        assert new File(game, "bink/movie.bik").length() == 3;
        next.delete();
        assert parent.list().length == 0;
        System.out.println("PASS interrupted replacement, rollback, films and deletion");
    }

    // Install two packs with the game and check the exact space needed for all three.
    private static void installWithPacks(Copy copy, File game) throws IOException {
        Folder folder = new Folder();
        folder.files.put("content/one/patch.lvl", new byte[] {1});
        folder.files.put("content/one/map.map", new byte[] {1, 2});
        folder.files.put("content/bundle/inner/patch.lvl", new byte[] {3});
        folder.files.put("content/bundle/inner/map.map", new byte[] {3});
        folder.files.put("content/bundle/inner/pictures/photo.jpg", new byte[] {3});
        folder.files.put("content/note.txt", new byte[] {4});
        folder.files.put("content/pictures/photo.jpg", new byte[] {5});
        GameFiles source = new GameFiles(folder, "");
        assert source.missing() == null && source.packs().size() == 2;
        assert source.files.containsKey("content/one/map.map") && !source.files.containsKey("content/note.txt");
        assert !source.files.containsKey("content/pictures/photo.jpg") && source.leftOut.isEmpty();
        assert !source.files.containsKey("content/bundle/inner/pictures/photo.jpg");
        int withPacks = GAME_BYTES + 3 + 2;  // three bytes in one, two in bundle/inner
        try {
            copy.installGame(source, "whole", () -> LEVEL_BYTES, NO_PROGRESS);
            throw new AssertionError();
        } catch (Copy.NoRoom expected) {
            assert expected.shortfall == withPacks - LEVEL_BYTES;
        }
        copy.installGame(source, "whole", () -> withPacks, NO_PROGRESS);
        assert GameFiles.installed(game).packs().size() == 2;
    }

    // Check that a file size near Long.MAX_VALUE cannot make the shortfall negative.
    // Subtracting the reserve can leave less than zero bytes available.
    private static void checkSpaceOverflow(Copy copy) throws IOException {
        Folder huge = new Folder();
        huge.files.put("content/one/patch.lvl", new byte[] {1});
        huge.files.put("content/one/map.map", new byte[0]);
        huge.sizes.put("content/one/patch.lvl", Long.MAX_VALUE);
        GameFiles oversized = GameFiles.packs(huge, "");
        try {
            copy.installPacks(oversized, "huge", () -> -1, NO_PROGRESS);
            throw new AssertionError();
        } catch (Copy.NoRoom error) {
            assert error.shortfall > 0;
        } catch (IOException expected) {}
    }

    // Add packs separately and retry a failed replacement without copying the game again.
    private static void addPacks(File parent, Copy copy, File game) throws IOException {
        Folder later = new Folder();
        later.files.clear();
        later.files.put("downloads/x.jpg", new byte[] {1});
        later.files.put("one/patchXlvl", new byte[] {2});
        GameFiles emptySelection = GameFiles.packs(later, "");
        assert emptySelection.packs().isEmpty();
        assert emptySelection.files.isEmpty();
        try {
            copy.installPacks(emptySelection, "later", () -> 900, NO_PROGRESS);
            throw new AssertionError();
        } catch (IOException expected) {}
        later.files.put("one/patch.lvl", new byte[] {7});
        later.files.put("one/new.map", new byte[] {7});
        later.files.remove("one/patchXlvl");
        later.files.put("two/patch.lvl", new byte[] {8});
        later.files.put("two/new.map", new byte[] {8});
        later.files.put("two/inner/patch.lvl", new byte[] {9});
        assert GameFiles.packs(later, "").packs().size() == 2;
        later.files.remove("two/inner/patch.lvl");
        later.files.put("bundle/patchXlvl", new byte[] {6});
        // Make the rename that puts the first replacement in place fail.
        GameFiles addition = GameFiles.packs(later, "");
        File staged = new File(parent, "incoming/ready/content/one");
        try {
            copy.installPacks(addition, "later", () -> 4, (total, left) -> {
                if (left == 0)
                    assert staged.renameTo(new File(parent, "incoming/lost"));
            });
            throw new AssertionError();
        } catch (IOException expected) {}
        assert new File(game, "content/one/map.map").length() == 2;
        assert Files.readAllBytes(new File(game, "content/one/patch.lvl").toPath())[0] == 1;
        long modified = new File(game, "maps/level.map").lastModified();
        copy.installPacks(addition, "later", () -> 4, (total, left) -> {
            assert total == 4;      // two bytes in each pack, none from the game itself
        });
        assert new File(game, "maps/level.map").lastModified() == modified;
        assert GameFiles.installed(game).packs().size() == 3 && GameFiles.check(game) == null;
        assert Files.readAllBytes(new File(game, "content/one/patch.lvl").toPath())[0] == 7;
        assert !new File(game, "content/one/map.map").exists() && !new File(parent, "incoming").exists();

        later.files.clear();
        later.files.put("content/three/patch.lvl", new byte[] {9});
        later.files.put("content/three/map.map", new byte[] {9});
        later.files.put("maps/level.map", new byte[5]);
        copy.installPacks(GameFiles.packs(later, ""), "game folder", () -> 2, NO_PROGRESS);
        assert GameFiles.installed(game).packs().size() == 4;
    }

    // Recover packs after interruptions between the directory renames in Copy.
    private static void recoverInterruptedReplacements(File parent, File game) throws IOException {
        // The new game is in place, but the old one still holds the packs.
        File old = new File(parent, "previous");
        assert old.mkdir();
        File content = new File(game, "content");
        assert content.renameTo(new File(old, "content"));
        assert GameFiles.installed(new Copy(parent).installed()).packs().size() == 4;

        // Interrupt a single pack replacement on either side of the last rename.
        File backup = new File(parent, "incoming/previous/one");
        assert backup.getParentFile().mkdirs();
        File one = new File(content, "one");
        assert one.renameTo(backup);
        assert GameFiles.installed(new Copy(parent).installed()).packs().size() == 4;
        assert Files.readAllBytes(new File(one, "patch.lvl").toPath())[0] == 7;
        assert backup.mkdirs();
        Files.write(new File(backup, "patch.lvl").toPath(), new byte[] {1});
        new Copy(parent).installed();
        assert !backup.exists() && Files.readAllBytes(new File(one, "patch.lvl").toPath())[0] == 7;
        System.out.println("PASS pack names, nested markers and recovery during game and pack replacement");
    }

    // Replacing the game without supplying new packs must keep all four installed packs.
    private static void replaceGameKeepingPacks(Copy copy, File game) throws IOException {
        Folder replacement = new Folder();
        replacement.files.put("content", new byte[] {1});
        copy.installGame(new GameFiles(replacement, ""), "again", () -> ENOUGH_SPACE, NO_PROGRESS);
        assert GameFiles.installed(game).packs().size() == 4;
    }

    // Test installing map packs with the game and adding them later.
    // Replacing the game without new packs must keep the installed packs.
    private static void packs(File parent) throws IOException {
        Copy copy = new Copy(parent);
        File game = copy.installed();
        installWithPacks(copy, game);
        checkSpaceOverflow(copy);
        addPacks(parent, copy, game);
        recoverInterruptedReplacements(parent, game);
        replaceGameKeepingPacks(copy, game);
        severalMaps(copy, game);
        placesOfPacks();
        copy.delete();
        assert parent.list().length == 0;
        System.out.println("PASS map packs with the game's files, added later and kept");
    }

    // Check that adding the same packs twice keeps the file names in lowercase and preserves the sizes
    // of the pack with five maps and leaves the pack count unchanged on the second pass.
    // The pack includes patch_v3.lvl for later versions of the game.
    private static void severalMaps(Copy copy, File game) throws IOException {
        String[] names = {"patch.lvl", "patch_v3.lvl", "ContentImage.xbx", "contentmeta.xbx",
                "First.map", "second.map", "third.map", "fourth.map", "fifth.map"};
        Folder packs = new Folder();
        packs.files.clear();
        for (int i = 0; i < names.length; i++)
            packs.files.put("4d53006400000003/" + names[i], new byte[i + 1]);
        packs.files.put("4d53006400000004/PATCH_V3.LVL", new byte[] {1});
        packs.files.put("4d53006400000004/sixth.map", new byte[] {1});
        for (int time = 0; time < 2; time++) {
            GameFiles source = GameFiles.packs(packs, "");
            assert source.packs().size() == 2 && source.files.size() == names.length + 2;
            copy.installPacks(source, "several maps", () -> 1000, NO_PROGRESS);
            for (int i = 0; i < names.length; i++)
                assert new File(game, "content/4d53006400000003/" + names[i].toLowerCase(Locale.ROOT)).length() == i + 1;
            assert new File(game, "content/4d53006400000003").list().length == names.length;
            assert GameFiles.installed(game).packs().size() == 6;
        }
    }

    private static GameFiles found(String... paths) throws IOException {
        Folder folder = new Folder();
        folder.files.clear();
        for (String path : paths)
            folder.files.put(path, new byte[] {1});
        return GameFiles.packs(folder, "");
    }

    // Check the pack search depth and which skipped folders the app reports.
    private static void placesOfPacks() throws IOException {
        String source = new String(Files.readAllBytes(new File("../../runtime/map_packs.c").toPath()), "UTF-8");
        assert source.contains("PACK_DEPTH = " + GameFiles.packDepth + ",");
        assert found("a/b/c/pack/patch.lvl", "a/b/c/pack/x.map").packs().contains("content/a/b/c/pack");

        GameFiles faulty = found("good/patch.lvl", "good/x.map", "a/b/c/d/deep/patch.lvl", "a/b/c/d/deep/x.map",
                "zipped/Pack.ZIP", "no list/x.map", "no map/patch_v3.lvl", ".hidden/patch.lvl", ".hidden/x.map",
                "photos/1.jpg", "good.zip");
        assert faulty.packs().size() == 1 && faulty.packs().contains("content/good") && faulty.files.size() == 2;
        SortedMap<String, GameFiles.Fault> faults = new TreeMap<>();
        faults.put("a/b/c/d/deep", GameFiles.Fault.TOO_DEEP);
        faults.put("zipped", GameFiles.Fault.PACKED);
        faults.put("no list", GameFiles.Fault.NO_LIST);
        faults.put("no map", GameFiles.Fault.NO_MAP);
        assert faulty.leftOut.equals(faults);
        assert found("downloads/x.jpg", "x.jpg").leftOut.isEmpty();
        assert found("x.zip").leftOut.get("chosen") == GameFiles.Fault.PACKED;
        // A folder may be called as a map or a packed file is.
        GameFiles named = found("pack.map/patch.lvl", "pack.map/x.map", "pictures.zip/1.jpg");
        assert named.packs().equals(Collections.singleton("content/pack.map")) && named.leftOut.isEmpty();

        // The player may choose the pack's own folder. The folder content can be a pack and hold others.
        GameFiles chosen = found("patch.lvl", "x.map");
        assert chosen.packs().equals(Collections.singleton("content/chosen")) && chosen.leftOut.isEmpty();
        GameFiles both = found("content/patch.lvl", "content/x.map", "content/two/patch.lvl", "content/two/y.map");
        assert both.packs().equals(new TreeSet<>(Arrays.asList("content/content", "content/two"))) && both.files.size() == 4;
        System.out.println("PASS packs where the game finds them, and why a folder is left out");
    }

    // Check that all four stick axes preserve every signed 16-bit value
    // after the pad reverses the Y axes. The game applies its own dead zone.
    // A second dead zone would reduce the range of speeds near the center.
    private static void stickPlaces(Pad pad) {
        for (int expectedAxis = -32768; expectedAxis <= 32767; expectedAxis++) {
            float normalizedPosition = expectedAxis / (expectedAxis < 0 ? 32768f : 32767f);
            for (int index = 0; index < 4; index++)
                pad.stick(index, index % 2 == 0 ? normalizedPosition : -normalizedPosition);
            int[] snapshot = pad.snapshot();
            for (int index = 0; index < 4; index++)
                assert snapshot[LEFT_X + index] == expectedAxis;
        }
        pad.stick(0, 1.5f);
        assert pad.snapshot()[LEFT_X] == 32767;
    }

    private static void controllerSlots() {
        long[] now = {0};
        Slots slots = new Slots(() -> {}, () -> now[0]);
        for (int i = 0; i < 4; i++)
            assert slots.connect(i + 10, "pad" + i) == i;
        assert slots.connect(80, "extra") == -1;
        slots.remove(11);
        slots.remove(13);
        assert slots.connect(77, "pad3") == 3;
        assert slots.connect(80, "extra") == 1;
        assert slots.find(12) == 2 && slots.find(11) == -1;

        // While player two stays, even a long absence leaves player four's place free.
        slots.remove(10);
        slots.remove(12);
        slots.remove(77);
        now[0] += 120_000;
        assert slots.connect(78, "pad3") == 3 && slots.touch();

        // After a minute without pads, player four's pad takes the first place.
        // If it loses that place, it takes the next free one. It has left fourth place behind.
        slots.remove(80);
        slots.remove(78);
        now[0] += 60_000;
        assert slots.connect(79, "pad3") == 0;
        slots.remove(79);
        assert slots.connect(81, "new") == 0;
        assert slots.connect(82, "pad3") == 1;
    }

    // Check controller slots and return the tested snapshot for the native bridge.
    private static int[] pads() {
        controllerSlots();
        Pad pad = new Pad(false);
        stickPlaces(pad);
        pad.stick(0, 0);
        pad.stick(1, -1);
        pad.stick(2, -1);
        pad.stick(3, 1);
        pad.direction(1, 1);
        assert pad.snapshot()[BUTTONS] == ((1 << Touch.DOWN) | (1 << Touch.RIGHT));
        pad.direction(-1, -1);
        assert pad.snapshot()[BUTTONS] == ((1 << Touch.UP) | (1 << Touch.LEFT));
        pad.direction(-1, 0);
        pad.key(Touch.UP, true);
        pad.key(Touch.A, true);
        pad.key(Touch.NEXT, true);
        pad.pull(Touch.GRENADE, .5f);
        pad.pull(Touch.FIRE, 1);
        pad.key(Touch.GRENADE, true);
        assert pad.snapshot()[LEFT_TRIGGER] == 255;
        pad.key(Touch.GRENADE, false);
        int[] snapshot = pad.snapshot();
        int[] expected = new int[TOUCH_FLAG + 1];
        expected[BUTTONS] = (1 << Touch.UP) | (1 << Touch.LEFT);
        expected[A_PRESSURE] = expected[NEXT_PRESSURE] = 255;
        expected[LEFT_TRIGGER] = 128;
        expected[RIGHT_TRIGGER] = 255;
        expected[LEFT_Y] = 32767;
        expected[RIGHT_X] = expected[RIGHT_Y] = -32768;
        assert Arrays.equals(snapshot, expected);
        System.out.println("PASS four slots, reconnection, hats, keys, triggers, the sticks' places and signs");
        return snapshot;
    }

    // Start the stand-in game with a path containing a four-byte UTF-8 character and the player's settings, if any.
    private static void startGame(boolean systemLink, String... settings) {
        Bridge.load();
        assert Bridge.start("/game/🎮", "/saves", systemLink, settings) == 0;
    }

    // A choice for the speed of tilt aiming.
    private static final int SPEED_2_5_IN_TENTHS = 25;

    // Check tilt aiming's defaults and its words in the report, before and after a choice.
    // Return the settings for aiming while zoomed at speed 2.5 with vertical motion reversed.
    private static String[] tiltSettings() {
        TiltChoice tilt = new TiltChoice();
        assert Arrays.equals(tilt.settings(), new String[] {"HALO2_PORT_TILT_AIM", "off", "HALO2_PORT_TILT_AIM_SPEED", "1.0",
                "HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL", "0", "HALO2_PORT_TILT_AIM_INVERT_VERTICAL", "0"});
        assert tilt.words().equals("tilt aiming off");
        tilt.mode = TiltChoice.ZOOMED;
        tilt.speed = SPEED_2_5_IN_TENTHS;
        tilt.invertVertical = true;
        assert tilt.words().equals("tilt aiming zoomed, speed 2.5, up and down swapped");
        return tilt.settings();
    }

    // Check the defaults, then return the changed settings in the order game.c expects.
    // These cover tilt, a wide picture stretched over the screen, exact shading, simpler models,
    // a second core, fast cores, finishing triangles and showing pictures on the chip, and the slim controller.
    private static String[] playersSettings() {
        PictureChoice picture = new PictureChoice();
        assert Arrays.equals(picture.settings(), new String[] {"HALO2_PORT_WIDESCREEN", "0", "HALO2_PORT_WINDOW_FIT", "any"});
        assert picture.words().isEmpty();
        picture.wide = picture.stretched = true;
        ShadingChoice shading = new ShadingChoice();
        assert shading.settings().length == 0 && shading.words().isEmpty();
        shading.way = ShadingChoice.EXACT;
        ModelDetailChoice models = new ModelDetailChoice();
        assert Arrays.equals(models.settings(), new String[] {"HALO2_PORT_MODEL_DETAIL", "full"});
        assert models.words().isEmpty();
        models.simpler = true;
        SecondCoreChoice secondCore = new SecondCoreChoice();
        assert secondCore.settings().length == 0 && secondCore.words().isEmpty();
        secondCore.on = secondCore.fast = true;
        ChipCornersChoice chip = new ChipCornersChoice();
        assert chip.settings().length == 0 && chip.words().isEmpty();
        chip.on = true;
        DirectWindowChoice direct = new DirectWindowChoice();
        assert direct.settings().length == 0 && direct.words().isEmpty();
        direct.on = true;
        ControllerChoice controller = new ControllerChoice();
        assert Arrays.equals(controller.settings(), new String[] {"HALO2_PORT_GAMEPAD_KIND", "big"});
        assert controller.words().isEmpty();
        controller.slim = true;
        List<String> settings = new ArrayList<>(Arrays.asList(tiltSettings()));
        Collections.addAll(settings, picture.settings());
        Collections.addAll(settings, shading.settings());
        Collections.addAll(settings, models.settings());
        Collections.addAll(settings, secondCore.settings());
        Collections.addAll(settings, chip.settings());
        Collections.addAll(settings, direct.settings());
        Collections.addAll(settings, controller.settings());
        return settings.toArray(new String[0]);
    }

    // Check the settings, pad delivery, film taps, vibration, tilting, whether the player can look around and the game's
    // lifecycle across JNI.
    private static void checkBridge(int[] snapshot) {
        startGame(true, playersSettings());
        assert Bridge.tilt(0, 0) && Bridge.tilt(.25f, -.5f) && Bridge.mayLook();
        assert Bridge.twoWeapons();
        TouchLayout layout = new TouchLayout();
        layout.fireBoth = true;
        layout.direct = true;
        Touch touch = TouchTest.SCREENS.get(0).touch(layout);
        Touch.Place fire = touch.places[Touch.FIRE];
        touch.down(0, fire.x, fire.y, 100);
        float mm = TouchTest.SCREENS.get(0).pixelsPerMm();
        touch.move(0, fire.x + 20 * mm, fire.y - 10 * mm);
        Bridge.pad(0, touch.snapshot(100));
        Bridge.pad(2, snapshot);
        assert !Bridge.stoppingOrEnded() && !Bridge.preparing();
        assert !Bridge.film(true) && Bridge.preparing();
        assert !Bridge.twoWeapons() && Bridge.mayLook();
        assert Bridge.film(true) && !Bridge.preparing();
        assert Bridge.rumble(2) == 65535;
        Bridge.pad(2, null);
        assert Bridge.rumble(2) == 0 && !Bridge.heapTooNear();
        assert Bridge.pause() == 0 && Bridge.resume() == 0;
        // Check how the player closes the game. Each successful close restarts the count in game.c.
        // The third status read after the latest close puts the stand-in game in the stopping state.
        // A wait of 0 ms gives up. A wait of 10 seconds sees that state.
        // The game then refuses another close. Bridge.stop() takes it to the ended state.
        assert Bridge.close() == 0 && !Bridge.closeAndWait(0) && Bridge.closeAndWait(10000) && !Bridge.closeAndWait(10000);
        assert Bridge.stop() == 0 && Bridge.stoppingOrEnded() && Bridge.result() == ADDRESS_IN_USE;
        assert !Bridge.tilt(.25f, -.5f) && !Bridge.mayLook() && !Bridge.twoWeapons();
    }

    // Two results of the game's end that Report.tail tells apart (docs/app_calls.md, Play.java).
    private static final int ADDRESS_IN_USE = Report.ADDRESS_IN_USE, APP_FAILURE = 125;

    // Check how the report lists memory below 4 GB. What occupies the game's fixed places comes first.
    // The app's list of ranges comes last, however long it is. If a fixed place is taken and the app supplies
    // its list, the report leaves out the library's shorter list. If room runs out later, it keeps both.
    private static void checkLowMemory() {
        String bridge = new String(Bridge.last(), java.nio.charset.StandardCharsets.UTF_8);
        String[] lines = Report.tail(bridge, ADDRESS_IN_USE).split("\n");
        String first = "port app: fixed place 0x80060000+3fa0000: ", second = "port app: fixed place 0xf3144000+ebc000: ";
        assert lines[0].startsWith(first) && lines[1].startsWith(second);
        assert lines[lines.length - 1].matches("port app: memory below 4 GB: .*") && !String.join("\n", lines).contains("low map");

        String heap = first + "main space (region space) 7b000000+20000000 rw-p, not lent, too near the start of the Java heap";
        StringBuilder ranges = new StringBuilder("port app: memory below 4 GB: 10000+30000000(free list large object space)");
        for (int i = 0; i < 5000; i++)
            ranges.append(' ').append(Integer.toHexString(0x40000000 + i * 0x10000)).append("+1000");
        ranges.append(" 7b000000+20000000(main space (region space))");
        String log = heap + "\nlow map (hex start+bytes) 10000+30000000 ...\n" + ranges + "\n";
        assert Report.tail(log, ADDRESS_IN_USE).equals(heap + "\n" + ranges + "\n");
        assert Report.tail(log, 0).equals(heap + "\n");
        assert Report.tail("port app: no room for virtual pages\n" + log, APP_FAILURE).contains("low map");
        for (String wrong : new String[] {" 7150f", " 10000+1000(/Private/a)", " Private", " 10000+1000 Private 20000+1000"})
            assert !Report.tail(heap + "\n" + ranges + wrong + "\n", ADDRESS_IN_USE).contains("memory below");
        assert Report.tail(first + "/Private/a, not lent\n", ADDRESS_IN_USE).isEmpty();

        String file = second + "a file f3200000+1000 r--p, not lent, not a part of the Java heap";
        assert Report.javaHeapInTheWay(heap) && !Report.javaHeapInTheWay(heap + "\n" + file) && !Report.javaHeapInTheWay(file);
        assert !Report.javaHeapInTheWay(first + "free\nport app: ended with status 2");
        assert Report.javaHeapInTheWay(first + "free list large object space 7e000000+20000000 rw-p, left to the game's library");
        System.out.println("PASS the game's places first, the whole list of ranges last, and when a restart can help");
    }

    // Check which diagnostics survive filtering and which names stay private.
    private static void checkReportPrivacy() throws IOException {
        String log = Report.tail(new String(Bridge.last(), java.nio.charset.StandardCharsets.UTF_8), ADDRESS_IN_USE);
        assert log.contains("fixed place 0x1+2");
        String fixed = "port app: no room for fixed place ";
        assert Report.tail(fixed, ADDRESS_IN_USE).isEmpty() && Report.tail(fixed + " 0x1+2", ADDRESS_IN_USE).isEmpty();
        assert Report.tail(fixed + "0x1+2", ADDRESS_IN_USE).equals(fixed + "0x1+2\n");
        String list = "low map (hex start+bytes) 123+abc 1000000+2000000(free list - test)";
        assert Report.tail(list + "\n", ADDRESS_IN_USE).equals(list + "\n") && log.contains("ended with status 2");
        assert Report.tail(list + " ...\n", ADDRESS_IN_USE).equals(list + " ...\n");
        assert Report.tail(list + " 7150f\n", ADDRESS_IN_USE).isEmpty();
        assert log.contains("tilting aims always, speed 1");
        assert !Report.tail(log, 0).contains("low map");
        String report = Report.make("build", "phone", "17", "driver", log);
        assert !report.contains("Private") && report.contains("driver") && report.contains("phone");
        String packs = "port runtime: map packs: 1 found with 1 map, 1 of them good.\n" +
                "port runtime: map packs: pack 1: patch_v3.lvl has 185340 bytes (space for 1 record and 0 extra bytes), " +
                "there is no patch.lvl; 1 map file.";
        String record = "port runtime: map packs: pack 1, patch_v3.lvl: valid record (byte 0, type 2, kind 1, map 70001). " +
                "Map file 1. File size 4096 bytes. Map version 8. Game build matches. Shared files match. The menu lists it.";
        String form = "port runtime: map packs: pack 2, patch_v3.lvl: first numbers: 3, 2217943569, 3, letters.\n" +
                "port runtime: map packs: pack 2, map file 2, patch_v3.lvl: file name and map number match " +
                "(path at byte 185356, map number at byte 185612, offset 256).\n";
        String gaveUp = "port link: game data: the map of a map pack is missing, and the game wanted to play it.";
        assert Report.tail(packs + " The folder: /storage/Private/content/two\n" + form + record + "\n" + gaveUp + "\n" +
                "port link: game data: Private.map is cut short.\n", 0)
                .equals(packs + "\n" + form + record + "\n" + gaveUp + "\n");
        String advice = "a map file is incomplete or damaged. Copy the whole pack again.";
        String message = "port runtime: map packs: fault: pack 2: " + advice;
        String fault = message + " The folder: /storage/content/a b/two";
        assert Report.packFaults(packs + " The folder: /storage/content/one\n" + fault + "\n" + record)
                .equals("\n\ntwo: " + advice);
        assert Report.packFaults("port runtime: map packs: fault: no map. The folder: one").equals("\n\none: no map.");
        assert Report.packFaults("The folder: /x\nport runtime: map packs: fault: \n").isEmpty();
        assert Report.tail(fault, 0).equals(message + "\n");
        checkFilmsAndSound();
        checkShading();
        System.out.println("PASS JNI UTF-8, settings, lifecycle, film tap, pad bytes, motors, tilting, report privacy and low map");
    }

    // Check that the lines on the films and on where the sound goes reach the report, and that one with a folder does not.
    private static void checkFilmsAndSound() {
        String lines = "sound: AAudio output: no sound device now, silence until one opens.\n" +
                "film: a_film.bik: 320 by 240, 60 pictures in 2.0 s, no sound track; closed at picture 60 after 2.0 s, buttons down: none\n";
        assert Report.tail(lines, 0).equals(lines);
        assert Report.tail(lines + "film: d:\\folder\\a_film.bik: the file is not there\n" +
                "sound: /storage/Private/sound.wav\n", 0).equals(lines);
        System.out.println("PASS the lines on films and on the sound's way, without folders");
    }

    // Check that each line which the game's source has on its way of shading reaches the report, that the last one counts
    // after the graphics chip was opened again, and that a line the short log has cut in two, or one with a folder, does not.
    private static void checkShading() throws IOException {
        String source = new String(Files.readAllBytes(Paths.get("../../graphics/vulkan/device.h")), "UTF-8");
        Matcher written = Pattern.compile("\"(graphics: the \\w+ way of shading[^\"]*)\"").matcher(source);
        int lines = 0;
        for (; written.find(); lines++)
            assert Report.shading(Report.tail(written.group(1) + "\n", 0)).equals(written.group(1)) : written.group(1);
        assert lines == 6 : lines;
        String lighter = "graphics: the lighter way of shading, as the phone's chip works on fewer than 64 pixels at once";
        String exact = "graphics: the exact way of shading, as the player chose";
        assert Report.shading(lighter + "\nport app: heap 1\n" + exact + "\n").equals(exact);
        assert Report.shading("way of shading, as the player chose\nport app: heap 1\n").isEmpty();
        assert Report.shading(Report.tail(lighter + " /Private/a\n", 0)).isEmpty();
        // The line on corners goes in as well: a report must say in which form the chip got its triangles.
        Matcher corners = Pattern.compile("\"(graphics: corners: \\w+)\"").matcher(source);
        int answers = 0;
        for (; corners.find(); answers++)
            assert Report.tail(corners.group(1) + "\n", 0).contains(corners.group(1)) : corners.group(1);
        assert answers == 3 : answers;
        System.out.println("PASS the line on the way of shading and why");
    }

    // Check the report's line on the gamepads: the name and two numbers of each and who used it.
    // Check that names with an apostrophe or @ are left out and path separators are replaced.
    private static void checkGamepads() {
        PadList list = new PadList();
        assert list.line().isEmpty();
        Map<Integer, String> listed = new LinkedHashMap<>();
        list.update(listed);
        assert list.line().equals("gamepads: none");
        String pad = PadList.name("Wireless Controller", 0x54c, 0xce6);
        listed.put(7, PadList.name("uinput-part_of_phone", 0, 0));
        listed.put(8, pad);
        listed.put(9, pad);
        list.update(listed);
        list.use(9, pad, 1);
        list.update(listed);
        String line = "gamepads: uinput-part_of_phone 0000:0000, not used; Wireless Controller 054c:0ce6, not used; " +
                "Wireless Controller 054c:0ce6, used as player 1";
        assert list.line().equals(line);
        // The same pad is gone under two numbers. List it as gone only once.
        listed.remove(9);
        list.use(10, pad, 1);
        list.update(listed);
        assert list.line().equals(line + ", gone");
        for (String person : new String[]{"Anna's phone", "Anna\u2019s phone", "someone\u0040example.org", null})
            assert PadList.name(person, 1, 0xffff).equals("name left out 0001:ffff");
        listed.clear();
        listed.put(1, PadList.name("d:\\Private/pad; one\nline", 1, 2));
        listed.put(2, PadList.name("long ".repeat(40), 1, 2));
        list.update(listed);
        assert list.line().startsWith("gamepads: d??Private?pad? one?line 0001:0002, not used; long ");
        assert PadList.name("long ".repeat(40), 1, 2).length() == PadList.LONGEST_NAME + " 0001:0002".length();
        assert Report.tail(list.line() + "\n", 0).equals(list.line() + "\n");
        assert Report.tail("gamepads: /Private/pad\n", 0).isEmpty();
        System.out.println("PASS the line on the gamepads: names, numbers and players, nothing that names a person");
    }

    // Check the saved report of a run from its start to its end: how the run ended, the gamepads, the times, the way of
    // shading once, and no private path. Then a file that somebody has changed gives only lines of the report's own kinds.
    private static void reports(File folder) throws IOException {
        startGame(false);
        String gamepads = "gamepads: Wireless Controller 054c:0ce6, used as player 1";
        LastRun run = new LastRun(folder, () -> gamepads);
        assert run.read().isEmpty();
        run.start();
        String saved = new LastRun(folder).read();
        assert saved.startsWith("Run cut off\n" + gamepads + "\n") && !saved.contains("Private");
        assert saved.contains("Pictures 17, menus 3 mean 17 ms, levels 2 mean 34 ms");
        assert saved.contains("Time in ms, game 32, vertex 7, drawing 35, driver 22, chip wait 15, showing 6, pacing 1");
        String showing = "Of showing in ms, window fence 0, acquire 1, submit 2, present 3";
        assert saved.contains(showing);
        assert Report.tail(showing + " extra", 0).isEmpty();
        assert saved.contains("Waiting in ms, checkpoint 3, level data 9, map copy 4, saves 1, files 2, memory 8, processor 11, pictures held 14");
        assert saved.contains("First picture pending, programs 5");
        String cores = "Fast cores 6-7, game 12 of 17 pictures (71%), second thread 3 of 8 pictures (38%)";
        assert saved.contains(cores) && Report.tail(cores + " extra", 0).isEmpty();
        for (String line : new String[] {"Fast cores all alike", "Fast cores pace unknown",
                "Fast cores 2,4-5, game 1 of 2 pictures (50%)"})
            assert Report.tail(line, 0).equals(line + "\n");
        for (String method : new String[] {"kind", "capacity", "clock"}) {
            String report = cores.replace("6-7", "6-7\ngraphics: fast cores by " + method) + "\n";
            assert Report.tail(report, 0).equals(report);
        }
        assert Bridge.stop() == 0;
        String end = run.finish(LastRun.Ending.PLAYER, Bridge.result());
        assert end.contains(showing) && end.contains(cores);
        assert end.startsWith("Run ended by the player") && end.contains("First picture 3500 ms, programs 5");
        // The run finds no room in memory. The final report leaves out the gamepad line even though it records a player.
        assert Bridge.result() == ADDRESS_IN_USE && !end.contains("gamepads");
        // The game's line on its way of shading was in the log at first and is gone by now. Each report has it once.
        String shading = "graphics: the exact way of shading, as the player chose\n";
        assert Report.shading(new String(Bridge.last(), "UTF-8")).isEmpty();
        assert saved.indexOf(shading) > 0 && saved.indexOf(shading) == saved.lastIndexOf(shading);
        assert end.indexOf(shading) > 0 && end.indexOf(shading) == end.lastIndexOf(shading);
        File file = new File(folder, "last-run.txt");
        assert !new String(Files.readAllBytes(file.toPath()), "UTF-8").contains("Private");
        try (FileWriter out = new FileWriter(file, true)) {
            out.write("Pictures 1, menus Private, levels 0\nTime in ms, game 0, vertex Player\nWaiting in ms, checkpoint Player\n" +
                    "First picture 3500 ms, programs 5 level.map\nwindow: /Private/maps\n");
        }
        assert new LastRun(folder).read().equals(end);
        String game = new LastRun(folder).finish(LastRun.Ending.GAME, ADDRESS_IN_USE);
        assert game.startsWith("Run ended by itself") && new LastRun(folder).read().equals(game);
        String negative = "Run ended by itself (status -999999999)\n";
        Files.write(file.toPath(), negative.getBytes("UTF-8"));
        assert run.read().equals(negative);
        for (String invalid : new String[]{"Run ended by itself (status 1000000000)", "Run cut off (status 0)",
                "Run ended by the player (status +1)", "Run ended by someone (status 0)"}) {
            Files.write(file.toPath(), (invalid + "\n").getBytes("UTF-8"));
            assert run.read().isEmpty();
        }
        Files.delete(file.toPath());
        System.out.println("PASS saved cut-off, player and game endings, picture times and privacy on write and read");
    }

    // Run the host tests of the app and its native bridge.
    // The first argument names the folder with the disc images that discs.py makes.
    public static void main(String[] args) throws Exception {
        File parent = Files.createTempDirectory("copy").toFile();
        try {
            copy(parent);
            throw new AssertionError();
        } catch (InterruptedIOException stopped) {}
        resume(parent);
        packs(parent);
        DiscTest.run(new File(args[0]), parent);
        reports(parent);
        Files.delete(parent.toPath());
        TouchTest.run();
        TouchLayoutTest.run();
        ButtonChoiceTest.run();
        int[] snapshot = pads();
        checkGamepads();
        checkBridge(snapshot);
        checkLowMemory();
        checkReportPrivacy();
    }
}
