"""Check how the runner keeps saves between scripts and detects lost or damaged saves.

Start with kept_saves_go_from_one_path_to_the_next for the folders that scripts share.
every_step_of_a_save_is_judged checks what happens at each disk operation.
saves_are_copied_and_damaged_for_a_test checks the copies that a test starts on.
"""
import contextlib
import io
import os
import re
import shutil
import signal
import subprocess
import tempfile
from unittest.mock import mock_open, patch

from runner.saves_folders import SAVES, ready_saves, saves_env, saves_folder
from runner.scripts import script_settings
from saves import (
    ACTION_MS, HARMS, NAME_FILE, build, harm, main, many, read_log, running, saves_after_start, saves_in, sign, signed,
    split_name, steps_table, watch, watched_table)
from tests.common import Skip, check, scratch_root, scripts, written


@check
def kept_saves_go_from_one_path_to_the_next():
    """Check that a script with --saves uses a folder that another script makes with --saves-new.
    The Linux and the Windows program each have a folder of their own for it, and a damaged copy has its own too.
    The settings put the saves' two drives, u and t, in that folder."""
    made, used = set(), set()
    for path in scripts():
        own, _ = script_settings(path)
        for option, those in (("--saves-new", made), ("--saves", used)):
            if option in own:
                those.add(own[option][-1])
    assert used and used <= made, (sorted(used), sorted(made))
    folder, there = saves_folder({"--saves": ["x"]}), saves_folder({"--saves-new": ["x"]}, "-windows")
    assert os.path.basename(folder) == "x" and os.path.basename(there) == "x-windows"
    assert saves_folder({}) is None
    hurt = saves_folder({"--saves": ["x"], "--saves-harm": ["cut"]}, "-windows")
    assert os.path.basename(hurt) == "x-cut-windows"
    env = saves_env(folder)
    assert env == ["HALO2_PORT_DRIVE_U=" + os.path.join(folder, "u"), "HALO2_PORT_DRIVE_T=" + os.path.join(folder, "t")]


# A 32-bit program that makes the steps it reads from its input in the folder of its first argument.
# A line is "STEP PLACE [SOURCE]": the step, the file or folder it works on, and a file in the folder of the second
# argument whose bytes it writes. "whole" writes them all at once. "wait" takes milliseconds in place of PLACE.
STEPS_PROGRAM = r"""
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static char bytes[4096];
int main(int count, char **words)
{
	char line[512], what[32], place[256], from[256], at[1024];
	while (count == 3 && fgets(line, sizeof(line), stdin))
	{
		int file, in, answer = 0, n = sscanf(line, "%31s %255s %255s", what, place, from);
		ssize_t size = 0, first_write;
		if (n < 2)
			return 2;
		snprintf(at, sizeof(at), "%s/%s", words[2], from);
		if (n == 3 && (in = open(at, O_RDONLY)) >= 0)
		{
			size = read(in, bytes, sizeof(bytes));
			close(in);
		}
		snprintf(at, sizeof(at), "%s/%s", words[1], place);
		/* The "parts" command writes the 20-byte signature separately. */
		first_write = strcmp(what, "parts") == 0 ? size - 20 : size;
		if (strcmp(what, "wait") == 0)
			usleep(1000 * (unsigned)strtoul(place, NULL, 10));
		else if (strcmp(what, "folder") == 0)
			answer = mkdir(at, 0777);
		else if (strcmp(what, "delete") == 0)
			answer = unlink(at);
		else if (strcmp(what, "remove") == 0)
			answer = rmdir(at);
		else if ((file = open(at, O_WRONLY | O_CREAT, 0666)) < 0)
			answer = -1;
		else if (strcmp(what, "room") == 0)
		{
			/* a length and its room, as the runtime gives them to a save's file */
			answer = ftruncate(file, 8192) != 0 || fallocate(file, 0, 0, 8192) != 0 ? -1 : 0;
			n = errno;
			close(file);
			errno = n;
		}
		else
		{
			if (write(file, bytes, (size_t)first_write) != first_write ||
				(first_write != size && write(file, bytes + first_write, 20) != 20))
				answer = -1;
			n = errno;
			close(file);
			errno = n;
		}
		puts(answer < 0 ? strerror(errno) : "0");
		fflush(stdout);
	}
	return 0;
}
"""


