#!/usr/bin/env python3
"""port/compat/update_rate_test.py: which calls in the game follow the updates and which follow the pictures, counted.

    python3 port/compat/update_rate_test.py                 # the small program and the guides' names, no game data
    python3 port/compat/update_rate_test.py --tag TAG --data FOLDER --script FILE [--seconds N] [--list FILE]
    python3 port/compat/update_rate_test.py --tag TAG --counts FILE [--list FILE]     # a kept count, read again

A picture here is one pass through main_loop_run_frame. An update is one call to game_loop_tick.
update_rate_test_count.c counts calls between successive starts of the main loop.

Start at report to see how the test checks the counts against ROWS from port/compat/docs/picture_and_clock.md.
For each function, means gives the average calls per picture for pictures with 0, 1 and 2 updates.
classify uses these averages to distinguish the two rates. A steady count suggests the function runs per picture.
A count proportional to the number of updates suggests it runs per update.

The program is one of port/link.py's for Linux, with a call at the start of each of the game's functions:

    python3 port/link.py --compiler clang --tag TAG --port-opt 3 --game-opt 2 --flag=-finstrument-functions

FOLDER is the one that holds the player's maps folder (only read), FILE a script for the gamepad that reaches a game
(port/play/scripts). The run has its own scratch folder under build/, which is deleted at the end.

Every run first checks how function names are read from symbols. It then checks the counter and classification
on a small program with known call counts, and that the functions named in that page and in picture_size.md
still appear in the game source. These three checks stop at the first failure.

Needs Linux, nm and clang with a 32-bit host C library.
Exit with 0 if the checks pass, 1 if they fail, or 2 if the game program is missing or no required data path is given."""

import argparse
import collections
import os
import re
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "port"))
from linker.link_copies import LINK_NAME_CHARS  # noqa: E402
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402

COUNTER = Path(__file__).with_name("update_rate_test_count.c")
GUIDES = [Path(__file__).parent / "docs" / name for name in ("picture_size.md", "picture_and_clock.md")]
KINDS = ("no game", "campaign", "several players", "menus")
CAMPAIGN, MULTIPLAYER = 1, 2
LEAST = 40  # pictures of a sort that make its mean worth reading
# Without an end-of-code symbol the upper bound can be a function's start.
# Leave room for that function and nearby code in the counter's address range.
EXTRA_CODE_BYTES = 4096

SMALL = r"""
/* The counter reads the game mode at byte 8. Set it to 1 for a campaign. */
int options[4] = {0, 0, 1, 0}, *game = options, turn, changed;
short rate = 60;
#define KEEP __attribute__((noinline)) void
KEEP by_update(void) { __asm__(""); }
KEEP by_picture(void) { __asm__(""); }
KEEP by_both(void) { __asm__(""); }
KEEP tick(void)
{
    by_update();
    by_update();
    by_both();
}
KEEP pass(void)
{
    by_picture();
    by_both();
    changed |= rate != 60;
    for (int i = turn++ % 3; i > 0; i--)
        tick();
}
int main(void)
{
    /* Starting picture 601 completes picture 600 for the counter. */
    for (int i = 0; i < 601; i++)
        pass();
    return !changed;
}
"""

# Expected classifications for selected functions in picture_and_clock.md.
BY_PICTURE = """main_loop_run_frame main_time_advance_frame game_time_compute_frame_ticks
    player_control_submit_local_actions player_control_build_action player_control_read_gamepad
    player_control_apply_look_delta simulation_controller_set_action simulation_world_submit_local_actions
    fade_list_rank_and_fade object_render_state_update_lighting cloths_update antennas_chains_advance_all
    level_wind_update exposure_update hud_draw_player_messages window_manager_update
    visibility_slots_begin_frame visibility_slots_read_results visibility_slots_draw render_draw_game_views
    geometry_cache_update texture_cache_advance_frame font_cache_update camera_modes_update
    camera_observer_update_all game_loop_frame_update effects_advance_frame particle_systems_advance_roots
    contrails_advance_frame camera_tumbling_axes_update weather_fade_update liquids_update
    interpolators_update rumble_advance_gamepad_effects sound_system_update sound_system_update_time
    game_looping_sounds_update bink_playback_poll_frame_and_skip first_person_arms_attach_to_weapon
    first_person_model_build new_hud_widget_get_inputs decal_update_lifetime""".split()
