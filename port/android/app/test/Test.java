package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.file.Files;
import java.util.*;

public class Test {
    private static final class Folder implements GameFiles.Tree {
        final Map<String, byte[]> files = new HashMap<>();
        String extra;
        long skipped;
        boolean shortRead;

        Folder() {
            for (String path : GameFiles.required)
                files.put(path, new byte[] {1});
            files.put("maps/level.map", new byte[900000]);
            files.put("other", new byte[] {42});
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
                        directory, files.get(path).length, 0));
            }
            list.add(new GameFiles.Entry(null, "empty", false, 0, 0));
            list.add(new GameFiles.Entry("no-id", null, true, 0, 0));
            if (folder.equals("maps/") && extra != null)
                list.add(new GameFiles.Entry(extra, extra, false, 1, 0));
            return list;
        }

        public InputStream open(String file) {
            byte[] data = files.get(file);
            return new ByteArrayInputStream(data, 0, shortRead ? 0 : data.length) {
                public long skip(long n) {
                    skipped += n;
                    return super.skip(n);
                }
            };
        }
    }

    private static void copy(File parent) throws IOException {
        Folder folder = new Folder();
        for (String missing : GameFiles.required) {
            byte[] saved = folder.files.remove(missing);
            assert new GameFiles(folder, "").missing().equals(missing);
            folder.files.put(missing, saved);
        }
        for (String unsafe : new String[] {"..", "a/b", "foo\\bar", "mainmenu.map"}) {
            folder.extra = unsafe;
            try {
                new GameFiles(folder, "");
                throw new AssertionError();
            } catch (IOException expected) {}
        }
        folder.extra = null;
        byte[] level = folder.files.remove("maps/level.map");
        assert new GameFiles(folder, "").missing().equals("maps/*.map");
        folder.files.put("maps/level.map", level);
        GameFiles source = new GameFiles(folder, "");
        assert source.missing() == null;
        Copy first = new Copy(parent);
        File game = first.installed();
        try {
            first.run(source, "one", 10, (total, left) -> {});
            throw new AssertionError();
        } catch (Copy.NoRoom expected) {
            assert expected.shortfall == 899995;
        }
        assert !game.exists();
        System.out.println("PASS missing files, unsafe names, duplicates, optional films and free space");

        first.run(source, "one", 1000000, (total, left) -> {
            if (left < 800000)
                first.stopped = true;
        });
    }

    private static void resume(File parent) throws IOException {
        Folder folder = new Folder();
        Copy next = new Copy(parent);
        File game = next.installed();
        assert !game.exists();
        assert !new File(parent, "incoming/ready/maps/level.map").exists();
        long[] previous = {800000};
        next.run(new GameFiles(folder, ""), "one", 800000, (total, left) -> {
            assert total == 900005 && left <= previous[0];
            previous[0] = left;
        });
        assert previous[0] == 0 && folder.skipped > 0;
        assert GameFiles.check(game) == null && !new File(game, "other").exists();
        File level = new File(game, "maps/level.map");
        assert Arrays.equals(folder.files.get("maps/level.map"), Files.readAllBytes(level.toPath()));
        System.out.println("PASS cancellation, byte resume, progress, cable check and published files");

        folder.shortRead = true;
        folder.files.put("bink/movie.bik", new byte[] {1,2,3});
        try {
            next.run(new GameFiles(folder, ""), "two", 1000000, (total, left) -> {});
            throw new AssertionError();
        } catch (EOFException expected) {}
        assert level.exists() && !new File(game, "bink").exists();
        assert game.renameTo(new File(parent, "previous"));
        assert next.installed().exists();
        folder.shortRead = false;
        next.run(new GameFiles(folder, ""), "two", 1000000, (total, left) -> {});
        assert new File(game, "bink/movie.bik").length() == 3;
        next.delete();
        assert parent.list().length == 0;
        System.out.println("PASS interrupted replacement, rollback, films and deletion");
    }

    private static void pads() {
        Slots slots = new Slots(() -> {});
        for (int i = 0; i < 4; i++)
            assert slots.connect(i + 10, "pad" + i) == i;
        assert slots.connect(80, "extra") == -1;
        slots.remove(11);
        slots.remove(13);
        assert slots.connect(77, "pad3") == 3;
        assert slots.connect(80, "extra") == 1;
        assert slots.find(12) == 2 && slots.find(11) == -1;
        Pad pad = new Pad();
        pad.stick(0, .13f, .15f);
        pad.stick(1, -1, 0);
        pad.stick(2, -1, .1f);
        pad.stick(3, 1, .1f);
        pad.direction(-1, 0);
        pad.key(0, true);
        pad.key(8, true);
        pad.key(12, true);
        pad.trigger(0, .5f);
        pad.trigger(1, 1);
        pad.key(14, true);
        assert pad.snapshot()[7] == 255;
        pad.key(14, false);
        assert Arrays.equals(pad.snapshot(), new int[]{5,255,0,0,0,255,0,128,255,0,32767,-32768,-32768});
        System.out.println("PASS four slots, reconnection, hats, keys, triggers, dead zones and stick signs");

        Bridge.load();
        assert Bridge.start("/game/🎮", "/saves") == 0;
        Bridge.pad(2, pad.snapshot());
        assert !Bridge.ended() && !Bridge.preparing();
        assert !Bridge.film(true) && Bridge.preparing();
        assert Bridge.film(true) && !Bridge.preparing();
        assert Bridge.rumble(2) == 65535;
        Bridge.pad(2, null);
        assert Bridge.rumble(2) == 0;
        assert Bridge.pause() == 0 && Bridge.resume() == 0;
        assert Bridge.stop() == 0 && Bridge.ended() && Bridge.result() == 2;
        String log = Report.tail(new String(Bridge.last(), java.nio.charset.StandardCharsets.UTF_8), 2);
        assert log.contains("fixed place 0x1+2");
        assert log.contains("low map (hex start+bytes) 123+abc 1000000+2000000(free list - test)") && log.contains("ended with status 2");
        assert !Report.tail(log, 0).contains("low map");
        String report = Report.make("build", "phone", "17", "driver", log);
        assert !report.contains("Private") && report.contains("driver") && report.contains("phone");
        System.out.println("PASS JNI UTF-8, lifecycle, film tap, pad bytes, motors, report privacy and low map");
    }

    private static void reports(File folder) throws IOException {
        Bridge.load();
        assert Bridge.start("/game/🎮", "/saves") == 0;
        LastRun run = new LastRun(folder);
        assert run.read().isEmpty();
        run.start();
        String saved = new LastRun(folder).read();
        assert saved.startsWith("Run cut off") && !saved.contains("Private");
        assert saved.contains("Pictures 17, menus 3 mean 17 ms, levels 2 mean 34 ms");
        assert saved.contains("Time in ms, game 32, vertex 7, drawing 35, driver 22, chip wait 15, showing 6, pacing 1");
        assert saved.contains("First picture pending, programs 5");
        assert Bridge.stop() == 0;
        String end = run.finish(LastRun.Ending.PLAYER, Bridge.result());
        assert end.startsWith("Run ended by the player") && end.contains("First picture 3500 ms, programs 5");
        File file = new File(folder, "last-run.txt");
        assert !new String(Files.readAllBytes(file.toPath()), "UTF-8").contains("Private");
        try (FileWriter out = new FileWriter(file, true)) {
            out.write("Pictures 1, menus Private, levels 0\nTime in ms, game 0, vertex Player\n" +
                    "First picture 3500 ms, programs 5 level.map\nwindow: /Private/maps\n");
        }
        assert new LastRun(folder).read().equals(end);
        assert new LastRun(folder).finish(LastRun.Ending.GAME, 2).startsWith("Run ended by itself");
        Files.delete(file.toPath());
        System.out.println("PASS saved cut-off, player and game endings, picture times and privacy on write and read");
    }

    public static void main(String[] args) throws IOException {
        File parent = Files.createTempDirectory("copy").toFile();
        try {
            copy(parent);
            throw new AssertionError();
        } catch (InterruptedIOException stopped) {}
        resume(parent);
        reports(parent);
        Files.delete(parent.toPath());
        TouchTest.run();
        pads();
    }
}