@check
def every_step_of_a_save_is_judged():
    """Check that saves.py and disk_test_library.c see each step of a save and name those where a stop would leave
    neither the old nor the new one. A small 32-bit program makes a save, writes over it in place, gives it another name
    as the game does (a new one made, the old one deleted, and only then the new one's bytes) and deletes it.
    On a full disk creating a file fails with its reason, and so does reserving room for a file's length.
    A program told to stop is gone before its step."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        def at(*parts):
            return os.path.join(d, *parts)
        source, program, library = at("steps.c"), at("steps"), at("disk.so")
        written(source, STEPS_PROGRAM)
        p = subprocess.run(["gcc", "-m32", "-D_FILE_OFFSET_BITS=64", "-o", program, source], capture_output=True,
                           text=True) if shutil.which("gcc") else None
        if p is None or p.returncode:
            raise Skip("no 32-bit C compiler")
        assert build(library) is None
        old, new = (sign(bytes([i]) * 480 + bytes(20)) for i in (1, 2))
        assert signed(old) and not signed(old[:-1] + b"\0")
        for name, data in (("old", old), ("new", new), ("name-a", "Kind: a".encode("utf-16le")),
                           ("name-b", "Kind: b".encode("utf-16le"))):
            with open(at(name), "wb") as f:
                f.write(data)

        def run(name, lines, **env):
            os.makedirs(at(name, "u"), exist_ok=True)
            os.makedirs(at(name + ".keep"), exist_ok=True)
            p = subprocess.run(
                [program, at(name, "u"), d], input="".join(x + "\n" for x in lines), text=True, capture_output=True,
                env=dict(os.environ, LD_PRELOAD=library, HALO2_MENUS_DISK=at(name, "u"),
                         HALO2_MENUS_DISK_LOG=at(name + ".log"), HALO2_MENUS_DISK_KEEP=at(name + ".keep"), **env))
            return p.returncode, p.stdout.split("\n")[:-1]

        def make(folder, name):
            return ["folder " + folder, "whole %s/savename.port %s" % (folder, name)]
        wait = ["wait %d" % (ACTION_MS + 200)]
        status, said = run("all", make("1", "name-a") + ["whole 1/profile old"] + wait + ["parts 1/profile new"] +
                                  wait + make("2", "name-b") +
                                  ["delete 1/savename.port", "delete 1/profile", "remove 1", "parts 2/profile old"] +
                                  wait + ["delete 2/savename.port", "delete 2/profile", "remove 2"])
        assert status == 0 and set(said) == {"0"}, (status, said)
        lines, lost = steps_table(at("all.keep"), at("all.log"), at("all"))
        kinds = [re.sub(r"^action \d+: |; .*", "", x) for x in lines if x.startswith("action")]
        assert kinds == ["a save made", "a save changed or renamed", "a save changed or renamed",
                         "a save deleted"], lines
        bad = [x.split()[2:4] for x in lines if "LOST: neither" in x]
        # An overwrite risks loss between the data and signature writes.
        # A rename risks loss from deletion of the old name until the new signature is written.
        assert [x[1] for x in bad] == ["write", "delete", "remove", "open", "write", "write"], (bad, lines)
        assert sum("LOST" in x for x in lines) == lost

        # Replay the library's snapshots as successive polls. watch() should keep only changes.
        # Step 22 closes the renamed save's profile. Steps 23 to 25 delete that save and are left out.
        last_snapshot = 22
        states = [saves_in(at("all.keep", "%04d" % n)) for n in range(1, last_snapshot + 1)]
        looks, times = iter(states), {s.number: s.time_ms for s in read_log(at("all.log"))}
        seen = watch("", lambda: False, lambda: next(looks, states[-1]), 0)
        assert [s for _, s in seen] == [s for s, before in zip(states, [None] + states) if s != before], seen
        table, caught = watched_table([(times[n], s) for n, s in enumerate(states, 1) if n == 1 or s != states[n - 2]])
        assert caught == sum("LOST" in x for x in table) >= 1 and "neither the old nor the new one" in "".join(
                table), table

        # The disk fills from the named step onward. A stop interrupts the step before it runs.
        close_name, set_profile_length, write_profile = "4", "6", "6"
        status, said = run("full", make("1", "name-a") + ["whole 1/profile old"], HALO2_MENUS_DISK_FULL=close_name)
        assert status == 0 and said[:2] == ["0", "0"] and said[2] == "No space left on device", said
        full = saves_in(at("full"))
        assert [s for s, _, _ in full.values()] == ["no file"], full
        # (the length itself takes none: only the room asked for after it is missing)
        status, said = run("room", make("1", "name-a") + ["room 1/profile"], HALO2_MENUS_DISK_FULL=set_profile_length)
        assert status == 0 and said == ["0", "0", "No space left on device"], said
        assert [(s.operation, s.answer) for s in read_log(at("room.log"))[-4:]] == [
            ("open or make", "0"), ("set length", "0"), ("take room", "No space left on device"), ("close", "0")]
        status, said = run("stop", make("1", "name-a") + ["whole 1/profile old"], HALO2_MENUS_DISK_STOP=write_profile)
        stopped = saves_in(at("stop"))
        assert status == -signal.SIGKILL and [s for s, _, _ in stopped.values()] == ["damaged"], (status, said, stopped)


@check
def the_saves_tool_answers_each_command():
    """Check the output and exit status of the judge, many and harm commands in saves.py.
    Pass the arguments a person types. Try whole saves, a damaged save, a missing source
    folder and a target folder that already exists."""
    def run(*words):
        said = io.StringIO()
        with contextlib.redirect_stdout(said), contextlib.redirect_stderr(said):
            try:
                status = main(list(words))
            except SystemExit as e:
                status = e.code
        return status, said.getvalue()
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        one, two, hurt = (os.path.join(d, name) for name in ("one", "two", "hurt"))
        os.makedirs(os.path.join(one, "u", "00000001"))
        for n, data in ((NAME_FILE, "Kind: somebody".encode("utf-16le")), ("profile", sign(bytes(120)))):
            with open(os.path.join(one, "u", "00000001", n), "wb") as f:
                f.write(data)
        assert run("many", one, two, "3") == (0, "") and run("harm", two, hurt, "cut") == (0, "")
        assert run("judge", one, two)[0] == 0 and run("judge", two, hurt)[0] == 1
        for words in (("many", one, two, "3"), ("harm", one, two, "cut")):
            assert run(*words) == (1, "menus/saves.py: %s is there already\n" % two), words
        none, new = os.path.join(d, "none"), os.path.join(d, "new")
        for words in (("judge", none), ("many", none, new, "3"), ("harm", none, new, "cut")):
            status, said = run(*words)
            assert status == 2 and "there is no folder " + none in said and not os.path.exists(new), (words, said)


def thirty_saves(d):
    """Make thirty whole saves in the folder "b" of D with saves.py, from one in "a": (that folder, what saves_in finds)."""
    first, name = os.path.join(d, "a", "u", "00000001"), "Kind: somebody"
    os.makedirs(first)
    for n, data in ((NAME_FILE, name.encode("utf-16le")), (
            "profile", sign("somebody".encode("utf-16le") + bytes(100) + bytes(20)))):
        with open(os.path.join(first, n), "wb") as f:
            f.write(data)
    many(os.path.join(d, "a"), os.path.join(d, "b"), 30)
    return os.path.join(d, "b"), saves_in(os.path.join(d, "b"))


@check
def saves_are_copied_and_damaged_for_a_test():
    """saves.py makes the requested number of whole saves with distinct names.
    Each damage test changes one save and leaves the others alone. The twin test adds a whole copy instead."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        whole, found = thirty_saves(d)
        assert len(found) == 30 and set(s for s, _, _ in found.values()) == {"whole"}, found
        assert len(set(n for _, n, _ in found.values())) == len(set(c for _, _, c in found.values())) == 30
        assert split_name("Kind: M00001") == ("Kind: ", "M00001")
        for kind in HARMS:
            target = os.path.join(d, kind)
            harm(whole, target, kind)
            now = saves_in(target)
            if kind == "twin":
                assert now == dict(found, **{"%08X" % 31: found["%08X" % 30]}), now
                continue
            states = [s for s, _, _ in now.values()]
            assert states == ["whole"] * 29 + [{"gone": "no file", "unnamed": "no name"}.get(kind, "damaged")], (
                    kind, states)
        # A twin gets a free number beside folders that a player or another system named.
        for named, free in (("00000001 - Copy", "0000001F"), ("0000001f", "00000020"), ("FFFFFFFF", "00000001")):
            odd = os.path.join(d, "odd " + free)
            os.makedirs(os.path.join(odd, "u"))
            for own in ("00000010", "0000001E", named):
                shutil.copytree(os.path.join(whole, "u", "00000001"), os.path.join(odd, "u", own))
            harm(odd, odd + " twin", "twin")
            assert set(saves_in(odd + " twin")) - set(saves_in(odd)) == {free}, (named, saves_in(odd + " twin"))