BY_UPDATE = """game_loop_tick first_person_user_animate_weapons first_person_weapon_compute_nodes
    first_person_weapon_play_state new_hud_update_local_player new_hud_fade_update new_hud_update_warning_sounds
    new_hud_warning_icons_update cutscene_update motion_sensor_sample_players effect_advance_events""".split()
ROWS = {**dict.fromkeys(BY_PICTURE, "picture"), **dict.fromkeys(BY_UPDATE, "update")}
# The menus are left out here: most of their pictures without an update are drawn while a map loads.
GAMES = (CAMPAIGN, MULTIPLAYER)


def build_counter(folder):
    library = Path(folder) / "update_rate_count.so"
    subprocess.run(["clang", "-m32", "-O2", "-fPIC", "-shared", "-mgeneral-regs-only", "-std=gnu99", "-o", library, COUNTER], check=True)
    return library


def symbols(program):
    """The program's functions by address, and all its names' addresses."""
    functions, places = {}, {}
    for line in subprocess.run(["nm", program], capture_output=True, text=True, check=True).stdout.splitlines():
        row = line.split()
        if len(row) == 3:
            places.setdefault(row[2], int(row[0], 16))
            if row[1] in "tTwW":
                functions.setdefault(int(row[0], 16), row[2])
    return functions, places


def plain(name):
    """Extract the function name from a compiler or linker symbol.
    The compiler writes names such as ?name@@... and _name@8. The linker can replace each @
    with a character from LINK_NAME_CHARS in port/linker/link_copies.py.
    For names starting with ?, recognize @, a period, ~ or # as the separator.
    For other names, strip leading underscores and split at @, ~ or #."""
    found = re.match(r"\?+(\w+)[@.~#]", name)
    return found.group(1) if found else re.split("[@~#]", name.lstrip("_"))[0]


def plain_names():
    """Check C++ names with "@" and every character the linker can use in its place.
    Also check _step@8, _step~8 and the plain name step."""
    names = [name.replace("@", sign) for sign in "@" + LINK_NAME_CHARS for name in ("?step@@YAXXZ", "?step@c_thing@@UAEXXZ")]
    wrong = [name for name in names + ["_step@8", "_step~8", "step"] if plain(name) != "step"]
    print("a function's name with each sign that the link writes for @: %s" % ("FAIL: " + ", ".join(wrong) if wrong else "ok"))
    return not wrong


def place_of(places, name):
    return next((at for key, at in places.items() if plain(key) == name), 0)


def counting(folder, places, names, counts):
    """Build the counter and return the environment variables that load it and identify what to count."""
    at = {key: place_of(places, name) for key, name in names.items()}
    if not all(at.values()):
        raise SystemExit("the program has no " + ", ".join(names[k] for k, v in at.items() if not v))
    bottom = min(v for k, v in places.items() if plain(k) in ("start", "executable_start"))
    # The linker's _fini can mark the end when etext is absent. plain strips its leading underscore.
    top = max(v for k, v in places.items() if k == "_fini" or plain(k) in ("etext", "_fini", "main", names["PASS"]))
    env = {"HALO2_RATE_" + key: hex(value) for key, value in at.items()}
    env.update(LD_PRELOAD=str(build_counter(folder)), HALO2_RATE_FILE=str(counts),
               HALO2_RATE_TEXT="%#x %#x" % (bottom, top + EXTRA_CODE_BYTES))
    return env


def read_counts(path):
    """Pictures by (kind of game, updates), and for each function its call count and count of pictures with calls."""
    pictures, calls = collections.Counter(), collections.defaultdict(dict)
    for line in Path(path).read_text().splitlines():
        row = line.split()
        if row[0] == "pictures":
            pictures[int(row[1]), int(row[2])] = int(row[3])
        else:
            calls[int(row[0], 16)][int(row[1]), int(row[2])] = (int(row[3]), int(row[4]))
    return pictures, calls


