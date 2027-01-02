"""Search input orders on 64-bit Linux. Run python3 -B port/runtime/input_test_search.py.

Host calls, runtime handles, video and script calls use stand-ins.
Use the Windows pad declarations with POSIX threads and give the
Windows joystick packet its 32-bit words.
"""
from collections import deque
from itertools import permutations, product
from pathlib import Path
import argparse
import ctypes as c
import os
import subprocess

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1] / "build" / "input-search"


# The player rules and the host stand-ins are in linux/gamepad_links_test.h.
# A and B have two links each. C and D have no number. The first link of
# each player starts in play. A rescan sees the open devices in reverse order.
def links(game, driver, paths, full, order):
    game.start_links(ord(driver), full)
    ports, buttons, motors = (c.c_int * 6)(), (c.c_int * 4)(), (c.c_int * 6)()
    key = (c.c_ubyte * 10)()
    owners = [0, 0, 1, 1, 2, 3]
    opened, reports, seats, last = [], {}, {}, {}
    for i in paths:
        if owners[i] not in seats:
            seats[owners[i]] = len(seats)
            opened.append(i)
            last[i] = reports[i] = 0
            game.step_link(i, ord('i'), 0)
            game.step_link(i, ord('r'), 0)
    game.observe(key, ports, buttons, motors)
    for step, i in order:
        seat = seats[owners[i]]
        playing = ports[i] == seat
        held = buttons[seat]
        if step == 'scan':
            for j in reversed(opened):
                game.step_link(j, ord('s'), 0)
        else:
            if step == 'in':
                opened.append(i)
            elif step == 'out':
                opened.remove(i)
                reports.pop(i, None)
                last.pop(i, None)
            elif step == 'quiet':
                del reports[i]
            else:
                last[i] = reports[i] = last.get(i, 0) if step == 'repeat' else int(step == 'down')
            game.step_link(i, ord(step[0]), reports.get(i, 0))
        changed = game.observe(key, ports, buttons, motors)
        if step == 'quiet' or (playing and step == 'out'):
            # Observe the handover before giving the other link its next
            # report. An old HID press must not appear again. During a quiet
            # step only the HID test keeps the other link reporting.
            other = i ^ 1
            if driver == 'H' and not held and buttons[seat] and not (step == 'quiet' and reports[other]):
                return "old press repeated"
            game.step_link(other, ord('r'), reports[other])
            changed |= game.observe(key, ports, buttons, motors)
        if step == "in" and not key[4 + i] and driver == "E":
            return "second link refused"
        if changed:
            return "player came or went"
        for player, seat in seats.items():
            active = next(j for j in reversed(opened) if owners[j] == player and j in reports)
            if ports[active] != seat:
                return "wrong player or link"
            if buttons[seat] != 3 * reports[active]:
                return "press missed or stuck"
            for j in opened:
                if owners[j] != player:
                    continue
                if j != active and ports[j] >= 0:
                    return "two ports for one pad"
                # A silent HID link cannot take a stop. Check it again as soon as it wakes.
                if (driver == 'E' or j in reports) and bool(motors[j]) != (j == active):
                    return "wrong motor"
    steps = [('scan', opened[0])]
    for i in paths:
        if i not in opened:
            steps.append(('in', i))
            continue
        steps.extend((step, i) for step in ('down', 'up', 'repeat'))
        if any(j != i and owners[j] == owners[i] for j in reports):
            steps.append(('out', i))
            if i in reports and (driver == 'H' or len(paths) == 2):
                steps.append(('quiet', i))
    return (tuple(opened), tuple(sorted(reports.items())), tuple(sorted(last.items())), bytes(key)), steps


