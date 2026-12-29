// Copy and install the player's game files or map packs. Start at installGame
// or installPacks. installed recovers an installation that stops between renames.
// Under incoming, parts holds files being copied and ready holds finished files.
// A stopped copy resumes with the unfinished files if the selection and its
// inventory still match.
// Keep incoming, the installed game and its backup on one volume so a rename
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

    private final File game, previousGame, incoming, ready, parts, packs, packBackups;
    private final byte[] buffer = new byte[256 * 1024];
    volatile boolean stopRequested;

    // Return the installation path without recovering or changing anything on disk.
    static File gameFolder(File parent) {
        return new File(parent, "game");
    }

    Copy(File parent) {
        game = gameFolder(parent);
        previousGame = new File(parent, "previous");
        incoming = new File(parent, "incoming");
        ready = new File(incoming, "ready");
        parts = new File(incoming, "parts");
        packs = new File(game, GameFiles.content);
        packBackups = new File(incoming, "previous");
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
        remove(previousGame);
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
        if (previousGame.exists()) {
            if (game.exists()) {
                File inherited = new File(previousGame, GameFiles.content);
                if (inherited.isDirectory() && !packs.exists())
                    move(inherited, packs);
                remove(previousGame);
            } else {
                move(previousGame, game);
            }
        }
        if (packBackups.exists()) {
            File[] backups = packBackups.listFiles();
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

    // Returns whether a file in ready is finished. Each one was on the storage in full
    // before it came there, but it counts only if its size matches the selection.
    private static boolean complete(File file, long bytes) {
        return file.isFile() && file.length() == bytes;
    }

    // Copies the whole selection into "ready". Files that the last try finished stay.
    // The one that it was in the middle of is copied from its start again: if the phone
    // loses its power, a half file can keep its length and still lack some of its bytes.
    private void fetch(GameFiles source, String location, LongSupplier space, Progress bar) throws IOException {
        checkStop();
        installed();
        prepare(source, location);
        remove(parts);
        long total = source.bytes(), left = 0;
        for (String path : source.files.keySet()) {
            checkStop();
            long length = source.files.get(path).bytes;
            if (!complete(new File(ready, path), length))
                left += length;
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
                 FileOutputStream out = new FileOutputStream(part)) {
                long copied = 0;
                int count;
                while ((count = in.read(buffer)) != -1) {
                    checkStop();
                    if (count > file.bytes - copied)
                        throw new IOException();
                    out.write(buffer, 0, count);
                    copied += count;
                    left -= count;
                    bar.update(total, left);
                }
                if (copied != file.bytes)
                    throw new EOFException();
                out.getFD().sync();
            }
            move(part, done);
        }
        checkStop();
    }

    // Put a complete folder in place and recover the backup if the second rename fails.
    private void replaceFolder(File replacement, File destination, File backup) throws IOException {
        if (destination.exists())
            move(destination, backup);
        try {
            move(replacement, destination);
        } finally {
            installed();
        }
    }

    // The game's files in place of the ones that are there. Packs that were
    // added to those stay, unless the new files bring their own.
    void installGame(GameFiles source, String location, LongSupplier space, Progress bar) throws IOException {
        if (source.missing() != null)
            throw new IOException();
        fetch(source, location, space, bar);
        replaceFolder(ready, game, previousGame);
        remove(incoming);
    }

    // Map packs beside the maps that are there, or alone, for a game that plays from a disc image.
    // A same-named folder in content is replaced in full.
    void installPacks(GameFiles source, String location, LongSupplier space, Progress bar) throws IOException {
        if (source.packs().isEmpty())
            throw new IOException();
        fetch(source, location, space, bar);
        Files.createDirectories(packs.toPath());
        Files.createDirectories(packBackups.toPath());
        File replacements = new File(ready, GameFiles.content);
        for (String name : source.packFolders())
            replaceFolder(new File(replacements, name), new File(packs, name), new File(packBackups, name));
        remove(incoming);
    }
}
