// List the game's files, check for missing files and find map packs.
// Start with GameFiles(Tree, String) for a whole game and missing() for the first missing file.
// Use packs(Tree, String) for map packs alone. Both searches record in leftOut the faults they find
// in possible packs they examine.
// Files come from a folder in Android's picker, a disc image or the installed copy.
// The player can also put the installed copy there by cable.
// Keep paths relative to the game folder and compare names in lower case.
package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.file.Files;
import java.util.*;

final class GameFiles {
    // Where the files come from: a folder of Android's picker, a disc image, or a folder on disk.
    // name gives a folder's own name, children what lies directly in it, and open a file's bytes.
    // Each takes an ID that only this Tree can read: the one of the first folder, or an Entry's id.
    interface Tree {
        String name(String folder) throws IOException;
        List<Entry> children(String folder) throws IOException;
        InputStream open(String file) throws IOException;
    }

    // A file or folder as a Tree lists it. bytes is below zero if the size is not known.
    // Copy compares modified with the earlier copy. It need not be a time or change with the file.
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

    enum Fault { TOO_DEEP, PACKED, NO_LIST, NO_MAP }

    private static final int MAX_FOLDER_PATH_LENGTH = 512;
    static final String level = "maps/*.map";
    // The folder of the player's map packs. The game finds a pack at most
    // packDepth folders below it (PACK_DEPTH, port/runtime/map_packs.c). As
    // many further ones are looked through for one that lies too deep.
    static final String content = "content";
    static final int packDepth = 4;
    private static final List<String> used = Arrays.asList("default.xbe", "maps", "bink", content);
    static final String[] required = {
        "default.xbe", "maps/mainmenu.map", "maps/shared.map",
        "maps/single_player_shared.map", "maps/fonts/font_table.txt"
    };

    final Tree tree;
    final SortedMap<String, Entry> files = new TreeMap<>();
    // Folders below content with something of a pack that the game could not play, and why.
    final SortedMap<String, Fault> leftOut = new TreeMap<>();
    private final Set<String> folders = new HashSet<>();
    private long total;

    GameFiles(Tree tree, String root) throws IOException {
        this.tree = tree;
        scan(root, "");
        addUp();
    }

    private GameFiles(Tree tree) {
        this.tree = tree;
    }

    // The packs alone, from the folder "content", the one it is in, any other
    // with a folder for each pack, or a pack's own folder.
    static GameFiles packs(Tree tree, String root) throws IOException {
        String folder = root;
        for (Entry item : tree.children(root))
            if (item.folder && item.id != null && content.equalsIgnoreCase(item.name))
                folder = item.id;
        GameFiles found = new GameFiles(tree);
        found.scanPacks(folder, content, 0);
        found.addUp();
        return found;
    }

    // What a folder holds, by its names in lower case. Of the game folder only the four that the game uses.
    // Throws if the folder was read before, if its path is too long, if a name is not safe as a file name, or if two
    // names are the same in lower case.
    private SortedMap<String, Entry> inside(String folder, String path) throws IOException {
        if (!folders.add(folder) || path.length() > MAX_FOLDER_PATH_LENGTH)
            throw new IOException();
        SortedMap<String, Entry> inside = new TreeMap<>();
        for (Entry item : tree.children(folder)) {
            if (item.name == null || item.id == null)
                continue;
            String name = item.name.toLowerCase(Locale.ROOT);
            if (path.isEmpty() && !used.contains(name))
                continue;
            if (!isSafe(name) || inside.put(name, item) != null)
                throw new IOException();
        }
        return inside;
    }

    private static boolean isSafe(String name) {
        return !name.isEmpty() && !name.equals(".") && !name.equals("..") && !name.contains("/") &&
                !name.contains("\\") && name.indexOf(0) < 0;
    }

    private void scan(String folder, String path) throws IOException {
        for (Map.Entry<String, Entry> item : inside(folder, path).entrySet()) {
            String place = path + item.getKey();
            Entry entry = item.getValue();
            if (place.equals(content)) {
                if (entry.folder)
                    scanPacks(entry.id, place, 0);
            } else if (entry.folder) {
                scan(entry.id, place + "/");
            } else {
                files.put(place, entry);
            }
        }
    }

