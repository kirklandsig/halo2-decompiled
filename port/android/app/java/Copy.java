// Copy a selection into staging and resume it if the inventory still matches.
// Keep staging, the installed game and its backup on one volume so a rename
// can put a complete file or folder in place.
package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.function.LongSupplier;

final class Copy {
    interface Progress {
        void update(long total, long left);
    }

    static final class NoRoom extends IOException {
        final long shortfall;
        NoRoom(long bytes) { shortfall = bytes; }
    }

    private final File game, old, incoming, ready, parts, packs, oldPacks;
    private final byte[] buffer = new byte[256 * 1024];
    volatile boolean stopRequested;

    // Return the installation path without recovering or changing anything on disk.
    static File gameFolder(File parent) {
        return new File(parent, "game");
    }

    Copy(File parent) {
        game = gameFolder(parent);
        old = new File(parent, "previous");
        incoming = new File(parent, "incoming");
        ready = new File(incoming, "ready");
        parts = new File(incoming, "parts");
        packs = new File(game, GameFiles.content);
        oldPacks = new File(incoming, "previous");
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

    // Recover an interrupted game or map pack installation and return the game
    // folder's path. The folder may not exist yet.
    // Android can kill the process between two directory renames. Keep the
    // previous copy until its replacement and any inherited packs are in place.
    File installed() throws IOException {
        if (old.exists()) {
            if (game.exists()) {
                File inherited = new File(old, GameFiles.content);
                if (inherited.isDirectory() && !packs.exists())
                    move(inherited, packs);
                remove(old);
            } else {
                move(old, game);
            }
        }
        if (oldPacks.exists()) {
            File[] backups = oldPacks.listFiles();
            if (backups == null)
                throw new IOException();
            for (File backup : backups) {
                File place = new File(packs, backup.getName());
                if (place.exists())
                    remove(backup);
                else
                    move(backup, place);
            }
        }
        return game;
    }

    private void checkStop() throws InterruptedIOException {
        if (stopRequested)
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

    // A file in ready is complete only if its size matches the selection.
    private static boolean complete(File file, long bytes) {
        return file.isFile() && file.length() == bytes;
    }

    // Copies the whole selection into "ready", or goes on where the last try ended.
    private void fetch(GameFiles source, String location, LongSupplier space, Progress bar) throws IOException {
        checkStop();
        installed();
        prepare(source, location);
        long total = source.bytes(), left = 0;
        for (String path : source.files.keySet()) {
            checkStop();
            long length = source.files.get(path).bytes;
            if (complete(new File(ready, path), length))
                continue;
            File part = new File(parts, path);
            if (part.length() > length)
                remove(part);
            left += length - part.length();
        }
        // Changing the selection can free several gigabytes in prepare.
        long available = space.getAsLong();
        if (available < 0 && left > Long.MAX_VALUE + available)
            throw new IOException();
        if (left > available)
            throw new NoRoom(left - available);
        bar.update(total, left);
        for (String path : source.files.keySet()) {
            checkStop();
            GameFiles.Entry file = source.files.get(path);
            File done = new File(ready, path);
            if (complete(done, file.bytes))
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
    void installGame(GameFiles source, String location, LongSupplier space, Progress bar) throws IOException {
        if (source.missing() != null)
            throw new IOException();
        fetch(source, location, space, bar);
        if (game.exists())
            move(game, old);
        try {
            move(ready, game);
        } finally {
            installed();
        }
        remove(incoming);
    }

    // Map packs beside the maps that are there, or alone, for a game that plays from a disc image.
    // A same-named folder in content is replaced in full.
    void installPacks(GameFiles source, String location, LongSupplier space, Progress bar) throws IOException {
        if (source.packs().isEmpty())
            throw new IOException();
        fetch(source, location, space, bar);
        Files.createDirectories(packs.toPath());
        Files.createDirectories(oldPacks.toPath());
        File replacements = new File(ready, GameFiles.content);
        for (String name : source.packFolders()) {
            File place = new File(packs, name);
            if (place.exists())
                move(place, new File(oldPacks, name));
            try {
                move(new File(replacements, name), place);
            } finally {
                installed();
            }
        }
        remove(incoming);
    }
}
