"""Check the script copies and commands the runner prepares for Linux and Windows.

Start with dry_run_commands for the commands and pace_shortens_every_wait_alike for the waits.
Other checks cover the clock shared by copies of a game, cache preferences, build options
and the choice of free network ports. the_windows_commands checks the Windows commands and exit reports.
"""
import json
import os
import re
import socket
import tempfile
import textwrap
import types

import linker  # noqa: F401  (puts port/link on the path, where player_folder is)
import player_folder
from runner import PLAYERS_GAME, PLAY_OUT, PLAY_RUN, ROOT, SCRIPTS, WINPLAY_RUN
from runner.arguments import parse
from runner.commands import FOLLOW_ENV, PREFERENCES_OPTIONS
from runner.groups import game_groups
from runner.path_run import PathRun
from runner.port_bases import SHIFTS, bases_of, free_shift, moved
from runner.ready import ready_times
from runner.run_report import PLAY_PREFERENCES, play_preferences
from runner.script_copies import PACE_ROOM, pace_copy, pace_line
from runner.scripts import PREFERENCES, check_script, level_offsets, read_steps, script_settings
from runner.table_text import table_text
from runner.windows_program import (
    NETWORK_OFF, NETWORK_SETTINGS, WINDOWS_LIBRARY, WINDOWS_TAG, HeldCache, WindowsProgram, stop_text, winplay_command)
from tests.common import PLAY, check, dry_run, read_file, replaced, run_py, scratch_root, scripts, written
from winplay.image import DEFAULT_PORT_OPT


@check
def dry_run_commands():
    """The commands for every path: each script goes to port/play as it is, a path that starts a game with its kept
    cache, and link.py's sampler stays off (the runner reads the screens itself)."""
    lines = dry_run()
    assert len(lines) == len(scripts()), lines
    for line in lines:
        assert "port/play/run.py" in line and "--no-trace" in line, line
        assert "--sample" not in line and "--watch" not in line, line
        assert "--data" not in line and "--png" not in line, line
    native = [line for line in lines if "--online-loopback" in line]
    assert native and all(re.search(r"--tag menus-\S+", line) for line in native), native
    game = dict((os.path.basename(path), level_offsets(path)[1] is not None) for path in scripts())
    assert any(game.values()), game
    for line in lines:
        name = re.search(r"--name menus-(\S+)", line).group(1) + ".txt"
        assert "--script %s " % os.path.join(SCRIPTS, name) in line and FOLLOW_ENV not in line, line
        assert ("--cache" in line) == game[name], line
    # The Linux harness and the table reader must agree on the run folder.
    path = PathRun(parse("", ["--dry-run"]), PLAY, "settings.txt", [], {}, None, print)
    assert path.run_dir == os.path.join(PLAY_OUT, path.command[path.command.index("--name") + 1])
    # with --ready the runner makes the steps: a copy of the script that the runtime follows, which a dry run does not
    # write
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        line, = dry_run("settings", "--ready", "90", "--menus-out", d)
        assert "--script %s " % os.path.join(d, "run-scripts", "settings.txt") in line and FOLLOW_ENV in line, line
        assert not os.path.exists(os.path.join(d, "run-scripts")), "a dry run wrote the run's copy"


@check
def copies_of_a_game_share_one_clock():
    """Check that the steps of all copies of a game lie on one clock.
    The guest here joins between the host's two games, so its level begins with the second game. A level begins 12 s
    after the A that starts it. Scripts are grouped by the port bases they name, and one with none is alone."""
    host = """\
# menus: --online-loopback 51800,51900 --game-start
60    press start-button 8    # title screen [0x9]: start
88    press a-button 8        # lobby [0xe]: A on the start entry
level mark                    # [any]: the first level (at 100 s)
+50   tap a-button            # dialog [0x7]: A ends the first game
+50   tap b-button            # post-game statistics [0x10]: B
+200  tap a-button            # lobby [0xe]: A on the start entry again
+88   pad 2 tap a-button      # dialog [0x7]: A ends the second game
"""
    guest = """\
# menus: --online-loopback 51900,51800 --game-start
60    press start-button 8    # title screen [0x9]: start
300   tap a-button            # games [0xd]: A joins it
level mark                    # [any]: this copy's first level (at 412 s)
+130  tap start-button        # in the game [any]: start
"""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        alone = written(os.path.join(d, "alone.txt"), host.replace(" --online-loopback 51800,51900", ""))
        pair = [written(os.path.join(d, name), text) for name, text in (("host.txt", host), ("guest.txt", guest))]
        assert game_groups([pair[0], alone, pair[1]]) == [pair, [alone]]
        times = ready_times(PLAY, pair)
        assert [list(t.values()) for t in times] == [[60, 88, 100, 150, 200, 400, 488], [60, 300, 412, 542]], times
        # Joining while the first game is still running starts the guest's level 12 seconds after joining.
        written(pair[1], guest.replace("300   tap", "120   tap"))
        assert list(ready_times(PLAY, pair)[1].values()) == [60, 120, 132, 262]
        # If there is no later game, a join after the results uses the same delay.
        written(pair[1], guest.replace("300   tap", "500   tap"))
        assert list(ready_times(PLAY, pair)[1].values()) == [60, 500, 512, 642]


