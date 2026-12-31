"""Search input orders on 64-bit Linux. Run python3 -B port/runtime/input_test_search.py.

Only the host calls are stand-ins. Use the Windows pad declarations with
POSIX threads, and give the Windows joystick packet its 32-bit words.
"""
from collections import deque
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
            # The next steady report may be one frame late. A press that the other
            # link reported before this one must not become a new one in the
            # meantime. While this link was quiet the other one went on reporting.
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
    speed = failures = since = 0
    for wanted, fail, delay in order:
        result = game.try_speed(wanted, fail, delay)
        wrote = result >> 8
        since = min(3000, since + delay)
        if failures >= 3 and since < 3000 and wanted and wrote:
            return "no rest after refusals"
        if wanted != speed and (failures < 3 or since >= 3000 or not wanted) and not wrote:
            return "stop lost" if not wanted else "no retry"
        if wrote:
            since = 0
            if not fail:
                speed, failures = wanted, 0
            else:
                failures = min(3, failures + 1)
        if result & 255 != speed:
            return "wrong speed"
    steps = [(s, f, t) for s in (0, 1, 2) for f in (0, 1) for t in (8, 3100)]
    return (speed, failures, since), steps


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


# Shortest order left for a decision, starting with Bluetooth playing.
# Driver   Steps                         Why the game sees a disconnect
# HID      USB opens, Bluetooth leaves   Windows waits for controls so a silent device cannot hold a port forever.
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
    game.check_numbers()
    game.check_pending_stop()
    game.check_quiet_cable()
    for driver in "EH":
        game.check_one_number(ord(driver))
    failed = search("motors", 8, lambda order: motors(game, order))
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
        if key.startswith("HALO2_PORT_"):
            del os.environ[key]
    check_links(c.CDLL(str(OUT / "liborders.so")))
    subprocess.run([jdk / "bin/java", "-ea", "-Xmx256m", f"-Dstrict={args.strict}",
                    f"-Djava.library.path={OUT}", "-cp", OUT, package], check=True, timeout=20)


if __name__ == "__main__":
    main()
