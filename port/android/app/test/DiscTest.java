// Test DiscImage, which reads the player's disc image from an open document: the list of its files, what the player reads
// about a file that the game cannot play from, and the copy of its files with progress, stop and resume.
// Then test that a player who plays from a disc image can install map packs alone.
// discs.py makes the images and the same files in a folder. An open file stands in for the document that Android gives.
package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.*;

final class DiscTest {
    private static final long PLENTY = 1L << 40;

    // The number of an open file, as ParcelFileDescriptor.getFd gives it (game.c).
    static native int number(FileDescriptor descriptor);

    private static DiscImage open(File image) throws IOException {
        FileInputStream document = new FileInputStream(image);
        return new DiscImage(document, document.getChannel(), number(document.getFD()), image.getName());
    }

    // The bytes of every file below a folder, by its path.
    private static Map<String, byte[]> contents(File folder, String path) throws IOException {
        Map<String, byte[]> found = new TreeMap<>();
        for (File file : folder.listFiles()) {
            if (file.isDirectory())
                found.putAll(contents(file, path + file.getName() + "/"));
            else
                found.put(path + file.getName(), Files.readAllBytes(file.toPath()));
        }
        return found;
    }

    private static boolean same(Map<String, byte[]> one, Map<String, byte[]> other) {
        if (!one.keySet().equals(other.keySet()))
            return false;
        for (String path : one.keySet())
            if (!Arrays.equals(one.get(path), other.get(path)))
                return false;
        return true;
    }

    // The game's files in the image are those of the folder, with nothing else of the disc.
    private static void list(File discs) throws IOException {
        try (DiscImage image = open(new File(discs, "whole.iso"))) {
            GameFiles files = image.files();
            assert files.missing() == null && image.hasFilms() && files.packs().isEmpty();
            Map<String, byte[]> read = new TreeMap<>();
            for (String path : files.files.keySet()) {
                InputStream in = image.open(files.files.get(path).id);
                ByteArrayOutputStream bytes = new ByteArrayOutputStream();
                byte[] block = new byte[4099];
                for (int count; (count = in.read(block)) != -1;)
                    bytes.write(block, 0, count);
                assert in.read() == -1 && in.skip(5) == 0;
                read.put(path, bytes.toByteArray());
            }
            assert same(read, contents(new File(discs, "files"), ""));
            // This map is 2056 bytes long (port/test_discs.py). A skip stops at its end.
            InputStream in = image.open("maps/b.map");
            assert in.skip(5000) == 2056 && in.read() == -1;
        }
        try (DiscImage image = open(new File(discs, "filmless.iso"))) {
            assert !image.hasFilms() && image.files().missing() == null;
        }
        System.out.println("PASS the files in a disc image, their bytes, and an image without films");
    }

    private static String refusal(DiscSource source) throws IOException {
        try {
            source.open().close();
        } catch (DiscImage.Unusable error) {
            return error.getMessage();
        }
        return "";
    }

    private interface DiscSource { DiscImage open() throws IOException; }

    // Check that each rejected image's message contains the words that discs.py writes beside the image.
    // Also check the message for a document that can be read only from beginning to end and check that it closes.
    private static void refuse(File discs, File folder) throws Exception {
        int count = 0;
        for (File image : discs.listFiles()) {
            File words = new File(discs, image.getName().replace(".iso", ".txt"));
            if (!image.getName().endsWith(".iso") || !words.exists())
                continue;
            String wanted = new String(Files.readAllBytes(words.toPath()), StandardCharsets.UTF_8);
            String said = refusal(() -> open(image));
            assert said.contains(wanted) : image.getName() + ": " + said;
            count++;
        }
        // As many as discs.py makes with refused().
        assert count == 8;
        // A document from a cloud can be a pipe, which has no places to read at.
        File pipe = new File(folder, "from a cloud.iso");
        assert new ProcessBuilder("mkfifo", pipe.getPath()).start().waitFor() == 0;
        RandomAccessFile document = new RandomAccessFile(pipe, "rw");
        String said = refusal(() -> new DiscImage(document, document.getChannel(), number(document.getFD()), pipe.getName()));
        assert said.startsWith("from a cloud.iso can only be read from its beginning to its end") : said;
        assert !document.getChannel().isOpen();
        Files.delete(pipe.toPath());
        System.out.println("PASS what the player reads of files that are no whole image, and of a document with no places in it");
    }

    // Copy the files out, stop in the largest map and go on with that one from its start.
    private static void extract(File discs, File parent) throws IOException {
        Copy copy = new Copy(parent);
        File game = copy.installed();
        long[] left = {0};
        try (DiscImage image = open(new File(discs, "whole.iso"))) {
            long all = image.files().bytes();
            try {
                copy.installGame(image.files(), "an image", () -> 1000, (total, rest) -> {});
                throw new AssertionError();
            } catch (Copy.NoRoom expected) {
                assert expected.shortfall == all - 1000;
            }
            copy.installGame(image.files(), "an image", () -> PLENTY, (total, rest) -> {
                assert total == all;
                left[0] = rest;
                copy.stopRequested = rest < all / 2;
            });
            throw new AssertionError();
        } catch (InterruptedIOException stopped) {
            assert left[0] > 0 && !game.exists();
        }
        long partialBytes = 0;
        for (byte[] bytes : contents(new File(parent, "incoming/parts"), "").values())
            partialBytes += bytes.length;
        assert partialBytes > 0;
        long toCopy = left[0] + partialBytes;
        // The app was closed meanwhile, and the document is opened anew.
        try (DiscImage image = open(new File(discs, "whole.iso"))) {
            long[] first = {-1};
            new Copy(parent).installGame(image.files(), "an image", () -> toCopy, (total, rest) -> {
                if (first[0] < 0)
                    first[0] = rest;
            });
            assert first[0] == toCopy;
        }
        assert same(contents(game, ""), contents(new File(discs, "files"), ""));
        assert GameFiles.check(game) == null && !GameFiles.installed(game).onlyPacks();
        new Copy(parent).delete();
        System.out.println("PASS the copy out of a disc image: space, progress, stop and resume");
    }

    // Check that map packs install without any other copied game files.
    private static void packsAlone(File parent) throws IOException {
        File chosen = new File(parent, "chosen");
        File pack = new File(chosen, "content/one");
        assert pack.mkdirs();
        File[] packFiles = {new File(pack, "patch.lvl"), new File(pack, "x.map")};
        for (File file : packFiles)
            Files.write(file.toPath(), new byte[] {1});
        GameFiles packs = GameFiles.packs(GameFiles.disk(), chosen.getPath());
        new Copy(parent).installPacks(packs, "packs", () -> PLENTY, (total, rest) -> {});
        GameFiles installed = GameFiles.installed(new Copy(parent).installed());
        assert installed.onlyPacks() && installed.packs().equals(Collections.singleton("content/one"));
        new Copy(parent).delete();
        for (File file : packFiles)
            Files.delete(file.toPath());
        for (File folder = pack; !folder.equals(parent); folder = folder.getParentFile())
            Files.delete(folder.toPath());
        System.out.println("PASS map packs beside a disc image, with no copied game files");
    }

    static void run(File discs, File parent) throws Exception {
        Bridge.load();
        list(discs);
        refuse(discs, parent);
        extract(discs, parent);
        packsAlone(parent);
        assert parent.list().length == 0;
    }
}
