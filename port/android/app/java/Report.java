// Build a report of the last run that the player can share without paths
// or folder names. Prepare a separate list of map pack faults with folder
// names for the player's own screen.
package io.github.kirklandsig.halo2port;

import java.util.regex.Matcher;
import java.util.regex.Pattern;

final class Report {
    private static final String FIXED_PLACE = "port app: no room for fixed place ";
    private static final String PACK_START = "port runtime: map packs: ";
    private static final String PACK_FAULT = PACK_START + "fault: ";
    private static final String FOLDER_SEPARATOR = " The folder: ";
    // The app's own lines on the memory below 4 GB (heap_loan.c, low_map.c), and the list from the game's library
    private static final String PLACE = "port app: fixed place 0x";
    private static final String RANGES = "port app: memory below 4 GB:";
    private static final String LIBRARY_RANGES = "low map (hex start+bytes)";
    private static final Pattern RANGE = Pattern.compile("\\G (?:[0-9a-f]+\\+[0-9a-f]+(?:\\([A-Za-z0-9 ()._-]+\\))?" +
            "|\\.\\.\\.|unavailable|unknown)");
    // The app's lines on the run's pictures and times (bridge.c)
    private static final Pattern[] TIMES = {
        Pattern.compile("Pictures [0-9]+, menus [0-9]+ mean [0-9]+ ms, levels [0-9]+ mean [0-9]+ ms"),
        Pattern.compile("Time in ms, game [0-9]+, vertex [0-9]+, drawing [0-9]+, driver [0-9]+, chip wait [0-9]+, " +
                "showing [0-9]+, pacing [0-9]+"),
        Pattern.compile("Of showing in ms, window fence [0-9]+, acquire [0-9]+, submit [0-9]+, present [0-9]+"),
        Pattern.compile("Waiting in ms, checkpoint [0-9]+, level data [0-9]+, map copy [0-9]+, saves [0-9]+, " +
                "files [0-9]+, memory [0-9]+, processor [0-9]+, pictures held [0-9]+"),
        Pattern.compile("First picture (pending|[0-9]+ ms), programs [0-9]+"),
        Pattern.compile("Fast cores (?:all alike|pace unknown|[0-9,.-]+)" +
                "(?:, game [0-9]+ of [0-9]+ pictures \\([0-9]+%\\))?" +
                "(?:, second thread [0-9]+ of [0-9]+ pictures \\([0-9]+%\\))?")
    };
    // The game's one line on its way of shading and why it takes it (port/graphics/vulkan/device.h).
    private static final Pattern SHADING = Pattern.compile("(?m)^graphics: the (?:lighter|exact) way of shading,.*$");
    // How the other lines of a report begin. A line with a '/', '\' or '@' in it stays out, because it may hold a path.
    // The same rule holds for the line on shading.
    private static final String[] KNOWN_STARTS = {
        "port app: heap ", "port app: ended ", "port app: tilting aims ", "port app: no room for ", "port app: abort ",
        "port loader:", "gamepads: ", "sound: ", "film: ", "graphics: drawing in software", "graphics: a slow frame",
        "graphics: slow frames", "graphics: corners: ", "graphics: fast cores ", "window:", "port window:", "Physics library start-up",
        "port link: game data: the map of a map pack "
    };
    // The game's result when something held a fixed place in memory that it needs (docs/app_calls.md)
    static final int ADDRESS_IN_USE = 2;

    // Returns the lines of the log that may go into the report: only diagnostics from known subsystems, without paths.
    // The lists of memory below 4 GB go in only if the result or log suggests a shortage of room.
    // result is the run's result.
    static String tail(String log, int result) {
        boolean placeTaken = result == ADDRESS_IN_USE;
        boolean noRoom = placeTaken || (result != 0 && (log.contains("no room for") || log.contains("no low address")));
        // Both the app and the library list the memory below 4 GB. The app's list is from right before the start and may be of
        // any length. It is enough when one of the game's fixed places was taken. If room ran out later, the library's list
        // goes into the report too, since it has what the game itself had taken by then.
        boolean appRangesSuffice = placeTaken && log.contains(RANGES + " ") && !log.contains(RANGES + " unknown");
        StringBuilder text = new StringBuilder();
        for (String line : log.split("\n")) {
            String shared;
            if (line.startsWith(LIBRARY_RANGES))
                shared = noRoom && !appRangesSuffice && isRangeList(line.substring(LIBRARY_RANGES.length())) ? line : null;
            else if (line.startsWith(RANGES))
                shared = noRoom && isRangeList(line.substring(RANGES.length())) ? line : null;
            else
                shared = withoutPaths(line);
            if (shared != null)
                text.append(shared).append('\n');
        }
        return text.toString();
    }