def motors(game, order):
    game.start_links(ord('H'), 0)
    game.step_link(0, ord('i'), 0)
    speed = failures = stops = since = 0
    for wanted, fail, delay in order:
        result = game.try_speed(wanted, fail, delay)
        wrote = result >> 8
        since = min(3000, since + delay)
        resting = failures >= 3 and since < 3000 and (wanted or not speed or stops >= 3)
        if resting and wrote:
            return "no rest after refusals"
        if wanted != speed and not resting and not wrote:
            return "stop lost" if not wanted else "no retry"
        if wrote:
            since = 0
            if not fail:
                speed, failures, stops = wanted, 0, 0
            else:
                failures = min(3, failures + 1)
                stops = 0 if wanted else min(3, stops + 1)
        if result & 255 != speed:
            return "wrong speed"
    steps = [(s, f, t) for s in (0, 1, 2) for f in (0, 1) for t in (8, 3100)]
    return (speed, failures, stops, since), steps


def interleave(*streams):
    """All orders preserving the steps within each stream."""
    if not any(streams):
        yield ()
        return
    for i, stream in enumerate(streams):
        if stream:
            for tail in interleave(*streams[:i], stream[1:], *streams[i + 1:]):
                yield (stream[0],) + tail


# The program's copy started in port 0 and the real pad in port 1.
# Losing either participant before match 12 breaks the run. A cable
# change alone can move the port while the old link finishes its check.
def comparison(game, driver, halves, active, order):
    game.start_comparison(ord(driver), halves, active)
    ports = (c.c_int * 3)()
    ready = {0, 1}
    intact = True
    real, copy = 1, 0
    for step, path in (*order, ('wait', 2)):
        if step == 'match' and intact:
            real, copy = (0, -1) if driver == 'E' else (-1, 1)
        elif path == 2 and step in ('out', 'in'):
            intact = False
            copy = -1
            if step == 'in' and driver == 'H':
                copy = 1 if real < 0 else 0
        elif step == 'out':
            ready.remove(path)
            if halves or path == active:
                intact = False
        elif path < 2 and (step != 'in' or halves or driver == 'E'):
            ready.add(path)
            if driver == 'H' and copy < 0:
                real = 1
        game.step_comparison(halves, path, ord(step[0]))
        mask = game.comparison_ports(halves, ports)
        if mask != (4 | sum(1 << p for p in set(ports) if p >= 0)):
            return "stranded port"
        # Until twelve matches these may be two players. Linux keeps
        # the virtual pad's port. Windows moves the Xbox copy to ours.
        if ports[2] != copy:
            return "wrong copy port"
        if any(ports[i] >= 0 and i not in ready for i in (0, 1)):
            return "port on a link that cannot play"
        if halves:
            if ports[:2] != [real if len(ready) == 2 else -1] * 2:
                return "wrong pair port"
        elif sorted(ports[:2]) != [-1, real if ready else -1]:
            return "wrong link port"
    if real < 0 or copy < 0:
        if game.comparison_press(halves, 1, 1) != 1 << max(real, copy):
            return "shared Start reached the wrong player"
    elif game.comparison_press(halves, 1, 0) != 1 << real or game.comparison_press(halves, 0, 1) != 1 << copy:
        return "separate Start reached the wrong player"
    game.step_comparison(halves, 2, ord('w'))
    if game.comparison_ports(halves, ports) != mask:
        return "Start changed the playing ports"


def copy_orders(halves, active):
    def reconnect(path, report):
        return (('out', path), ('in', path), (report, path))

    match = (('match', 2),)
    # Only the right half has Start. Either link can repeat a held Start.
    for first in (('up',) if halves else ('up', 'down')):
        for second in ('up', 'down'):
            yield from interleave(reconnect(0, first), reconnect(1, second), match)
    if not halves:
        other = 1 - active
        yield from interleave((('down', other),) + reconnect(other, 'up'), reconnect(active, 'up'), match)
    yield from interleave((('out', 2), ('in', 2)), (('up', 0),), (('up', 1),), match)


def search_copies(game):
    count, broken = 0, {}
    for driver in "EH":
        for halves, active in [(0, 0), (0, 1), (1, 1)]:
            for order in copy_orders(halves, active):
                count += 1
                rule = comparison(game, driver, halves, active, order)
                if rule:
                    broken.setdefault((driver, 'halves' if halves else 'links', rule), (active, order))
    print(f"copies, {count} orders")
    for name, case in broken.items():
        print(name, case)
    return bool(broken)