@check
def only_the_last_loopback_setting_supplies_port_bases():
    """Check that the last --online-loopback of a script gives its port bases, the script's own first.
    An absent or empty list gives none. Scripts are grouped by the spelling of their bases, so 050200 and 50200 do not
    go together."""
    assert bases_of({}) == bases_of({"--online-loopback": []}) == []
    assert bases_of({"--online-loopback": ["50000", "50200,50100"]}) == [50200, 50100]
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        paths = [written(os.path.join(d, name), "# menus: --online-loopback 50000 --online-loopback=" + value)
                 for name, value in (("host", "050200,50100"), ("guest", "50100,50200"), ("solo", ""))]
        assert game_groups(paths) == [[path] for path in paths]
        written(paths[0], "# menus: --online-loopback 50200,50100")
        assert game_groups(paths) == [paths[:2], paths[2:]]


@check
def pace_shortens_every_wait_alike():
    """Check that --pace scales waits in seconds and preserves the order of steps across copies.
    This includes times after the level mark. A hold can shrink to PACE_HOLD, and a shorter hold stays
    as it is before rounding. Times in game reads or ticks stay the same. The scaled limit includes PACE_ROOM
    for the game's own waits. A script with a timed {game ...} step keeps its full time limit when
    the runner makes the readings. Every copy must pass the format check and keep the original
    steps, comments, rows and level mark."""
    assert pace_line("8  pad\t2   press   a-button  6 # A\n", 0.5) == "4     pad 2 press a-button 3  # A\n"
    assert pace_line("+0   release\n", 0.5) == "+0    release\n"
    text = textwrap.dedent("""\
        # a script with waits in seconds and reads
        # menus: --seconds 900 --game-start --cache c
        60    press start-button 8    # title screen [0x9]: start
        190   pad 2 plug              # [any]: the second gamepad goes in
        200   pad 2 press a-button 3  # sign-in [0x1e]: the second player's A
        210   press a-button          # lobby [0xe]: A on the start entry
        level mark                    # [any]: the level
        +50   tap start-button        # in the game [any]: start, 8 s "60 press" words of a comment stay
        +1    pad 2 tap a-button      # pause screen [0xc3 1/4]: A
        +4r   tap b-button            # pause screen [0xc3]: B
    """)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path, out = os.path.join(d, "p.txt"), os.path.join(d, "copies")
        written(path, text)
        got = read_file(pace_copy(path, 0.5, out)).splitlines()
        assert [line.split("#")[0].split() for line in got[2:]] == [
            "30 press start-button 4".split(), "95 pad 2 plug".split(), "100 pad 2 press a-button 2".split(),
            "105 press a-button 0.5".split(), "level mark".split(), "+25 tap start-button".split(),
            "+0.5 pad 2 tap a-button".split(), "+4r tap b-button".split()], got
        assert got[0] == text.splitlines()[0] and "--seconds %d " % (450 + PACE_ROOM) in got[1], got[:2]
        assert [g.split("#", 1)[1] for g in got[2:]] == [t.split("#", 1)[1] for t in text.splitlines()[2:]], got
        # a path that walks in its game keeps its own limit where the runner makes the readings, and only there
        walks = written(os.path.join(d, "w.txt"),
                        text + "+60   tap dpad-left           # in the game [any]: nothing {game primes 2}\n")
        for script, runner_reads, most in (
                (path, True, 450 + PACE_ROOM), (walks, False, 450 + PACE_ROOM), (walks, True, 900)):
            said = read_file(pace_copy(script, 0.5, out, runner_reads)).splitlines()
            assert "--seconds %d " % most in said[1] and said[2].split()[0] == "30", (script, runner_reads, said[:3])
        for script in scripts():
            copy = pace_copy(script, 0.4, out)
            new, problems = check_script(PLAY, copy)
            assert not problems, (script, problems)
            old = read_steps(PLAY, script)[0]
            assert len(old) == len(new), script
            for a, b in zip(old, new):
                assert [a[k] for k in ("line", "action", "pad", "note")] == [b[k] for k in (
                    "line", "action", "pad", "note")], (script, a, b)
                assert a["time"] is None or abs(a["time"] * 0.4 - b["time"]) < 0.011, (script, a, b)
            (was, mark), (now, same) = level_offsets(script), level_offsets(copy)
            # (each wait is rounded to a hundredth, so a sum of them may be off by a few)
            assert mark == same and sorted(was) == sorted(now) and all(
                abs(was[n] * 0.4 - now[n]) < 0.3 for n in was), script
        for option, value in (("--pace", "0.04"), ("--pace", "1.2"), ("--draw-frames", "0"), ("--draw-frames", "9s"),
                              ("--draw-frames", "often")):
            bad = run_py("--dry-run", option, value, "--menus-out", d, path)
            assert bad.returncode == 1 and option in bad.stdout, (option, value, bad.stdout)
        # both options reach port/play's command, and the table says so
        run = run_py("--dry-run", "--pace", "0.5", "--draw-frames", "1s", "--menus-out", d, path)
        assert run.returncode == 0 and "--env=HALO2_PORT_DRAW_FRAMES=1s" in run.stdout, run.stdout + run.stderr
        assert "--seconds %d " % (450 + PACE_ROOM) in run.stdout and os.path.join(d, "scripts") in run.stdout
        plain = run_py("--dry-run", "--menus-out", d, path)
        assert plain.returncode == 0 and "DRAW_FRAMES" not in plain.stdout and "--seconds 900 " in plain.stdout
    said = table_text({"name": "p", "settings": {"pace": 0.4, "draw frames": "1s"}}, {})
    assert "every wait of the script times 0.4" in said and "one every 1 s" in said, said
    assert "pace:" not in table_text({"name": "p", "settings": {}}, {})