@check
def the_files_beside_a_save_count_by_their_names():
    """Check which files count when an interrupted save leaves extra copies of its data or name.
    A .port-whole copy takes precedence over the profile. A .new or .port-new copy does not.
    A name set aside during a rename counts until the replacement is whole. A name set aside
    for deletion never counts. Finally, a stand-in program repairs a copy at startup and
    leaves the original snapshot alone."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        whole, found = thirty_saves(d)
        harm(whole, os.path.join(d, "cut"), "cut")
        good = os.path.join(whole, "u", "%08X" % 30, "profile")
        # A valid .new or .port-new copy must leave the damaged profile classified as damaged.
        hurt = os.path.join(d, "cut", "u", "%08X" % 30)
        for side in ("profile.port-new", "profile.port-new-0000abcd", "profile.new"):
            shutil.copy(good, os.path.join(hurt, side))
            assert saves_in(os.path.join(d, "cut"))["%08X" % 30][0] == "damaged", side
        os.remove(os.path.join(hurt, "profile.port-new"))
        os.remove(os.path.join(hurt, "profile.port-new-0000abcd"))
        # Once the copy is named profile.port-whole, it takes precedence over profile.
        shutil.copy(good, os.path.join(hurt, "profile.port-whole"))
        assert saves_in(os.path.join(d, "cut")) == found
        os.remove(os.path.join(hurt, "profile.port-whole"))
        # the room the runtime keeps for a full disk is no save
        with open(os.path.join(d, "cut", "u", "port~saves.room"), "wb") as f:
            f.write(bytes(100))
        assert len(saves_in(os.path.join(d, "cut"))) == 30
        os.remove(os.path.join(d, "cut", "u", "port~saves.room"))
        # a name put away for another save counts until that one is whole; one put away for a delete does not
        old = os.path.join(whole, "u", "%08X" % 29)
        for other, there in ((30, "no name"), (0x99, "whole"), (0, "no name")):
            away = os.path.join(old, "savename.old-%08x" % other)
            os.rename(os.path.join(old, NAME_FILE), away)
            assert saves_in(whole)["%08X" % 29][0] == there, (other, there)
            os.rename(away, os.path.join(old, NAME_FILE))
        assert saves_in(whole) == found
        # Simulate startup recovery on a copy. The original snapshot must still contain profile.new.
        program = written(
            os.path.join(d, "begins"),
            "#!/bin/sh\nmv \"$HALO2_PORT_DRIVE_U/%08X/profile.new\" \"$HALO2_PORT_DRIVE_U/%08X/profile\"\n" % (30, 30))
        os.chmod(program, 0o755)
        assert saves_after_start(os.path.join(d, "cut"), program) == found
        assert os.path.exists(os.path.join(hurt, "profile.new"))


@check
def a_run_begins_on_the_saves_its_script_asks_for():
    """--saves-harm gives a run a fresh copy each time and leaves the kept saves alone, as --saves does.
    It damages one save unless the kind is twin, which adds a whole copy.
    --saves-new empties them, and then there is nothing to damage."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        whole, found = thirty_saves(d)
        out = os.path.join(d, "out")
        kept = os.path.join(out, SAVES, "x")
        shutil.copytree(whole, kept)
        own = {"--saves": ["x"], "--saves-harm": ["cut"]}
        for _ in range(2):
            hurt = saves_folder(own, out=out)
            ready_saves(own, hurt, out=out)
            assert sorted(os.listdir(hurt)) == ["t", "u"]
            assert [s for s, _, _ in saves_in(hurt).values()] == ["whole"] * 29 + ["damaged"]
            assert saves_in(kept) == found
        ready_saves({"--saves": ["x"]}, kept, out=out)
        assert saves_in(kept) == found
        ready_saves({"--saves-new": ["x"]}, kept, out=out)
        assert saves_in(kept) == {}
        try:
            ready_saves(own, hurt, out=out)
        except SystemExit as e:
            assert "no saves to damage" in str(e), e
        else:
            raise AssertionError("no saves were damaged")


