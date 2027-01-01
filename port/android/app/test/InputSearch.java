// Run python3 -B port/runtime/input_test_search.py with JAVA_HOME set as for run.sh.
//
// I can hold a button and let it go. A tap between samples can be missed. Losing
// focus cancels old presses. A fresh press works when I come back.
// Losing the pad or pausing stops the motors. I can still press Start.
// My pad comes back to my free port without displacing another player.
// After a minute without pads on Android, the first pad plays for player one.
package io.github.kirklandsig.halo2port;

import android.hardware.input.InputManager;
import android.os.Vibrator;
import android.view.KeyEvent;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class InputSearch {
    // PICTURE and SECOND let time pass without a game read. LOST
    // closes a device, SILENT leaves the radio receiver plugged in.
    // A and B are whole pads. CABLE brings B back with another bus.
    // Android has C and D in place of the halves. MINUTE lets time
    // pass after the last pad leaves.
    enum Step {
        DOWN, UP, READ, PICTURE, SECOND, AWAY, BACK, RUMBLE, PAUSE, LOST, SILENT, RETURN,
        KEY_DOWN, KEY_UP, DRAG, CANCEL, MINUTE,
        A_IN, B_IN, C_IN, D_IN, LEFT_IN, RIGHT_IN, A_OUT, B_OUT, C_OUT, D_OUT, LEFT_OUT, RIGHT_OUT, CABLE
    }

    // Native adapters are in input_test_sources.h. A read includes the
    // game's check for changes. SILENT also advances the native clock.
    static native void reset(int source, boolean window, boolean shared);
    static native void plug(int id, boolean on, boolean wired);
    static native int port(int id);
    static native void sample(int id, boolean down);
    static native void silent();
    static native void touch(int[] words);
    static native void key(int code, boolean down);
    static native void frame(int ms, boolean window);
    static native void focus(boolean on, boolean window);
    static native void rumble(boolean on);
    static native int speed();
    static native int read(int seat);
    static native byte[] memory(boolean window, boolean ports);

    enum Source {
        EVDEV('E'), LIBRARY('X'), JOYSTICK('J'), REPORT('H'), TOUCH('T'),
        ANDROID('T'), ESCAPE('K'), MOUSE('M'), WALK('W'), SHARED('E');

        final char driver;
        Source(char driver) { this.driver = driver; }
        boolean pad() { return this == EVDEV || this == LIBRARY || this == JOYSTICK || this == REPORT || this == SHARED; }
        boolean window() { return this == ESCAPE || this == WALK || this == MOUSE || this == SHARED; }
        int mask() { return this == MOUSE ? 2 : this == WALK ? 4 : 1; }
    }

    // A second press needs a release between the two. The two places
    // here include a press still down at the last read.
    static final class Button {
        boolean held, seen, given, blocked;
        int taps;
        void look() {
            if (held && !seen && !blocked && taps < (given ? 1 : 2))
                taps++;
            seen = held;
        }
        boolean take() {
            look();
            if (taps == 0)
                return given = held && !blocked;
            if (given)
                return given = false;
            taps--;
            return given = true;
        }
        int state() {
            return taps * 16 + (held ? 8 : 0) + (seen ? 4 : 0) + (given ? 2 : 0) + (blocked ? 1 : 0);
        }
    }

    final Source source;
    final boolean ports;
    final Set<String> failures = new HashSet<>();
    final Touch screen;
    Button pad, keys;
    boolean away, lost, motor, dragged, picture;
    int quiet;
    int age, deadline, now;
    int devices, cable;
    boolean minuteWithoutPads;
    List<Step> current;
    final Set<String> exceptions = new HashSet<>();
    Button hand; // null after a difference until the comparison starts over
    Slots slots;
    Pads phone;
    Overlay overlay;
    boolean paused;
    boolean open;

    InputSearch(Source source, boolean ports) {
        this.source = source;
        this.ports = ports;
        if (source == Source.TOUCH) {
            screen = new Touch(1, new TouchLayout());
            var bounds = new TouchLayout.Bounds(0, 0, 2400, 1080);
            screen.layOut(new TouchLayout.Area(bounds, bounds, bounds, 1200, 180, 16, 16));
        } else
            screen = null;
    }

    void start() {
        reset(source.driver, source.window(), source == Source.SHARED);
        now = age = deadline = devices = cable = 0;
        away = lost = motor = dragged = picture = false;
        quiet = 0;
        pad = new Button();
        keys = new Button();
        hand = new Button();
        open = true;
        if (ports) {
            minuteWithoutPads = false;
            slots = new Slots(() -> {}, () -> now);
            return;
        }
        if (source == Source.ANDROID) {
            var manager = new InputManager();
            manager.count = 1;
            overlay = new Overlay();
            phone = new Pads(manager, overlay, new ButtonChoice());
            phone.listen();
            phone.key(new KeyEvent(0, KeyEvent.ACTION_DOWN, ButtonChoice.BUTTON_START));
            phone.key(new KeyEvent(0, KeyEvent.ACTION_UP, ButtonChoice.BUTTON_START));
            touch(Bridge.states[0]);
            paused = false;
            Bridge.force = 0;
            Vibrator.running = false;
        }
        if (source.pad())
            plug(0, true, false);
        if (screen != null) {
            screen.cancel();
            touch(screen.snapshot(0));
        }
        assert read(0) == 0;
    }

    int device(Step s) {
        return switch (s) {
            case A_IN, A_OUT -> 0;
            case B_IN, B_OUT, CABLE -> 1;
            case C_IN, C_OUT -> source == Source.ANDROID ? 2 : -1;
            case D_IN, D_OUT -> source == Source.ANDROID ? 3 : -1;
            case LEFT_IN, LEFT_OUT -> source == Source.EVDEV || source == Source.REPORT ? 2 : -1;
            case RIGHT_IN, RIGHT_OUT -> source == Source.EVDEV || source == Source.REPORT ? 3 : -1;
            default -> -1;
        };
    }

    boolean allowed(Step s) {
        if (ports) {
            if (s == Step.MINUTE)
                return source == Source.ANDROID && devices == 0 && last[0] != -1 && !minuteWithoutPads;
            if (s == Step.CABLE)
                return source == Source.EVDEV && (devices & 2) == 0;
            int id = device(s);
            return id >= 0 && ((devices & (1 << id)) == 0) == (s.ordinal() < Step.A_OUT.ordinal());
        }
        if (paused)
            return s == Step.BACK || s == Step.PICTURE;
        return switch (s) {
            case DOWN, UP -> source.pad() ? !lost && pad.held == (s == Step.UP) :
                    !away && keys.held == (s == Step.UP);
            case KEY_DOWN, KEY_UP -> source == Source.SHARED && !away && keys.held == (s == Step.KEY_UP);
            case DRAG -> screen != null && keys.held && !dragged;
            case CANCEL -> screen != null && keys.held;
            case READ, PICTURE, SECOND -> true;
            case AWAY -> !away;
            case BACK -> away;
            case PAUSE, RUMBLE -> open && !lost && (source.pad() || phone != null) && motor == (s == Step.PAUSE);
            case SILENT -> source == Source.REPORT && !lost;
            case LOST, RETURN -> source.pad() && lost == (s == Step.RETURN);
            default -> false;
        };
    }

    // The same two buttons travel together on each real pad. A left
    // click in the shared search can hold fire independently of Start.
    void change(boolean down, boolean physical) {
        if (hand != null) {
            hand.held = down;
            hand.look();
        }
        if (physical) {
            // A picture in focus lets the pad sample the old position before it changes.
            if (picture && !away)
                pad.look();
            picture = false;
            pad.held = down;
            if (!down)
                pad.blocked = false;
            sample(0, down);
        } else {
            keys.held = down;
            if (phone != null)
                phone.key(new KeyEvent(0, down ? KeyEvent.ACTION_DOWN : KeyEvent.ACTION_UP, ButtonChoice.BUTTON_START));
            else if (screen != null) {
                var start = screen.places[Touch.START];
                if (down) {
                    screen.down(0, start.x, start.y, now);
                    deadline = 66;
                } else
                    screen.up(0, false);
                dragged = false;
            } else {
                keys.look();
                if (quiet > 1000)
                    keys.taps = Math.min(keys.taps, 1);
                key(source == Source.ESCAPE ? 41 : source == Source.WALK ? 26 : 1, down);
                frame(0, true);
            }
        }
    }

    void advanceTime(int ms) {
        // Unless the pad was lost, restart the quiet time on crossing 500 ms since the last read.
        // After more than a second of quiet at most one key press waits.
        if (source.window()) {
            quiet += ms;
            if (quiet > 1000)
                keys.taps = Math.min(keys.taps, 1);
            if (lost ? !keys.held && keys.taps == 0 : age <= 500 && age + ms > 500)
                quiet = 0;
        }
        now += ms;
        age += ms;
        deadline = Math.max(0, deadline - ms);
        frame(ms, source.window());
        if (source.pad() && !lost && !away)
            picture = true;
    }

    void changeFocus(boolean leaving) {
        away = leaving;
        hand = new Button();
        keys = new Button();
        picture = false;
        pad.blocked = pad.held;
        pad.seen = pad.held;
        pad.taps = 0;
        pad.given = false;
        if (phone != null) {
            overlay.focused = !away;
            if (away)
                phone.letGo();
            if (paused) {
                Bridge.force = 0;
                phone.listen();
                paused = false;
            }
        } else if (screen != null) {
            screen.cancel();
            deadline = 0;
            dragged = false;
        } else
            focus(!away, source.window());
    }

    void rumbleOrPause(Step s) {
        motor = s == Step.RUMBLE;
        if (phone == null)
            rumble(motor);
        else if (motor)
            Bridge.force = 65535;
        else {
            phone.pause();
            paused = true;
            hand = new Button();
            keys = new Button();
        }
    }

    void changeDevice(Step s) {
        hand = new Button();
        lost = s != Step.RETURN;
        motor = picture = false;
        pad = new Button();
        if (s == Step.SILENT)
            silent();
        else
            plug(0, !lost, false);
        if (lost) {
            keys.given = false;
            quiet = 0;
        }
        // A removed handle gets no callback. Give the window a
        // frame to publish any held key and reopen the port.
        frame(0, source.window());
        age = 0;
    }

    void act(Step s) {
        switch (s) {
            case DOWN, UP -> change(s == Step.DOWN, source.pad());
            case KEY_DOWN, KEY_UP -> change(s == Step.KEY_DOWN, false);
            case DRAG -> {
                var a = screen.places[Touch.A];
                screen.move(0, a.x, a.y);
                dragged = true;
            }
            case CANCEL -> {
                hand = new Button();
                screen.up(0, true);
                keys.held = dragged = false;
                deadline = 0;
            }
            case PICTURE, SECOND -> advanceTime(s == Step.PICTURE ? 34 : 1000);
            case AWAY, BACK -> changeFocus(s == Step.AWAY);
            case RUMBLE, PAUSE -> rumbleOrPause(s);
            case LOST, SILENT, RETURN -> changeDevice(s);
            default -> throw new AssertionError(s);
        }
        if (phone != null)
            touch(Bridge.states[0]);
        if (screen != null)
            touch(screen.snapshot(now));
    }

    // For pads and touch without the window, also compare with one read per tap,
    // independently of the console's sampling interval and the phone's minimum hold.
    // Print the shortest difference even in a normal run.
    //
    // For a decision       Shortest order             Why one read per tap differs
    // Pad or Android key   DOWN UP READ               The button is up when sampled.
    // Touch                DOWN UP READ READ          The minimum hold covers both reads.
    // Touch                DOWN UP SECOND READ        The minimum hold has expired.
    // All three            DOWN UP DOWN READ READ     No read saw the intervening release.
    void exception(String rule) {
        if (exceptions.add(rule))
            System.out.println("For a decision, " + source + " " + rule + " " + current);
    }

    String checkRead() {
        if (age > 1000)
            pad.taps = 0;
        picture = false;
        quiet = age = 0;
        int expected = source.pad() && !lost && !away && pad.take() ? 3 : 0;
        if (screen != null)
            expected = keys.held || deadline > 0 ? 1 : 0;
        else if (phone != null)
            expected = keys.held ? 1 : 0;
        else if (source.window() && keys.take())
            expected |= source == Source.SHARED ? 2 : source.mask();
        int actual = read(0);
        open = actual >= 0;
        if (actual < 0 && lost && expected == 0)
            return null;
        if (actual == expected) {
            if (hand != null && !source.window() && !lost && !away && !pad.blocked) {
                boolean down = hand.take();
                if ((actual != 0) != down) {
                    exception(down ? "tap missed between samples" : hand.held ? "presses merged" : "release delayed");
                    hand = null;
                }
            }
            return null;
        }
        return actual < 0 ? "no control" : (actual & expected) != expected ? "missing press" : "extra press";
    }

    // The two halves on a PC belong to one player.
    int player(int id) { return source == Source.ANDROID ? id : Math.min(id, 2); }

    // Record the last occupant of each place. After a minute with no pads
    // the first one on Android takes the first free place like a new pad.
    final int[] last = new int[4], at = new int[4];
    String visit(Step s) {
        if (s == Step.MINUTE) {
            minuteWithoutPads = true;
            now += 60_000;
            return checkPlaces();
        }
        int id = device(s);
        boolean joins = (devices & (1 << id)) == 0;
        devices ^= 1 << id;
        if (id == 1)
            cable = s == Step.CABLE ? 1 : 0;
        if (source == Source.ANDROID) {
            if (joins)
                slots.connect(id, "pad" + id);
            else
                slots.remove(id);
        } else
            plug(id, joins, cable != 0);
        int who = player(id);
        if (joins && (source == Source.ANDROID || id < 2 || (devices & 12) == 12)) {
            int free = 0;
            while (at[free] != -1)
                free++;
            for (int i = 0; i < 4; i++)
                if (last[i] == who && at[i] == -1) {
                    if (minuteWithoutPads)
                        last[i] = -1;
                    else
                        free = i;
                }
            last[free] = at[free] = who;
        } else if (!joins)
            for (int i = 0; i < 4; i++)
                if (at[i] == who)
                    at[i] = -1;
        minuteWithoutPads = false;
        return checkPlaces();
    }

    String checkPlaces() {
        for (int i = 0; i < 4; i++) {
            int place = source == Source.ANDROID ? slots.find(i) : port(i);
            int expected = -1;
            for (int j = 0; j < at.length; j++)
                if (at[j] == player(i))
                    expected = j;
            if (place != expected)
                return place < 0 ? "lost player" : expected < 0 ? "phantom player" : "changed player";
        }
        if (source == Source.ANDROID && slots.touch() != (at[0] == -1))
            return "touch controls";
        return null;
    }

    // Probe after saving the search state. This press belongs to no
    // child path. A lone half waits for its partner.
    boolean canStart() {
        if (!ports) {
            // Even after the shared pad leaves, Escape must reopen
            // the port. The mouse may still be holding fire.
            key(41, true);
            frame(0, true);
            int value = read(0);
            return value >= 0 && (value & 1) != 0;
        }
        if (source == Source.ANDROID)
            return slots.touch() || slots.find(at[0]) == 0;
        int first = 0;
        while (first < at.length && at[first] == -1)
            first++;
        if (first == at.length)
            return true;
        int id = at[first] == 2 ? 3 : at[first];
        sample(id, true);
        int value = read(first);
        return value >= 0 && (value & 1) != 0;
    }

    String state() {
        String host = new String(memory(source.window(), ports), StandardCharsets.ISO_8859_1);
        if (ports)
            return devices + "/" + cable + "/" + minuteWithoutPads + "/" + Arrays.toString(last) + Arrays.toString(at) + host;
        int taps = source.window() || hand == null ? -1 : hand.state();
        return quiet + "/" + picture + paused + "/" + pad.state() + "/" + keys.state() + "/" + taps +
                "/" + away + lost + motor + dragged + "/" + age + "/" + deadline + "/" + host;
    }

    // Replay each prefix from an empty table. Judge the observations
    // before dropping repeated states, including reads with no time step.
    void search(int depth) {
        var seen = new HashSet<String>();
        var queue = new ArrayDeque<List<Step>>();
        queue.add(List.of());
        int tried = 0;
        while (!queue.isEmpty()) {
            var path = queue.remove();
            current = path;
            start();
            Arrays.fill(last, -1);
            Arrays.fill(at, -1);
            String fault = null;
            for (Step s : path) {
                if (ports)
                    fault = visit(s);
                else if (s == Step.READ)
                    fault = checkRead();
                else
                    act(s);
                if (phone != null && !paused)
                    phone.poll();
            }
            tried++;
            if (phone != null && Vibrator.running != (motor && !away))
                fault = "motors";
            if (!ports && phone == null && speed() != (motor && !away && !lost ? 131070 : 0))
                fault = "motors";
            String state = state();
            if (fault == null && (ports || source == Source.SHARED && lost && !away) && !canStart())
                fault = "no Start";
            if (fault != null) {
                if (failures.add(fault))
                    System.out.println(source + " " + fault + " " + path);
                continue;
            }
            if (!seen.add(state))
                continue;
            // At the depth limit try up to two more reads in the same picture.
            // The port search and a paused phone allow no reads.
            for (var s : Step.values()) {
                if (path.size() >= depth && (s != Step.READ || path.size() >= depth + 2))
                    continue;
                if (allowed(s)) {
                    var next = new ArrayList<>(path);
                    next.add(s);
                    queue.add(next);
                }
            }
        }
        System.out.printf("%s %s depth %d, %d paths, %d states%n",
                source, ports ? "ports" : "controls", depth, tried, seen.size());
    }

    public static void main(String[] args) {
        System.loadLibrary("orders");
        int failed = 0;
        for (Source source : Source.values()) {
            for (boolean ports : new boolean[]{false, true}) {
                if (ports && (source.window() || source == Source.TOUCH))
                    continue;
                var test = new InputSearch(source, ports);
                test.search(ports ? 7 : 6);
                failed += test.failures.size();
                if (Boolean.getBoolean("strict"))
                    failed += test.exceptions.size();
            }
        }
        if (failed != 0)
            throw new AssertionError(failed + " rules broken");
    }
}