@check
def a_kept_cache_is_held_for_a_windows_run():
    """The Windows program gets port/play's kept cache by port/play's own functions: its lock is held while the run
    goes, and its preferences file is deleted ('reset'), saved or restored ('frozen') or left alone ('kept').
    The game looks up the last variant by its saved name and uses Slayer defaults if the lookup fails.
    HeldCache leaves the map copies in place. After a reset, the game deletes them at startup."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        folder = os.path.join(d, "cache", "test-game")
        for drive in ("z", "n"):
            os.makedirs(os.path.join(folder, drive))
            written(os.path.join(folder, drive, "cache000.map"), "x")
        kept = os.path.join(folder, "z", "preferences.dat")
        for mode, before, after in (("reset", "p", None), ("reset", None, None), ("kept", "p", "p"),
                                    ("frozen", "p", "p"), ("frozen", "q", "p")):
            if before:
                written(kept, before)
            held = HeldCache(PLAY, folder, mode)
            assert held.did.startswith(mode) and os.path.isdir(folder + ".lock"), (mode, held.did)
            found = None
            if os.path.exists(kept):
                found = read_file(kept)
            assert found == after, (mode, before, found)
            held.close()
            assert not os.path.exists(folder + ".lock"), mode
            assert (os.path.exists(os.path.join(folder, "z", "cache000.map"))
                    and os.listdir(os.path.join(folder, "n")) == ["cache000.map"])


@check
def kept_cache_preferences_through_port_play():
    """What a run that keeps a cache does with the kept preferences file is the runner's --preferences, or the script's
    own on its settings line: 'reset' (the default) hands port/play its --forget-preferences, 'frozen' its
    --freeze-preferences (the map copies stay), and 'kept' nothing. A script with no --cache gets none, and may not name
    --preferences; for 'reset' and 'frozen' the table includes port/play's own words from its report."""
    options = PREFERENCES_OPTIONS
    assert sorted(options) == sorted(PREFERENCES), options
    forget, freeze = options["reset"], options["frozen"]
    harness = os.path.join(os.path.dirname(PLAY_RUN), "harness")
    source = ("".join(read_file(os.path.join(harness, name)) for name in os.listdir(harness) if name.endswith(".py")) +
              read_file(PLAY_RUN))
    for word in (forget, freeze, PLAY_PREFERENCES):
        assert '"%s"' % word in source, "port/play knows no %s" % word
    for more, want in (((), forget), (("--preferences", "reset"), forget), (("--preferences", "frozen"), freeze),
                       (("--preferences", "kept"), None)):
        lines = dry_run(*more)
        assert len(lines) == len(scripts()) and any("--cache" in line for line in lines), lines
        for path in scripts():
            line = next(l for l in lines if " %s " % path in l)
            # a path's own word, two of them have one, wins
            own = script_settings(path)[0].get("--preferences")
            asked = options[own[-1]] if own else want
            for option in (forget, freeze):
                assert (option in line) == (option == asked and "--cache" in line), (more, option, line)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        # a script's own word wins over the runner's, and is checked
        script = os.path.join(d, "start.txt")
        body = ("1     press start-button 8    # split screen lobby [0xe]: start\n"
                "level mark                    # [any]: the level begins\n"
                "+60   tap start-button        # in the game [any]: start\n")
        written(script,
                "# a test path\n# menus: --game-start --cache test-game --preferences frozen\n" + body)
        out = run_py("--dry-run", script, "--preferences", "reset", "--menus-out", os.path.join(d, "menus"))
        assert out.returncode == 0 and freeze in out.stdout and forget not in out.stdout, out.stdout + out.stderr
        for text, words in (("--game-start --cache test-game --preferences sometimes\n" + body, "--preferences takes"),
                            ("--preferences frozen\n1     press start-button 8    # title screen [0x9]: start\n",
                             "goes with --cache")):
            written(script, "# a test path\n# menus: " + text)
            out = run_py("--dry-run", script)
            assert out.returncode == 1 and words in out.stdout, out.stdout + out.stderr
        # port/play's own words, from its report's settings
        run_dir = os.path.join(d, "play", "menus-start")
        os.makedirs(run_dir)
        assert play_preferences(run_dir) is None
        report = written(os.path.join(run_dir, "report.json"),
                         json.dumps({"settings": {PLAY_PREFERENCES: "deleted before the run (1 file)"}}))
        assert play_preferences(run_dir) == "deleted before the run (1 file)"
        assert play_preferences(run_dir, since=os.path.getmtime(report) + 60) is None


