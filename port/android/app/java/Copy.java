package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.file.Files;
import java.util.Arrays;

// All three directories are siblings so publishing a file or a tree is a rename.
final class Copy {
    interface Progress {
        void update(long total, long left);
    }

    static final class NoRoom extends IOException {
        final long shortfall;
        NoRoom(long bytes) { shortfall = bytes; }
    }

    private final File game, old, incoming, ready, parts;
    private final byte[] buffer = new byte[256 * 1024];
    volatile boolean stopped;

    Copy(File parent) {
        game = new File(parent, "game");
        old = new File(parent, "previous");
        incoming = new File(parent, "incoming");
        ready = new File(incoming, "ready");
        parts = new File(incoming, "parts");
    }

    private static void remove(File file) throws IOException {
        if (!Files.isSymbolicLink(file.toPath()) && file.isDirectory()) {
            File[] children = file.listFiles();
            if (children == null)
                throw new IOException();
            for (File child : children)
                remove(child);
        }
        Files.deleteIfExists(file.toPath());
    }

    void delete() throws IOException {
        remove(incoming);
        remove(old);
        remove(game);
    }

    private static void move(File from, File to) throws IOException {
        if (!from.renameTo(to))
            throw new IOException();
    }

    File installed() throws IOException {
        // A process kill can fall between the two directory renames.
        if (old.exists()) {
            if (game.exists())
                remove(old);
            else
                move(old, game);
        }
        return game;
    }

    private void checkStop() throws InterruptedIOException {
        if (stopped)
            throw new InterruptedIOException();
    }

    private void prepare(GameFiles source, String location) throws IOException {
        // Resume only the same selection with the same inventory.
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        DataOutputStream plan = new DataOutputStream(bytes);
        plan.writeUTF(location);
        for (String path : source.files.keySet()) {
            GameFiles.Entry file = source.files.get(path);
            plan.writeUTF(path);
            plan.writeUTF(file.id);
            plan.writeLong(file.bytes);
            plan.writeLong(file.modified);
        }
        File index = new File(incoming, "index");
        byte[] contents = bytes.toByteArray();
        if (index.isFile() && index.length() == contents.length &&
                Arrays.equals(Files.readAllBytes(index.toPath()), contents))
            return;
        remove(incoming);
        Files.createDirectories(incoming.toPath());
        Files.write(index.toPath(), contents);
    }

    // Copies the whole selection into "ready", or goes on where the last try ended.
    private void fetch(GameFiles source, String location, long available, Progress bar) throws IOException {
        checkStop();
        installed();
        prepare(source, location);
        long total = 0, left = 0;
        for (String path : source.files.keySet()) {
            checkStop();
            long length = source.files.get(path).bytes;
            if (length < 0 || length > Long.MAX_VALUE - total)
                throw new IOException();
            total += length;
            File done = new File(ready, path);
            if (done.isFile() && done.length() == length)
                continue;
            File part = new File(parts, path);
            if (part.length() > length)
                remove(part);
            left += length - part.length();
        }
        if (left > available)
            throw new NoRoom(left - available);
        bar.update(total, left);
        for (String path : source.files.keySet()) {
            checkStop();
            GameFiles.Entry file = source.files.get(path);
            File done = new File(ready, path);
            if (done.isFile() && done.length() == file.bytes)
                continue;
            File part = new File(parts, path);
            Files.createDirectories(part.getParentFile().toPath());
            Files.createDirectories(done.getParentFile().toPath());
            try (InputStream in = source.tree.open(file.id);
                 FileOutputStream out = new FileOutputStream(part, true)) {
                long offset = part.length();
                // A document provider may give us a pipe instead of a seekable file.
                for (long skip = offset; skip > 0;) {
                    checkStop();
                    long count = in.skip(skip);
                    if (count == 0)
                        count = in.read(buffer, 0, (int)Math.min(skip, buffer.length));
                    if (count <= 0)
                        throw new EOFException();
                    skip -= count;
                }
                int count;
                while ((count = in.read(buffer)) != -1) {
                    checkStop();
                    if (count > file.bytes - offset)
                        throw new IOException();
                    out.write(buffer, 0, count);
                    offset += count;
                    left -= count;
                    bar.update(total, left);
                }
                if (offset != file.bytes)
                    throw new EOFException();
                out.getFD().sync();
            }
            move(part, done);
        }
        checkStop();
    }

    // The game's files in place of the ones that are there. Packs that were
    // added to those stay, unless the new files bring their own.
    void run(GameFiles source, String location, long available, Progress bar) throws IOException {
        if (source.missing() != null)
            throw new IOException();
        fetch(source, location, available, bar);
        File packs = new File(game, GameFiles.content);
        if (packs.exists() && source.packs().isEmpty())
            move(packs, new File(ready, GameFiles.content));
        if (game.exists())
            move(game, old);
        try {
            move(ready, game);
        } finally {
            installed();
        }
        remove(incoming);
    }

    // Map packs beside the maps that are there. One of the same name is replaced.
    void add(GameFiles source, String location, long available, Progress bar) throws IOException {
        if (source.packs().isEmpty() || !game.exists())
            throw new IOException();
        fetch(source, location, available, bar);
        File packs = new File(game, GameFiles.content);
        Files.createDirectories(packs.toPath());
        for (String name : source.packFolders()) {
            File place = new File(packs, name);
            remove(place);
            move(new File(new File(ready, GameFiles.content), name), place);
        }
        remove(incoming);
    }
}