def means(pictures, calls, kind):
    """Mean calls per picture for 0, 1 and 2 updates. Use None for groups with fewer than LEAST pictures."""
    return [calls.get((kind, u), (0, 0))[0] / pictures[kind, u] if pictures[kind, u] >= LEAST else None
            for u in range(3)]


def classify(mean):
    """Tell from its mean call counts what a function's calls follow: "picture", "update" or "both".
    Return "seldom" if no known mean reaches 0.05, or None if fewer than two means are known.
    slope estimates the extra calls per update. baseline estimates the calls in a picture without updates.
    """
    known = [(u, m) for u, m in enumerate(mean) if m is not None]
    if len(known) < 2:
        return None
    if max(m for _, m in known) < 0.05:
        return "seldom"
    n = len(known)
    middle, average = sum(u for u, _ in known) / n, sum(m for _, m in known) / n
    slope = sum((u - middle) * (m - average) for u, m in known) / sum((u - middle) ** 2 for u, _ in known)
    baseline = average - slope * middle
    # Prefer the measured count for pictures without updates when available.
    if known[0][0] == 0:
        baseline = known[0][1]

    # Estimate the fraction of calls independent of updates in a picture with one update.
    estimated_calls = baseline + max(slope, 0)
    share = baseline / estimated_calls if estimated_calls else 0
    if share > 0.8:
        return "picture"
    if share < 0.2:
        return "update"
    return "both"


def small_program(folder):
    source, program, counts = Path(folder) / "small.c", Path(folder) / "small", Path(folder) / "small.counts"
    source.write_text(SMALL)
    subprocess.run(["clang", "-m32", "-O2", "-no-pie", "-finstrument-functions", "-o", program, source], check=True)
    functions, places = symbols(program)
    env = counting(folder, places, {"PASS": "pass", "TICK": "tick", "GAME": "game", "CLOCK": "rate"}, counts)
    changed = subprocess.run([program], env={**os.environ, **env}).returncode == 0
    pictures, calls = read_counts(counts)
    found = {}
    for at, counts_by_group in calls.items():
        mean = means(pictures, counts_by_group, CAMPAIGN)
        found[plain(functions[at])] = classify(mean), mean
    wanted = {"by_update": ("update", [0, 2, 4]), "by_picture": ("picture", [1, 1, 1]), "by_both": ("both", [1, 2, 3]),
              "tick": ("update", [0, 1, 2]), "pass": ("picture", [1, 1, 1])}
    good = changed and found == wanted
    print("the small program: %s" % ("a function of each kind found, the display's rate changed" if good else
                                     "WRONG: %s" % found))
    return good


def run_game(args, program, folder, counts):
    _, places = symbols(program)
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(counting(folder, places, {"PASS": "main_loop_run_frame", "TICK": "game_loop_tick", "GAME": "g_current_game",
                                         "CLOCK": "g_video_refresh_rate"}, counts))
    scratch = Path(folder) / "root"
    scratch.mkdir()
    env.update(HALO2_PORT_ROOT=str(scratch), HALO2_PORT_DRIVE_D=str(Path(args.data).resolve()),
               HALO2_PORT_GAMEPAD_SCRIPT=str(Path(args.script).resolve()), HALO2_PORT_GAMEPADS="0")
    env.setdefault("HALO2_PORT_GRAPHICS", "vulkan")
    env.setdefault("HALO2_PORT_DRAW_FRAMES", "10s")
    with open(args.log or os.devnull, "wb") as log:
        process = subprocess.Popen([program], cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                                   start_new_session=True)
        try:
            print("the game ended by itself: status %d" % process.wait(args.seconds))
        except subprocess.TimeoutExpired:
            pass
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()