def search_handoffs(game):
    count = 0
    for cable, held in product(range(2), repeat=2):
        for during, leave in [(0, 0), (0, 1), (0, 2), (1, 0), (1, 1)]:
            game.check_first_link(cable, during, leave, held)
            count += 1
    for port, held in product(range(2), repeat=2):
        game.check_xbox_first(port, held, 1, 0, 0)
        count += 1
        for missing_first, missing_next in product(range(2), repeat=2):
            game.check_xbox_first(port, held, 0, missing_first, missing_next)
            count += 1
    for port, side in product(range(2), (2, 3)):
        game.check_xbox_pair(port, side)
        count += 1
    for order in permutations((1, 0, 3)):  # USB socket A, Bluetooth, USB socket B
        for judge, leave, held in product(range(2), repeat=3):
            game.check_three_links(*order, judge, leave, held)
            count += 1
    print(f"Xbox handoffs, {count} orders")


def search(name, depth, replay):
    seen, pending, broken = set(), deque([()]), {}
    count = 0
    while pending:
        order = pending.popleft()
        count += 1
        result = replay(order)
        if isinstance(result, str):
            broken.setdefault(result, order)
            continue
        key, steps = result
        if key not in seen and len(order) < depth:
            seen.add(key)
            pending.extend(order + (step,) for step in steps)
    print(f"{name} depth {depth}, {count} orders, {len(seen)} states")
    for rule, order in broken.items():
        print(name, rule, *order)
    return bool(broken)


# Starting with Bluetooth playing, the HID reader waits for a USB
# report before claiming the port. These are the steps that change
# the device masks if Bluetooth leaves before that report.
LEFT = {'H': [('out', 0), ('up', 1)], 'E': []}


# A real gap between reports. The first player has left, so a mistaken
# claim of the lowest free port would move the second player.
def check_gap(game, driver):
    game.start_links(ord(driver), 0)
    key, ports = (c.c_ubyte * 10)(), (c.c_int * 6)()
    buttons, speeds = (c.c_int * 4)(), (c.c_int * 6)()
    for step, path in [('in', 2), ('up', 2), ('in', 0), ('up', 0), ('out', 2)]:
        game.step_link(path, ord(step[0]), 0)
    game.observe(key, ports, buttons, speeds)
    assert ports[0] == 1
    changes = []
    for step, path in [('in', 1), ('out', 0), ('up', 1)]:
        game.step_link(path, ord(step[0]), 0)
        if game.observe(key, ports, buttons, speeds):
            changes.append((step, path))
    assert changes == LEFT[driver], (driver, changes)
    if changes:
        print("For a decision, HID disconnect [USB opens, Bluetooth leaves before USB reports]")
    assert ports[1] == 1, (driver, "player moved across a gap", list(ports))