@check
def every_path_plays_what_a_player_gets():
    """The options with which port/link/player_folder.py links a player's programs, in the commands for both systems."""
    players = " ".join(player_folder.LINK)
    assert set(PLAYERS_GAME) == {"--game-opt=2", "--no-loops"}, PLAYERS_GAME
    assert all(word.replace("=", " ") in players for word in PLAYERS_GAME), (PLAYERS_GAME, players)
    for system in ((), ("--windows",)):
        lines = dry_run("--ready", "90", *system)
        assert len(lines) == len(scripts()) and all(
            "--link-arg=" + word in line.split() for line in lines for word in PLAYERS_GAME), lines
    assert "--port-opt %s " % DEFAULT_PORT_OPT in players and WINDOWS_LIBRARY in player_folder.WINDOWS_LINK
    assert re.search(r'"--port-opt", default="%s"' % DEFAULT_PORT_OPT, read_file(
        os.path.join(ROOT, "port", "play", "harness", "arguments.py")))


@check
def a_call_moves_its_copies_to_free_ports():
    """Check that the copies started by one run of run.py keep the port bases of their scripts while the ports are free.
    Where another program uses one of the ports, or another runner plays there, all the bases move up together. A run
    that ends frees its ports for others, and one that finds no free ports is told so."""
    # Look for two bases free at every shift, starting at a point chosen from the process ID.
    base = next(base for base in range(10000 + os.getpid() % 150 * 100, 60000, 100) if not any(
        PLAY.network.ports_in_use(base + more + shift) for more in (0, 100) for shift in SHIFTS))
    own = {"--online-loopback": ["%d,%d" % (base, base + 100)], "--tag": ["t"]}
    bases = bases_of(own)
    assert bases == [base, base + 100] and bases_of({"--tag": ["t"]}) == []
    assert moved(own, 20) == {"--online-loopback": ["%d,%d" % (base + 20, base + 120)], "--tag": ["t"]} and moved({}, 20) == {}
    # (a scratch folder for the runners' marks: a set may be going on this PC)
    with tempfile.TemporaryDirectory() as d, replaced(tempfile=types.SimpleNamespace(gettempdir=lambda: d)):
        with free_shift(PLAY, bases) as first, free_shift(PLAY, bases) as second:
            assert [first, second] == [0, 10], (first, second)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
            other.bind(("0.0.0.0", bases[1] + PLAY.network.GAME_PORTS[-1]))
            with free_shift(PLAY, bases) as shift:
                assert shift == 10, shift
        with free_shift(PLAY, bases) as shift, replaced(SHIFTS=(0,)), free_shift(PLAY, bases) as none:
            assert (shift, none) == (0, None), (shift, none)
    # seven ports a copy, and the scripts' bases far enough apart for every move
    apart = sorted(set(base for path in scripts() for base in bases_of(script_settings(path)[0])))
    assert SHIFTS.step >= len(PLAY.network.GAME_PORTS) and all(
        b - a >= SHIFTS.stop for a, b in zip(apart, apart[1:])), apart


