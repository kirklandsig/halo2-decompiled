package io.github.kirklandsig.halo2port;

final class Report {
    // Only keep diagnostics from known subsystems. A path can contain
    // spaces, and the first line of the circular log can start mid-name.
    static String tail(String log, int result) {
        boolean room = result == 2 || (result != 0 && (log.contains("no room for") || log.contains("no low address")));
        StringBuilder text = new StringBuilder();
        for (String line : log.split("\n")) {
            if (line.startsWith("low map (hex start+bytes)") && room) {
                if (line.matches("low map \\(hex start\\+bytes\\)( [0-9a-f]+\\+[0-9a-f]+)*( \\.\\.\\.| unavailable)?"))
                    text.append(line).append('\n');
            } else if (line.startsWith("port app: no room for fixed place ")) {
                String[] words = line.split(" ");
                if (words.length >= 8 && words[7].matches("0x[0-9a-f]+\\+[0-9a-f]+"))
                    text.append("port app: no room for fixed place ").append(words[7]).append('\n');
            } else if (line.startsWith("port app: heap ") || line.startsWith("port app: ended ") ||
                    line.startsWith("port app: no room for ") || line.startsWith("port app: abort ") ||
                    line.startsWith("port loader:") || line.startsWith("sound: AAudio") ||
                    line.startsWith("graphics: drawing in software") || line.startsWith("graphics: a slow frame") ||
                    line.startsWith("graphics: slow frames") ||
                    line.startsWith("window:") || line.startsWith("port window:") ||
                    line.startsWith("Physics library start-up")) {
                if (!line.matches(".*[/\\\\@].*"))
                    text.append(line).append('\n');
            }
        }
        return text.toString();
    }

    static String make(String build, String model, String android, String driver, String log) {
        return build + "\n" + model + " / Android " + android + "\n" + log + "\n" + driver;
    }
}