    // Returns the part of a line that may go into the report, or null for nothing. The line is no memory list.
    // A path can contain spaces, and the first line of the circular log can start in the middle of a name.
    // So a line passes only if its form or its beginning is known.
    private static String withoutPaths(String line) {
        if (line.startsWith(PLACE))
            return line.substring(PLACE.length()).matches("[0-9a-f]+\\+[0-9a-f]+: [A-Za-z0-9 ()+,'._-]+") ? line : null;
        if (line.startsWith(FIXED_PLACE)) {
            String range = line.substring(FIXED_PLACE.length()).split(" ", 2)[0];
            return range.matches("0x[0-9a-f]+\\+[0-9a-f]+") ? FIXED_PLACE + range : null;
        }
        // The name of the player's folder, if present, is at the end.
        if (line.startsWith(PACK_START))
            return line.split(FOLDER_SEPARATOR)[0];
        for (Pattern times : TIMES)
            if (times.matcher(line).matches())
                return line;
        boolean known = SHADING.matcher(line).lookingAt();
        for (String start : KNOWN_STARTS)
            known |= line.startsWith(start);
        return known && !line.matches(".*[/\\\\@].*") ? line : null;
    }

    // Returns the last line of the log in which the game says how it shades and why, or an empty text if it has none.
    static String shading(String log) {
        Matcher lines = SHADING.matcher(log);
        String last = "";
        while (lines.find())
            last = lines.group();
        return last;
    }

    // Tells whether the text is made of nothing but the pieces of a memory list, so that no path gets through: ranges, each
    // with or without the name of a part of the Java runtime, "..." where the library cut the list, and "unknown" or
    // "unavailable" in its place. Their order is not looked at, and an empty text passes too. It takes them one by one,
    // since a list can have hundreds.
    private static boolean isRangeList(String text) {
        Matcher range = RANGE.matcher(text);
        int end = 0;
        while (range.find())
            end = range.end();
        return end == text.length();
    }

    // Tells whether the Java runtime's own memory probably kept the game from its fixed places, by the app's lines on them.
    // A place that was "not lent" or "left to the game's library" speaks for it. One place held by something that is "not a
    // part of the Java heap" is enough for a no: a restart of the phone may move that, but seldom the Java runtime's parts.
    static boolean javaHeapInTheWay(String log) {
        boolean heap = false;
        for (String line : log.split("\n")) {
            if (line.startsWith(PLACE) && line.endsWith("not a part of the Java heap"))
                return false;
            heap |= line.startsWith(PLACE) && (line.contains("not lent") || line.contains("left to the game's library"));
        }
        return heap;
    }

    // Return the map pack errors from the log, each in a new paragraph with the folder name in place of the pack number.
    // Only the player's screen shows these names. The shared report omits them.
    static String packFaults(String log) {
        StringBuilder lines = new StringBuilder();
        for (String line : log.split("\n")) {
            String[] parts = line.split(FOLDER_SEPARATOR);
            if (parts.length == 2 && parts[0].startsWith(PACK_FAULT))
                lines.append("\n\n").append(parts[1].substring(parts[1].lastIndexOf('/') + 1)).append(": ")
                        .append(parts[0].replaceFirst(PACK_FAULT + "(pack [0-9]+: )?", ""));
        }
        return lines.toString();
    }

    static String make(String build, String model, String android, String driver, String log) {
        return build + "\n" + model + " / Android " + android + "\n" + log + "\n" + driver;
    }
}
