// Show the game's files inside an open image of the player's disc.
// The native bridge reads the disc's own list of files and says what is wrong
// with an image that the game cannot play from. Copy takes the files out
// through GameFiles, as it does from a folder.
package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;
import java.util.*;

final class DiscImage implements GameFiles.Tree, Closeable {
    // The game cannot play from this file. The message says why, in words for the player.
    static final class Unusable extends IOException {
        Unusable(String why) { super(why); }
    }

    // Where a file lies in the image, in bytes.
    private static final class Place {
        final long start, bytes;

        Place(long start, long bytes) {
            this.start = start;
            this.bytes = bytes;
        }
    }

    private final Closeable document;
    private final FileChannel channel;
    private final SortedMap<String, Place> places = new TreeMap<>();

    // Reads the list of files. The document belongs to this object and is closed with it, also when it is unusable.
    // The descriptor belongs to the channel. The name is for messages and can be a fallback (ImageChoice).
    DiscImage(Closeable document, FileChannel channel, int descriptor, String name) throws IOException {
        this.document = document;
        this.channel = channel;
        String[] lines = new String(Bridge.image(descriptor, name.getBytes(StandardCharsets.UTF_8)),
                StandardCharsets.UTF_8).split("\n");
        if (!lines[0].equals("whole")) {
            close();
            throw new Unusable(lines.length > 1 ? lines[1] : lines[0]);
        }
        for (int i = 1; i < lines.length; i++) {
            String[] words = lines[i].split(" ", 3);
            places.put(words[2], new Place(Long.parseLong(words[0]), Long.parseLong(words[1])));
        }
    }

    // The game's files, as a copy takes them.
    GameFiles files() throws IOException {
        return new GameFiles(this, "");
    }

    boolean hasFilms() {
        for (String path : places.keySet())
            if (path.toLowerCase(Locale.ROOT).startsWith("bink/"))
                return true;
        return false;
    }

    long bytes() throws IOException {
        return channel.size();
    }

    public String name(String folder) {
        return new File(folder).getName();
    }

    // Lists what lies directly in a folder of the image.
    // A file ID is its path. A folder ID is its path with a trailing slash. The ID of the whole image is empty.
    // No time of a change is known here. Where the file begins stands in its place, and Copy compares it before it
    // goes on with an earlier copy.
    public List<GameFiles.Entry> children(String folder) throws IOException {
        List<GameFiles.Entry> entries = new ArrayList<>();
        Set<String> folders = new HashSet<>();
        for (Map.Entry<String, Place> file : places.entrySet()) {
            String path = file.getKey();
            if (!path.startsWith(folder))
                continue;
            int slash = path.indexOf('/', folder.length());
            if (slash < 0) {
                String name = path.substring(folder.length());
                entries.add(new GameFiles.Entry(name, path, false, file.getValue().bytes, file.getValue().start));
            } else {
                String child = path.substring(folder.length(), slash);
                if (folders.add(child))
                    entries.add(new GameFiles.Entry(child, path.substring(0, slash + 1), true, 0, 0));
            }
        }
        return entries;
    }

    // A file's own bytes. Each read names its place, so no two streams disturb each other.
    public InputStream open(String file) throws IOException {
        Place place = places.get(file);
        if (place == null)
            throw new FileNotFoundException();
        return new InputStream() {
            private long at;

            public int read() throws IOException {
                byte[] one = new byte[1];
                return read(one, 0, 1) < 0 ? -1 : one[0] & 0xff;
            }

            public int read(byte[] to, int offset, int count) throws IOException {
                if (count == 0)
                    return 0;
                if (at == place.bytes)
                    return -1;
                int got = channel.read(ByteBuffer.wrap(to, offset, (int)Math.min(count, place.bytes - at)), place.start + at);
                if (got > 0)
                    at += got;
                return got;
            }
        };
    }

    public void close() throws IOException {
        document.close();
    }
}