@check
def damage_an_empty_save_without_flipping_a_bit():
    """Cutting, emptying or zeroing an empty file needs no middle byte."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        source = os.path.join(d, "source")
        os.makedirs(os.path.join(source, "1"))
        written(os.path.join(source, "1", NAME_FILE), "a")
        written(os.path.join(source, "1", "profile"), "")
        for kind in ("cut", "empty", "zero"):
            target = os.path.join(d, kind)
            harm(source, target, kind)
            assert os.path.getsize(os.path.join(target, "1", "profile")) == 0


@check
def save_reports_split_only_after_the_action_gap():
    """Each report must catch a lost save at the gap limit and start a new action one millisecond beyond it."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        log = os.path.join(d, "steps.log")
        seen, lines = [], []
        for number, ms in enumerate((0, ACTION_MS + 1, 2 * ACTION_MS + 1, 3 * ACTION_MS + 1), 1):
            folder = os.path.join(d, "%04d" % number)
            os.makedirs(os.path.join(folder, "1"))
            written(os.path.join(folder, "1", NAME_FILE), "a")
            if number != 3:
                with open(os.path.join(folder, "1", "profile"), "wb") as f:
                    f.write(sign(b"old" + bytes(20)))
            seen.append((ms, saves_in(folder)))
            lines.append("%d\twrite\t1/profile\t1\t0\t%d\n" % (number, ms))
        written(log, "".join(lines))
        for report, lost in (steps_table(d, log), watched_table(seen)):
            assert "in 2 actions" in report[-1], report
            assert lost == 1 and "LOST: 1 other save lost" in report[-3], report
        written(log, "")
        for report, lost in (steps_table(d, log), watched_table([])):
            assert "in 0 actions" in report[-1] and not lost, report


@check
def save_steps_identify_the_file_with_or_without_the_drive():
    """Check which part of a save an open operation touches with paths relative to the drive and to its parent."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as folder:
        log = os.path.join(folder, "steps.log")
        os.mkdir(os.path.join(folder, "0001"))
        for prefix in ("", "u/"):
            for path, part in (("1", "the folder"), ("1/profile", "the file"), ("1/" + NAME_FILE, "the name")):
                written(log, "1\topen\t%s%s\t0\t0\t1\n" % (prefix, path))
                lines, lost = steps_table(folder, log)
                assert not lost and part in lines[1], lines


@check
def a_save_watch_stops_at_a_zombie_or_a_missing_process():
    """Only the zombie state ends polling while the process record is still readable."""
    for state in ("S", "Z", "X"):
        with patch("builtins.open", mock_open(read_data="123 (a)b) %s 1" % state)):
            assert running(123) == (state != "Z")
    with patch("builtins.open", side_effect=FileNotFoundError):
        assert not running(123)