def check_links(game):
    for shared in (0, 1):
        for wheel in (0, 1):
            game.check_film_keys(shared, wheel)
    for first in (0, 1):
        for analog in (0, 1):
            for held, gap_ms, opens in [(0, 1000, 1), (0, 1001, 0), (1, 1001, 1)]:
                game.check_opening(first, analog, held, gap_ms, opens)
    game.check_unplugged_buttons()
    game.check_numbers()
    game.check_ignored()
    game.check_map_warning()
    game.check_axes()
    for halves, stick_ms, delay_ms in [(0, 0, 5), (0, -80, 5), (0, 80, 85), (1, 0, 5)]:
        game.check_copy(halves, stick_ms, delay_ms)
    game.check_new_player()
    for halves in (0, 1):
        for replace in (0, 1):
            game.check_pending_copy(halves, replace)
    for side in (2, 3):
        for rejoin in (0, 1, 2):
            game.check_split_copy(side, rejoin)
    for first_out in (0, 1):
        game.check_copy_on_cable(first_out)
    game.check_pending_stop()
    game.check_quiet_cable()
    for xbox in (0, 1):
        game.check_returning_link(xbox)
    for cable, xbox in [(0, 0), (1, 0), (0, 1)]:
        game.check_quiet_radio(cable, xbox)
    game.check_other_player(1, 0)
    for held in (0, 1):
        game.check_other_player(0, held)
    for radio_first in (0, 1):
        game.check_switch_restart(radio_first)
    for evict in (0, 1):
        game.check_replaced_path(evict)
    for cable in (0, 1):
        for delay, judge, center in [(10, 0, 0), (10, 0, 1), (45, 0, 0), (45, 1, 0)]:
            game.check_xbox_copy(cable, delay, judge, center)
    for kept in (0, 1):
        game.check_starting_link(kept)
    for swap in (0, 1):
        game.check_held_reports(swap)
    for closed, reverse in [(0, 0), (1, 0), (0, 1), (1, 1)]:
        game.check_split_pairs(closed, reverse)
    for driver in "EH":
        game.check_one_number(ord(driver))
    failed = search_copies(game)
    search_handoffs(game)
    failed |= search("motors", 8, lambda order: motors(game, order))
    for driver in "EH":
        for paths, full in [((0, 1), 0), ((1, 0), 3), ((0, 1, 2, 3), 2), ((4, 5), 0)]:
            failed |= search(f"{driver} {paths} with {full} other ports taken", 7,
                             lambda order: links(game, driver, paths, full, order))
        check_gap(game, driver)
    if failed:
        raise SystemExit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true", help="fail also on differences from one read per tap and remembered ports")
    args = parser.parse_args()
    if not os.environ.get("JAVA_HOME"):
        parser.error("set JAVA_HOME to the JDK 21 folder used for port/android/app/test/run.sh")
    OUT.mkdir(parents=True, exist_ok=True)
    host = (HERE / "host_windows.h").read_text()
    pads = host[host.index("#define PORT_HOST_PADS"):host.index("/* ---- math")]
    (OUT / "windows_pads.h").write_text(pads)
    maps = (HERE / "gamepad_windows_maps.c").read_text()
    start = maps.index("struct port_joy_state\n")
    end = maps.index("};", start)
    (OUT / "windows_maps.c").write_text(maps[:start] + maps[start:end].replace("unsigned long", "uint32_t") + maps[end:])
    jdk = Path(os.environ["JAVA_HOME"])
    app = HERE.parent / "android/app"
    package = "io.github.kirklandsig.halo2port.InputSearch"
    subprocess.run([jdk / "bin/javac", "-h", OUT, "-d", OUT, app / "test/InputSearch.java",
                    *(app / "java" / (name + ".java") for name in ("Pad", "Touch", "TouchLayout", "Slots", "Pads",
                         "Pushes", "PadList", "ButtonChoice", "ConsoleButton")), *sorted((app / "test/pads").glob("*.java"))],
                   check=True)
    subprocess.run(["clang", "-std=gnu11", "-O2", "-Wall", "-Wno-ignored-attributes", "-Wno-pointer-bool-conversion", "-fms-extensions",
                    "-ffunction-sections", "-fdata-sections", "-I", OUT, "-I", HERE, "-I", HERE.parent / "platform",
                    "-I", HERE.parent / "compat/not_x86", "-I", jdk / "include", "-I", jdk / "include/linux",
                    "-x", "c", HERE / "linux/gamepad_links_test.h", "-shared", "-fPIC", "-fvisibility=hidden",
                    "-Wl,--gc-sections,-z,defs", "-pthread", "-lm", "-o", OUT / "liborders.so"], check=True)
    for key in list(os.environ):
        if key.startswith(("HALO2_PORT_", "SDL_GAMECONTROLLER")):
            del os.environ[key]
    check_links(c.CDLL(str(OUT / "liborders.so")))
    subprocess.run([jdk / "bin/java", "-ea", "-Xmx256m", f"-Dstrict={args.strict}",
                    f"-Djava.library.path={OUT}", "-cp", OUT, package], check=True, timeout=20)


if __name__ == "__main__":
    main()
