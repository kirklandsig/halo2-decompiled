"""The copies of the scripts with other waits, and the commands that play them."""
import json
import os
import re
import shutil
import socket
import tempfile
import textwrap
import types

import linker  # noqa: F401  (puts port/link on the path, where player_folder is)
import player_folder
from runner import PLAYERS_GAME, PLAY_OUT, PLAY_RUN, ROOT, SCRIPTS, WINPLAY_RUN
from runner.commands import FOLLOW_ENV, PREFERENCES_OPTIONS
from runner.port_bases import SHIFTS, bases_of, free_shift, moved
from runner.run_report import PLAY_PREFERENCES, play_preferences
from runner.script_copies import PACE_ROOM, pace_copy, slack_copies
from runner.scripts import CAMPAIGN, GAME_START, PREFERENCES, check_script, level_offsets, read_steps, script_settings
from runner.table_text import table_text
from runner.windows_program import (
    NETWORK_OFF, NETWORK_SETTINGS, WINDOWS_LIBRARY, WINDOWS_TAG, HeldCache, stop_text, winplay_command)
from tests.common import (
    PLAY, check, dry_run, read_file, replaced, run_py, scratch_root, script_header, scripts, written)
from tests.script_links import (
    a_lobby_back_from_a_game_takes_a_guest_or_a_new_type, a_new_hosts_second_game_keeps_its_order,
    handed_on_lead_and_two_player_leaders_quit_keep_their_order, lead_and_two_player_games_keep_their_order,
    link_games_keep_their_order)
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
    # with --ready the runner makes the steps: a copy of the script that the runtime follows, which a dry run does not
    # write
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        line, = dry_run("settings", "--ready", "90", "--menus-out", d)
        assert "--script %s " % os.path.join(d, "run-scripts", "settings.txt") in line and FOLLOW_ENV in line, line
        assert not os.path.exists(os.path.join(d, "run-scripts")), "a dry run wrote the run's copy"
    # --spread: the scripts with no tag of their own take the listed tags in turn; the native-network scripts keep
    # theirs
    tags = [re.search(r"--tag (\S+)", line).group(1) for line in dry_run("--parallel", "--spread", "menus,menus-b")]
    own = [t for t in tags if t not in ("menus", "menus-b")]
    plain = [t for t in tags if t in ("menus", "menus-b")]
    given = set(script_settings(path)[0].get("--tag", [""])[-1] for path in scripts()) - {""}
    assert own and set(own) == given and "menus-online" in given, (tags, given)
    assert plain == ["menus", "menus-b"] * (len(plain) // 2) + ["menus"] * (len(plain) % 2), tags
    out = run_py("--dry-run", "--spread", "menus,menus-b")
    assert out.returncode == 1 and "--parallel" in out.stdout, out.stdout


@check
def slack_waits_longer_for_each_games_start_and_end():
    """--slack plays copies of the game-start scripts, line for line the
    scripts, with other waits only: every step of a group after a game's
    start, and again every step at or after its first B on the post-game
    statistics, comes that much later, on one clock for all its copies,
    and the time limit grows by it for each such moment and once more. On a
    small pair whose guest joins between two games every number is known:
    the guest's join moves with the first game's start and end and its
    steps in the second game with the second's. On the scripts here, group
    by group, every group has two such moments for each of its games, four at
    most (and the two paths of kept variants more, with three and four games;
    a copy that joins a
    game already going adds its own level), no
    script loses a step, and the checks of the copies' order hold on the
    copies too."""
    host = textwrap.dedent("""\
        # a hosting copy
        # menus: --seconds 900 --online-loopback 51800,51900 --game-start --cache c
        60    press start-button 8    # title screen [0x9]: start
        88    press a-button 8        # lobby [0xe]: A on the start entry
        level mark                    # [any]: the first level (at 100 s)
        +50   tap a-button            # dialog [0x7]: A ends the first game
        +50   tap b-button            # post-game statistics [0x10]: B
        +200  tap a-button            # lobby [0xe]: A on the start entry again
        +88   pad 2 tap a-button      # dialog [0x7]: A ends the second game
        +62   tap b-button            # post-game statistics [0x10]: B
        +25   tap b-button            # lobby [0xe]: B leaves
    """)
    guest = textwrap.dedent("""\
        # a copy that joins between the games
        # menus: --seconds 800 --online-loopback 51900,51800 --game-start --cache d
        60    press start-button 8    # title screen [0x9]: start
        300   tap a-button            # games [0xd]: A joins it
        level mark                    # [any]: this copy's first level (at 412 s)
        +130  tap start-button        # in the game [any]: start
        +8    tap b-button            # post-game statistics [0x10]: B
        +25   tap b-button            # games [0xd]: B back
    """)

    def words(text):
        return [(line.split()[0], line.split("#", 1)[1]) for line in text.splitlines()
                if line.split("#", 1)[0].strip()]

    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        paths = []
        for name, text in (("a-host.txt", host), ("a-guest.txt", guest), ("plain.txt", host.replace(
                " --game-start --cache c", ""))):
            paths.append(os.path.join(d, name))
            written(paths[-1], text)
        copies = slack_copies(PLAY, paths, 40, os.path.join(d, "copies"))
        assert sorted(copies) == sorted(paths[:2]), copies
        got = []
        for path in paths[:2]:
            got.append(read_file(copies[path]))
        assert [w for w, _ in words(got[0])] == ["60", "88", "level", "+90", "+90", "+200", "+128", "+102", "+25"], (
                got[0])
        # the guest's own B on the second game's statistics (138 s into its level, 450 s on the host's clock) is the
        # second moment
        assert [w for w, _ in words(got[1])] == ["60", "380", "level", "+170", "+48", "+25"], got[1]
        assert "--seconds 1100 " in got[0] and "--seconds 1000 " in got[1], got
        for old, new in zip((host, guest), got):
            assert [n for _, n in words(old)] == [n for _, n in words(new)], new
            assert len(old.splitlines()) == len(new.splitlines()), new
        for value in ("0", "-5", "601"):
            bad = run_py("--dry-run", "--slack=" + value, "--menus-out", d, paths[0])
            assert bad.returncode == 1 and "--slack" in bad.stdout, bad.stdout

        everything = scripts()
        out = os.path.join(d, "all")
        by_name = dict((os.path.basename(p)[:-4], p) for p in everything)
        copies = {}
        for name, path in by_name.items():      # each group as its scripts' opening comments run it
            header = re.sub(r"- (?=[a-z])", "-", script_header(path))
            m = re.search(r"python3 port/menus/run\.py ((?:[\w-]+ )+)--parallel", header)
            group = m.group(1).split() if m else [name]
            if group[0] == name:
                copies.update(slack_copies(PLAY, [by_name[n] for n in group], 80, out))
        games = [p for p in everything if GAME_START in script_settings(p)[0]]
        assert sorted(copies) == sorted(games) and len(games) >= 40, len(games)
        for path in games:
            old = read_file(path)
            new = read_file(copies[path])
            assert [n for _, n in words(old)] == [n for _, n in words(new)], path
            more = [float(re.search(r"--seconds[ =]([0-9.]+)", x).group(1)) for x in (old, new)]
            # (a start and an end for each game the script itself starts, and once more; a campaign's level has no end)
            own = len(re.findall(r"A on the start entry", old))
            alone = "--online-loopback" not in script_settings(path)[0]
            wide = (80, 80 * (own + 1)) if CAMPAIGN in script_settings(path)[0] else (80 * (2 * own + 1),) if alone \
                else (240, 320, 400, 480, 560)
            assert more[1] - more[0] in wide, (path, more, wide)
            assert not check_script(PLAY, copies[path])[1], path
        for path in everything:
            if path not in copies:
                shutil.copy(path, out)
        with replaced(SCRIPTS=out):
            for fn in (link_games_keep_their_order, lead_and_two_player_games_keep_their_order,
                       handed_on_lead_and_two_player_leaders_quit_keep_their_order,
                       a_new_hosts_second_game_keeps_its_order,
                       a_lobby_back_from_a_game_takes_a_guest_or_a_new_type):
                fn()


@check
def pace_shortens_every_wait_alike():
    """--pace plays copies of the scripts, line for line the scripts, with every wait times the factor: each step's
    second and each step's seconds after the level mark, so that the copies of a group keep their order, whatever it is.
    A hold is shortened too but never below PACE_HOLD (nor is a shorter one made longer), a time counted in the game's
    reads or ticks stays, and the time limit keeps PACE_ROOM for the waits that are the game's own; a path that walks in
    its game keeps the whole of it. On every script here: the same steps, comments, rows and level mark, and nothing the
    format check says no to."""
    text = textwrap.dedent("""\
        # a script with every kind of line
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
                        text +
                        "    +60   tap dpad-left           # in the game [any]: nothing {game primes 2}\n".lstrip())
        for of, reads, most in ((path, True, 450 + PACE_ROOM), (walks, False, 450 + PACE_ROOM), (walks, True, 900)):
            said = read_file(pace_copy(of, 0.5, out, reads)).splitlines()
            assert "--seconds %d " % most in said[1] and said[2].split()[0] == "30", (of, reads, said[:3])
        for path in scripts():
            copy = pace_copy(path, 0.4, out)
            assert not check_script(PLAY, copy)[1], path
            old, new = read_steps(PLAY, path)[0], read_steps(PLAY, copy)[0]
            assert len(old) == len(new), path
            for a, b in zip(old, new):
                assert [a[k] for k in ("line", "action", "pad", "note")] == [b[k] for k in (
                    "line", "action", "pad", "note")], (path, a, b)
                assert a["time"] is None or abs(a["time"] * 0.4 - b["time"]) < 0.011, (path, a, b)
            (was, mark), (now, same) = level_offsets(path), level_offsets(copy)
            # (each wait is rounded to a hundredth, so a sum of them may be off by a few)
            assert mark == same and sorted(was) == sorted(now) and all(
                abs(was[n] * 0.4 - now[n]) < 0.3 for n in was), path
        for option, value in (("--pace", "0.04"), ("--pace", "1.2"), ("--draw-frames", "0"), ("--draw-frames", "9s"),
                              ("--draw-frames", "often")):
            bad = run_py("--dry-run", option, value, "--menus-out", d, os.path.join(d, "p.txt"))
            assert bad.returncode == 1 and option in bad.stdout, (option, value, bad.stdout)
        # both options reach port/play's command, and the table says so
        run = run_py("--dry-run", "--pace", "0.5", "--draw-frames", "1s", "--menus-out", d, os.path.join(d, "p.txt"))
        assert run.returncode == 0 and "--env=HALO2_PORT_DRAW_FRAMES=1s" in run.stdout, run.stdout + run.stderr
        assert "--seconds %d " % (450 + PACE_ROOM) in run.stdout and os.path.join(d, "scripts") in run.stdout
        plain = run_py("--dry-run", "--menus-out", d, os.path.join(d, "p.txt"))
        assert plain.returncode == 0 and "DRAW_FRAMES" not in plain.stdout and "--seconds 900 " in plain.stdout
    said = table_text({"name": "p", "settings": {"pace": 0.4, "draw frames": "1s"}}, {})
    assert "every wait of the script times 0.4" in said and "one every 1 s" in said, said
    assert "pace:" not in table_text({"name": "p", "settings": {}}, {})


@check
def a_kept_cache_is_held_for_a_windows_run():
    """The Windows program gets port/play's kept cache by port/play's own functions: its lock is held while the run
    goes, and its preferences file is deleted ('reset': the game keeps the last variant's name there, so a kept one
    opens the next lobby on the last game's type), put back as an earlier run left it ('frozen') or left alone ('kept').
    No other file is touched."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        folder = os.path.join(d, "cache", "test-game")
        for drive in ("z", "n"):
            os.makedirs(os.path.join(folder, drive))
            written(os.path.join(folder, drive, "cache000.map"), "x")
        kept = os.path.join(folder, "z", "preferences.dat")
        for mode, before, after in (("reset", "p", None), ("reset", None, None), ("kept", "p", "p"),
                                    ("frozen", "p", "p"), ("frozen", "q", "p")):
            if before:
                written(os.path.join(folder, "z", "preferences.dat"), before)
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
    --preferences; the table's word is port/play's own, from its report."""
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
        written(os.path.join(d, "start.txt"),
                "# a test path\n# menus: --game-start --cache test-game --preferences frozen\n" + body)
        out = run_py("--dry-run", script, "--preferences", "reset", "--menus-out", os.path.join(d, "menus"))
        assert out.returncode == 0 and freeze in out.stdout and forget not in out.stdout, out.stdout + out.stderr
        for text, words in (("--game-start --cache test-game --preferences sometimes\n" + body, "--preferences takes"),
                            ("--preferences frozen\n1     press start-button 8    # title screen [0x9]: start\n",
                             "goes with --cache")):
            written(os.path.join(d, "start.txt"), "# a test path\n# menus: " + text)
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
    """The bases of a call's copies stay as the scripts give them while their ports are free. Where another program uses
    one of the ports, or another runner plays there, all of them move up together; a call that ends gives its own back,
    and one that finds none is told so."""
    own = {"--online-loopback": ["47100,47200"], "--tag": ["t"]}
    bases = bases_of(own)
    assert bases == [47100, 47200] and bases_of({"--tag": ["t"]}) == []
    assert moved(own, 20) == {"--online-loopback": ["47120,47220"], "--tag": ["t"]} and moved({}, 20) == {}
    # (a scratch folder for the runners' marks: a set may be going on this PC)
    with tempfile.TemporaryDirectory() as d, replaced(tempfile=types.SimpleNamespace(gettempdir=lambda: d)):
        with free_shift(PLAY, bases) as first, free_shift(PLAY, bases) as second:
            assert [first, second] == [0, 10], (first, second)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
            other.bind(("0.0.0.0", bases[1] + 1006))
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
    """The harness's command for a path on the native network that starts a game: port/play's settings for the loopback
    copies, the kept cache's drives spelled for the Windows program, the settings a
    Linux run gets, and no title delay; a path with none of these has none of those settings, and no network. Both
    play the one image."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = run_py("--windows", "--dry-run", "--ready", "90", "--draw-frames", "1s", "--pace", "0.2", "--caches",
                   "c1,c2", "--menus-out", d, "game-link-guest", "settings")
    assert p.returncode == 0, p.stdout + p.stderr
    link, plain = [line.split() for line in p.stdout.strip().splitlines()]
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
    for name, value in (("ONLINE_SETTINGS", NETWORK_SETTINGS), ("ONLINE_ADDRESS_SETTING", NETWORK_OFF[:-4])):
        assert re.search(r'^(\w+, )?%s\b.* = .*"%s"' % (name, value), rule, re.M), (name, value)
    # the words of each end a Windows run can have
    for stop, words in (({"kind": "crash", "what": "a bad memory access", "at": {"text": "f (x.cpp)"}, "stack": [
            {"text": "g"}]}, "a bad memory access at f (x.cpp) (chain: g)"),
            ({"kind": "exit", "status": 0}, "the program ended by itself with status 0"),
            ({"kind": "missing", "missing": "n", "group": "x", "called from": {"text": "f"}},
             "a missing function, n (x), called from f")):
        assert stop_text(stop) == words, stop_text(stop)