def report(program, counts, list_file):
    """List classifications by game type. Check ROWS against campaign and multiplayer results.
    Ignore "seldom". Pass if at least one listed function is classified and all remaining classifications agree with ROWS.
    """
    functions, _ = symbols(program)
    pictures, calls = read_counts(counts)
    for kind, name in enumerate(KINDS):
        if any(pictures[kind, u] for u in range(4)):
            print("%s: pictures with 0, 1, 2 updates: %s" % (name, ", ".join(str(pictures[kind, u]) for u in range(3))))
    lines, found = [], collections.defaultdict(set)
    for at, counts_by_group in calls.items():
        for kind in range(1, len(KINDS)):
            mean = means(pictures, counts_by_group, kind)
            classification = classify(mean)
            if classification:
                name = plain(functions.get(at, hex(at)))
                if kind in GAMES and classification != "seldom":
                    found[name].add(classification)
                averages = "\t".join("-" if m is None else "%.3f" % m for m in mean)
                lines.append("%s\t%#x\t%s\t%s\t%s" % (name, at, KINDS[kind], classification, averages))
    if list_file:
        Path(list_file).write_text("function\tplace\tgame\tby\tcalls with 0\t1\t2 updates\n" + "\n".join(sorted(lines)) + "\n")
    met = [name for name in ROWS if name in found]
    wrong = [name for name in met if found[name] != {ROWS[name]}]
    for name in wrong:
        print("%s: %s, not %s" % (name, " and ".join(sorted(found[name])), ROWS[name]))
    print("%d functions called; of the table's %d, %d were met in a game, %d of them on another side" % (
        len(calls), len(ROWS), len(met), len(wrong)))
    if len(met) < len(ROWS):
        print("not met: " + " ".join(name for name in ROWS if name not in met))
    return bool(met) and not wrong


def names_in_source():
    """Return whether every function that GUIDES name in backquotes, in a table or in the text, occurs in the source.
    If a table's row lists source files, its first-column functions must occur in one of those files.
    """
    guide_text = "\n".join(guide.read_text() for guide in GUIDES)
    source = {Path(path).name: (ROOT / path).read_text(errors="replace") for path in source_tree.sources()}
    where = collections.defaultdict(set)
    for file, code in source.items():
        for name in re.findall(r"^\w[^;{}()\n]*?\b(\w+)\(", code, re.M):
            where[name].add(file)
    gone, count = [], 0
    for line in guide_text.splitlines():
        cells = line.split("|")
        first_column_names = set(re.findall(r"`(\w+)`", cells[1])) if len(cells) > 3 else set()
        listed_sources = set(re.findall(r"\w+\.cpp", cells[2])) if first_column_names else set()
        for name in set(re.findall(r"`([a-z]\w+)`", line)):
            if name.startswith("g_"):
                continue        # (a variable)
            count += 1
            if not where[name] or (name in first_column_names and listed_sources
                                   and where[name].isdisjoint(listed_sources)):
                gone.append(name)
    print("the guides' tables: %d functions named%s" % (count, ", not where they say: " + ", ".join(gone) if gone else
                                                         ", each where they say"))
    return not gone


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tag", help="the program's folder, build/port/TAG")
    parser.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the folder that holds the player's maps folder")
    parser.add_argument("--script", help="a script for the gamepad")
    parser.add_argument("--seconds", type=float, default=600, help="how long the game runs (default 600)")
    parser.add_argument("--counts", help="where the counts are kept; without --script: a kept count, only read")
    parser.add_argument("--list", help="writes every function that was sorted to this file")
    parser.add_argument("--log", help="keeps what the game prints")
    args = parser.parse_args()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))  # so that a run told to stop ends its game and clears up
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="update-rate-", dir=ROOT / "build") as folder:
        good = plain_names() and small_program(folder) and names_in_source()
        if not args.tag:
            return 0 if good else 1
        program = ROOT / "build" / "port" / args.tag / "image-run.elf"
        if not program.exists():
            print("no program: %s (port/link.py makes it, see above)" % program.relative_to(ROOT))
            return 2
        counts = Path(args.counts).resolve() if args.counts else Path(folder) / "counts"
        if args.script:
            if not args.data:
                print("no --data: the game was not run")
                return 2
            run_game(args, program, folder, counts)
        if not counts.exists():
            print("the game counted nothing")
            return 1
        return 0 if report(program, counts, args.list) and good else 1


if __name__ == "__main__":
    sys.exit(main())
