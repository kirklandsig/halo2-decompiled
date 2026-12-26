// Check a picker selection or a cable install and list the files the game uses.
// Keep paths relative to the game folder and compare names in lower case.
package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.file.Files;
import java.util.*;

final class GameFiles {
    interface Tree {
        List<Entry> children(String folder) throws IOException;
        InputStream open(String file) throws IOException;
    }

    static final class Entry {
        final String name, id;
        final boolean folder;
        final long bytes, modified;

        Entry(String name, String id, boolean folder, long bytes, long modified) {
            this.name = name;
            this.id = id;
            this.folder = folder;
            this.bytes = bytes;
            this.modified = modified;
        }
    }

    static final String level = "maps/*.map";
    // The folder of the player's map packs and the files that mark a pack,
    // either or both (port/runtime/map_packs.c). The launcher looks one or
    // two folders below content.
    static final String content = "content";
    private static final String marker = content + "/[^/]+/([^/]+/)?patch(_v3)?\\.lvl";
    private static final int packDepth = 2;
    static final String[] required = {
        "default.xbe", "maps/mainmenu.map", "maps/shared.map",
        "maps/single_player_shared.map", "maps/fonts/font_table.txt"
    };

    final Tree tree;
    final SortedMap<String, Entry> files = new TreeMap<>();
    private final Set<String> folders = new HashSet<>();
    private long total;

    GameFiles(Tree tree, String root) throws IOException {
        this.tree = tree;
        scan(root, "", Integer.MAX_VALUE);
        finishScan();
    }

    private GameFiles(Tree tree) {
        this.tree = tree;
    }

    // The packs alone, from the folder "content", the one it is in, or any
    // other with a folder for each pack.
    static GameFiles packs(Tree tree, String root) throws IOException {
        String folder = root;
        for (Entry item : tree.children(root))
            if (item.folder && item.id != null && content.equalsIgnoreCase(item.name))
                folder = item.id;
        GameFiles found = new GameFiles(tree);
        found.scan(folder, content + "/", packDepth);
        found.finishScan();
        return found;
    }

    private void scan(String folder, String prefix, int depth) throws IOException {
        if (!folders.add(folder) || prefix.length() > 512)
            throw new IOException();
        Set<String> names = new HashSet<>();
        for (Entry item : tree.children(folder)) {
            if (item.name == null || item.id == null)
                continue;
            String name = item.name.toLowerCase(Locale.ROOT);
            if (prefix.isEmpty() && !name.equals("default.xbe") && !name.equals("maps") && !name.equals("bink") &&
                    !name.equals(content))
                continue;
            if (name.isEmpty() || name.equals(".") || name.equals("..") || name.contains("/") ||
                    name.contains("\\") || name.indexOf(0) >= 0 || !names.add(name))
                throw new IOException();
            String path = prefix + name;
            if (!item.folder)
                files.put(path, item);
            else if (depth > 0)
                scan(item.id, path + "/", path.equals(content) ? packDepth : depth - 1);
        }
    }

    private void finishScan() throws IOException {
        Set<String> packs = packFolders();
        files.remove(content);
        files.keySet().removeIf(path -> path.startsWith(content + "/") && !packs.contains(packFolder(path)));
        // Reject an incomplete inventory before the launcher gives up the
        // previous selection and the copy worker removes its partial files.
        for (Entry file : files.values()) {
            if (file.bytes < 0 || file.bytes > Long.MAX_VALUE - total)
                throw new IOException();
            total += file.bytes;
        }
    }

    long bytes() {
        return total;
    }

    private static String packFolder(String path) {
        return path.split("/")[1];
    }

    // The folders in content that hold a pack, or folders with one each.
    Set<String> packFolders() {
        Set<String> folders = new TreeSet<>();
        for (String pack : packs())
            folders.add(packFolder(pack));
        return folders;
    }

    // The packs' own folders. A pack may have one of the two files or both.
    Set<String> packs() {
        Set<String> packs = new TreeSet<>();
        for (String path : files.keySet())
            if (path.matches(marker))
                packs.add(path.substring(0, path.lastIndexOf('/')));
        // The game does not look for packs inside a pack.
        packs.removeIf(pack -> packs.contains(pack.substring(0, pack.lastIndexOf('/'))));
        return packs;
    }

    String missing() {
        for (String path : required) {
            Entry file = files.get(path);
            if (file == null || file.bytes == 0)
                return path;
        }
        // The three required maps alone can reach the menu but have no level.
        int maps = 0;
        for (String path : files.keySet())
            if (path.matches("maps/[^/]+\\.map") && files.get(path).bytes > 0)
                maps++;
        return maps > 3 ? null : level;
    }

    static String check(File game) throws IOException {
        return installed(game).missing();
    }

    static GameFiles installed(File game) throws IOException {
        Tree disk = new Tree() {
            public List<Entry> children(String path) throws IOException {
                File[] files = new File(path).listFiles();
                if (files == null)
                    throw new IOException();
                List<Entry> entries = new ArrayList<>();
                for (File file : files) {
                    if (Files.isSymbolicLink(file.toPath()) || !file.canRead())
                        throw new IOException();
                    entries.add(new Entry(file.getName(), file.getPath(), file.isDirectory(),
                            file.length(), file.lastModified()));
                }
                return entries;
            }

            public InputStream open(String path) throws IOException {
                return new FileInputStream(path);
            }
        };
        return new GameFiles(disk, game.getPath());
    }
}
