package io.github.kirklandsig.halo2port;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.regex.Pattern;

// Write the line on gamepads for the report of a run, which the player can share (LastRun). Pads lists the devices
// that pass its controller check and notes which of them the player has used in this run.
// The report gives the numbers of a gamepad's maker and product. It filters the name and may leave it out.
// It also says which player used it, if any, and whether a used gamepad is gone.
final class PadList {
    static final int LONGEST_NAME = 60;
    private static final String GONE = ", gone";
    // A name with one of these can tell of a person, as "Anna's phone" does, or be an address.
    private static final Pattern PERSONAL = Pattern.compile("['\u2019@]");

    // The words on each used gamepad, by Android's number for the device.
    private final Map<Integer, String> used = new HashMap<>();
    private volatile String line = "";  // Written on the UI thread and read by the threads that save the report.

    // Return a gamepad as the report names it, such as "Wireless Controller 054c:0ce6".
    static String name(String name, int maker, int product) {
        String shown = name == null || PERSONAL.matcher(name).find() ? "name left out" :
                name.replaceAll("[^\\p{L}\\p{N} ()+,._-]", "?");
        if (shown.length() > LONGEST_NAME)
            shown = shown.substring(0, LONGEST_NAME);
        return String.format(Locale.ROOT, "%s %04x:%04x", shown, maker, product);
    }

    // Note that the player used a gamepad. The line has it from the next update() on.
    // The id is Android's number for the device, the name is what name() returned, and the players count from 1.
    void use(int id, String name, int player) { used.put(id, name + ", used as player " + player); }

    // Write the line anew. The argument has what name() returned for each gamepad that Android lists now, by Android's
    // number for the device.
    // Gamepads that the player used and that are now gone come last. Leave out a gone one if the line already has the same
    // name, maker, product and player number, since a gamepad can come back under another number.
    void update(Map<Integer, String> listed) {
        List<String> words = new ArrayList<>();
        for (Map.Entry<Integer, String> one : listed.entrySet())
            words.add(used.getOrDefault(one.getKey(), one.getValue() + ", not used"));
        for (Map.Entry<Integer, String> one : used.entrySet()) {
            String gone = one.getValue() + GONE;
            if (!listed.containsKey(one.getKey()) && !words.contains(one.getValue()) && !words.contains(gone))
                words.add(gone);
        }
        line = "gamepads: " + (words.isEmpty() ? "none" : String.join("; ", words));
    }

    // Return the line, or an empty text before the first list. Any thread may ask.
    String line() { return line; }
}