    // Find packs in this folder and its subfolders. Depth counts folders below content.
    // Below the starting folder, either list name stops the search even if fault() rejects the pack.
    // The starting folder itself can hold a pack and folders of other packs.
    private void scanPacks(String folder, String path, int depth) throws IOException {
        SortedMap<String, Entry> inside = inside(folder, path);
        boolean hasPackList = inside.containsKey("patch.lvl") || inside.containsKey("patch_v3.lvl");
        Fault fault = fault(inside, hasPackList, depth);
        String place = path;
        // A pack's files may lie in content itself, or the player chose the pack's own folder. It keeps that folder's name.
        if (depth == 0 && (hasPackList || fault != null)) {
            String name = tree.name(folder).toLowerCase(Locale.ROOT);
            if (!isSafe(name))
                throw new IOException();
            place += "/" + name;
        }
        if (fault != null)
            leftOut.put(place.substring(content.length() + 1), fault);
        for (Map.Entry<String, Entry> item : inside.entrySet()) {
            String name = item.getKey();
            Entry entry = item.getValue();
            if (!entry.folder && hasPackList && fault == null)
                files.put(place + "/" + name, entry);
            else if (entry.folder && (!hasPackList || depth == 0) && depth < 2 * packDepth && !name.startsWith("."))
                scanPacks(entry.id, path + "/" + name, depth + 1);
        }
    }

    // Why the launcher leaves out a possible pack. Null if the names and depth pass or show no sign of a pack.
    // This does not check the contents of the files.
    private static Fault fault(Map<String, Entry> inside, boolean hasPackList, int depth) {
        boolean map = false, packed = false;
        for (String name : inside.keySet()) {
            if (inside.get(name).folder)
                continue;
            map |= name.endsWith(".map");
            // Treat an archive as already unpacked if a file or folder beside it
            // has the same name without the archive extension.
            packed |= name.matches(".*\\.(zip|rar|7z)") && !inside.containsKey(name.substring(0, name.lastIndexOf('.')));
        }
        if (hasPackList)
            return depth > packDepth ? Fault.TOO_DEEP : map ? null : Fault.NO_MAP;
        return map ? Fault.NO_LIST : packed ? Fault.PACKED : null;
    }

    // Add up the file sizes. Reject an unknown size or a total that exceeds
    // Long.MAX_VALUE before the launcher gives up the previous selection
    // and the copy worker removes its partial files.
    private void addUp() throws IOException {
        for (Entry file : files.values()) {
            if (file.bytes < 0 || file.bytes > Long.MAX_VALUE - total)
                throw new IOException();
            total += file.bytes;
        }
    }

    long bytes() {
        return total;
    }

    // The packs' own folders.
    Set<String> packs() {
        Set<String> packs = new TreeSet<>();
        for (String path : files.keySet())
            if (path.startsWith(content + "/"))
                packs.add(path.substring(0, path.lastIndexOf('/')));
        return packs;
    }

    // Whether there is nothing here but map packs, as beside a disc image.
    boolean onlyPacks() {
        for (String path : files.keySet())
            if (!path.startsWith(content + "/"))
                return false;
        return true;
    }

    // The folders in content that are a pack or have some in them.
    Set<String> packFolders() {
        Set<String> folders = new TreeSet<>();
        for (String pack : packs())
            folders.add(pack.split("/")[1]);
        return folders;
    }

    // Return the first required file that is missing or empty.
    // Return level if maps contains no other nonempty .map file besides the three required ones.
    // Return null if both checks pass. This does not check what the extra map contains.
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
        return new GameFiles(disk(), game.getPath());
    }

    // Folders of the app's own, by their paths.
    static Tree disk() {
        return new Tree() {
            public String name(String folder) {
                return new File(folder).getName();
            }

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
    }
}
