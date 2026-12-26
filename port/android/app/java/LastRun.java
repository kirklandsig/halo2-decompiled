package io.github.kirklandsig.halo2port;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.concurrent.*;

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

    private final ScheduledExecutorService writer = Executors.newSingleThreadScheduledExecutor();
    private final Path file;
    private ScheduledFuture<?> pending;
    private boolean finished;

    LastRun(File folder) {
        file = new File(folder, "last-run.txt").toPath();
    }

    void start() {
        snapshot();
        pending = writer.scheduleWithFixedDelay(this::snapshot, 10, 10, TimeUnit.SECONDS);
    }

    // Record an interruption unless the game is already stopping or has ended.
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

    private String save(Ending ending, int result) {
        String log = new String(Bridge.last(), StandardCharsets.UTF_8);
        String line = ending == Ending.INTERRUPTED ? ending.line : ending.line + " (status " + result + ")";
        String text = line + "\n" + Report.tail(log, result);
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
                if (line.equals(Ending.INTERRUPTED.line))
                    return line + "\n" + Report.tail(text.substring(split + 1), 0);
                if (line.matches("Run (ended by the player|ended by itself) \\(status -?[0-9]{1,9}\\)")) {
                    int result = Integer.parseInt(line.substring(line.lastIndexOf(' ') + 1, line.length() - 1));
                    return line + "\n" + Report.tail(text.substring(split + 1), result);
                }
            }
        } catch (IOException ignored) {
            // No game yet, or no readable snapshot.
        }
        return "";
    }
}
