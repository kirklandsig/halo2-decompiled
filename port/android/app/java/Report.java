// Build a report of the last run that the player can share without paths
// or folder names. Prepare a separate list of map pack faults with folder
// names for the player's own screen.
package io.github.kirklandsig.halo2port;

final class Report {
    private static final String FIXED_PLACE = "port app: no room for fixed place ";
    private static final String FOLDER_SEPARATOR = " The folder: ";

    // The log's lines that go into the text: only diagnostics from known subsystems. A path
    // can contain spaces, and the first line of the circular log can start mid-name.
    // The result 2 is "a fixed place in memory that the game needs was taken" (docs/app_calls.md).
    static String tail(String log, int result) {
        boolean room = result == 2 || (result != 0 && (log.contains("no room for") || log.contains("no low address")));
        StringBuilder text = new StringBuilder();
        for (String line : log.split("\n")) {
            if (line.matches("Pictures [0-9]+, menus [0-9]+ mean [0-9]+ ms, levels [0-9]+ mean [0-9]+ ms") ||
                    line.matches("Time in ms, game [0-9]+, vertex [0-9]+, drawing [0-9]+, driver [0-9]+, " +
                            "chip wait [0-9]+, showing [0-9]+, pacing [0-9]+") ||
                    line.matches("Waiting in ms, checkpoint [0-9]+, level data [0-9]+, map copy [0-9]+, saves [0-9]+, " +
                            "files [0-9]+, memory [0-9]+, processor [0-9]+, pictures held [0-9]+") ||
                    line.matches("First picture (pending|[0-9]+ ms), programs [0-9]+")) {
                text.append(line).append('\n');
            } else if (line.startsWith("low map (hex start+bytes)") && room) {
                if (line.matches("low map \\(hex start\\+bytes\\)( [0-9a-f]+\\+[0-9a-f]+(\\([a-z -]+\\))?)*( \\.\\.\\.| unavailable)?"))
                    text.append(line).append('\n');
            } else if (line.startsWith(FIXED_PLACE)) {
                String range = line.substring(FIXED_PLACE.length()).split(" ", 2)[0];
                if (range.matches("0x[0-9a-f]+\\+[0-9a-f]+"))
                    text.append(FIXED_PLACE).append(range).append('\n');
            } else if (line.startsWith("port runtime: map packs: ")) {
                // The name of the player's folder, if present, is at its end.
                text.append(line.split(FOLDER_SEPARATOR)[0]).append('\n');
            } else if (line.startsWith("port app: heap ") || line.startsWith("port app: ended ") ||
                    line.startsWith("port app: tilting aims ") ||
                    line.startsWith("port app: no room for ") || line.startsWith("port app: abort ") ||
                    line.startsWith("port loader:") || line.startsWith("sound: AAudio") ||
                    line.startsWith("graphics: drawing in software") || line.startsWith("graphics: a slow frame") ||
                    line.startsWith("graphics: slow frames") ||
                    line.startsWith("window:") || line.startsWith("port window:") ||
                    line.startsWith("Physics library start-up") ||
                    line.startsWith("port link: game data: the map of a map pack ")) {
                if (!line.matches(".*[/\\\\@].*"))
                    text.append(line).append('\n');
            }
        }
        return text.toString();
    }

    // What the game found wrong with the player's map packs, a line for each behind its folder's name. For the player's
    // own screen: the report leaves the names out.
    static String packFaults(String log) {
        StringBuilder lines = new StringBuilder();
        for (String line : log.split("\n")) {
            String[] parts = line.split(FOLDER_SEPARATOR);
            if (parts.length == 2 && parts[0].startsWith("port runtime: map packs: fault: "))
                lines.append("\n\n").append(parts[1].substring(parts[1].lastIndexOf('/') + 1)).append(": ")
                        .append(parts[0].replaceFirst("port runtime: map packs: fault: (pack [0-9]+: )?", ""));
        }
        return lines.toString();
    }

    static String make(String build, String model, String android, String driver, String log) {
        return build + "\n" + model + " / Android " + android + "\n" + log + "\n" + driver;
    }
}