@check
def the_windows_commands():
    """Check the Windows commands for a network game and a script that runs alone.
    Both use the same image and start the script without a title delay.
    The network game gets port/play's loopback settings, the kept cache's drives in Windows paths
    and the drawing and script settings used on Linux. The other script gets no kept cache
    and has networking off unless it supplies its own network setting.
    Also check how the runner reports a crash, an exit or a missing function."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = run_py("--windows", "--dry-run", "--ready", "90", "--draw-frames", "1s", "--pace", "0.2", "--caches",
                   "c1,c2", "--menus-out", d, "game-link-guest", "settings")
    assert p.returncode == 0, p.stdout + p.stderr
    link, plain = [line.split() for line in p.stdout.strip().splitlines()]
    args = parse("", ["--windows", "--dry-run"])
    for command, name in ((link, "game-link-guest"), (plain, "settings")):
        path = PathRun(args, PLAY, name + ".txt", [], {}, None, print)
        run_name = command[command.index("--name") + 1]
        assert run_name == "menus-" + name
        assert WindowsProgram(WINDOWS_TAG, name).run_dir == path.run_dir == os.path.join(args.winplay_out, run_name)
    cache = os.path.join(PLAY_OUT, "cache", "c1")
    for word in ("--script-delay", "--tag", "--env=PORT_ONLINE_PORT_BASE=51600",
                 "--env=PORT_ONLINE_LINK_BASES=51500", "--env=HALO2_PORT_DRIVE_Z=Z:%s/z" % cache,
                 "--env=HALO2_PORT_DRIVE_N=Z:%s/n" % cache, "--env=HALO2_PORT_KEEP_COPIES=1",
                 "--env=HALO2_PORT_DRAW_FRAMES=1s", "--env=" + FOLLOW_ENV):
        assert word in link, (word, link)
    assert link[1] == WINPLAY_RUN and link[link.index("--script-delay") + 1] == "0", link
    assert link[link.index("--tag") + 1] == WINDOWS_TAG == plain[plain.index("--tag") + 1], (link, plain)
    # alone it is off the network, as port/link.py keeps a Linux run with no window; a path's own word on it stays
    assert [w for w in plain if "ONLINE" in w] == ["--env=PORT_ONLINE_ADDRESS=off"], plain
    assert not [w for w in link if w.endswith("=off")], link
    assert not [w for w in plain if "DRIVE_Z" in w or "KEEP" in w], plain
    alone = dict(tag="t", seconds=9.0, every=1, bases=[])
    given = winplay_command(None, "p", "n", alone, ["PORT_ONLINE_ADDRESS=192.0.2.1"])
    assert [w for w in given if "ONLINE" in w] == ["--env=PORT_ONLINE_ADDRESS=192.0.2.1"], given
    rule = read_file(os.path.join(ROOT, "port", "linker", "run_settings.py"))
    address_setting = NETWORK_OFF.partition("=")[0]
    for name, value in (("ONLINE_SETTINGS", NETWORK_SETTINGS), ("ONLINE_ADDRESS_SETTING", address_setting)):
        assert re.search(r'^(\w+, )?%s\b.* = .*"%s"' % (name, value), rule, re.M), (name, value)
    # the words of a crash, an exit and a missing function
    for stop, words in (({"kind": "crash", "what": "a bad memory access", "at": {"text": "f (x.cpp)"}, "stack": [
            {"text": "g"}]}, "a bad memory access at f (x.cpp) (chain: g)"),
            ({"kind": "exit", "status": 0}, "the program ended by itself with status 0"),
            ({"kind": "missing", "missing": "n", "group": "x", "called from": {"text": "f"}},
             "a missing function, n (x), called from f")):
        shown = stop_text(stop)
        assert shown == words, shown
