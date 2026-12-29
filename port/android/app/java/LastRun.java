package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.concurrent.*;
import java.util.function.Supplier;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

// Save the game's status and filtered log for the launcher.
// A separate thread keeps saving while pause or stop waits for a frame.
final class LastRun {
    enum Ending {
        INTERRUPTED("Run cut off"), PLAYER("Run ended by the player"), GAME("Run ended by itself");

        final String line;

        Ending(String line) {
            this.line = line;
        }
    }

    private static final Pattern FINISHED_HEADING = Pattern.compile(
            "(?:" + Pattern.quote(Ending.PLAYER.line) + "|" + Pattern.quote(Ending.GAME.line) +
            ") \\(status (-?[0-9]{1,9})\\)");

    private final ScheduledExecutorService writer = Executors.newSingleThreadScheduledExecutor();
    private final Path file;
    private final Supplier<String> gamepads;
    private ScheduledFuture<?> pending;
    private boolean finished;
    private String shading = "";    // The game's line on its way of shading, from the last log that had one.

    // For the launcher, which only reads what the game's process saved.
    LastRun(File folder) { this(folder, () -> ""); }

    // The second argument returns the line on the gamepads (PadList), on any thread.
    LastRun(File folder, Supplier<String> gamepads) {
        file = new File(folder, "last-run.txt").toPath();
        this.gamepads = gamepads;
    }

    void start() {
        snapshot();
        pending = writer.scheduleWithFixedDelay(this::snapshot, 10, 10, TimeUnit.SECONDS);
    }

    // Save the report as it stands now, unless finish has saved the last one.
    // Its heading says that the run was cut off, which is true if the process dies before the next save.
    // Once the game is stopping or has ended, the heading says that it ended by itself.
    private synchronized void snapshot() {
        if (!finished)
            save(Bridge.stoppingOrEnded() ? Ending.GAME : Ending.INTERRUPTED, Bridge.result());
    }

    synchronized String finish(Ending ending, int result) {
        finished = true;
        if (pending != null)
            pending.cancel(false);
        writer.shutdown();
        return save(ending, result);
    }

    // Returns the tail with the game's line on its way of shading. The game writes that line once, when it opens the graphics
    // chip, and the lines on slow pictures soon push it out of the short log. It then goes in front.
    private String withShading(String tail) {
        String line = Report.shading(tail);
        if (!line.isEmpty())
            shading = line;
        return line.isEmpty() && !shading.isEmpty() ? shading + "\n" + tail : tail;
    }

    // Returns the line on the gamepads with its end of line, or nothing for a run that did not get its place in memory.
    // Nobody played that one, and what the report says of the memory has to stay at its beginning.
    private String gamepadLine(int result) {
        String line = result == Report.ADDRESS_IN_USE ? "" : gamepads.get();
        return line.isEmpty() ? "" : line + "\n";
    }

    private String save(Ending ending, int result) {
        String log = new String(Bridge.last(), StandardCharsets.UTF_8);
        String line = ending == Ending.INTERRUPTED ? ending.line : ending.line + " (status " + result + ")";
        String text = line + "\n" + gamepadLine(result) + withShading(Report.tail(log, result));
        Path next = file.resolveSibling("last-run.new");
        try {
            Files.write(next, text.getBytes(StandardCharsets.UTF_8));
            Files.move(next, file, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } catch (IOException ignored) {
            // Keep the last complete snapshot. The activity can still return the final text.
        }
        return text;
    }

    // Check the saved heading and filter the log again before sharing it.
    // Return an empty string if there is no readable, recognised report.
    String read() {
        try {
            String text = new String(Files.readAllBytes(file), StandardCharsets.UTF_8);
            int split = text.indexOf('\n');
            if (split > 0) {
                String line = text.substring(0, split);
                int result = 0;
                if (!line.equals(Ending.INTERRUPTED.line)) {
                    Matcher heading = FINISHED_HEADING.matcher(line);
                    if (!heading.matches())
                        return "";
                    result = Integer.parseInt(heading.group(1));
                }
                return line + "\n" + Report.tail(text.substring(split + 1), result);
            }
        } catch (IOException ignored) {
            // No game yet, or no readable snapshot.
        }
        return "";
    }
}
