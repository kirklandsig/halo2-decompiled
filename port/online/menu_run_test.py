#!/usr/bin/env python3
"""port/online/menu_run_test.py: test the menu readers, reports and --windows-desktop without Wine or game data.
Start at the list of checks in main. The desktop checks come first.
The report checks start at a_caller_gets_its_own_calls. The last two
checks cover names and counts in lists and changes to a session.

A stand-in for Wine's explorer reads the desktop name, size and batch file
from its command line. It starts a program that outlives the launcher.
The runner must find that program and collect its output and exit status.

    python3 port/online/menu_run_test.py

Needs Linux with /proc, Python 3 and a C compiler (clang or cc).
The test keeps its scratch files in a temporary folder.
"""

import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import types
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))
import link                                       # noqa: E402  (port/link.py)
import menu_copies                                # noqa: E402
import menu_report                                # noqa: E402
import menu_screens                               # noqa: E402

FAKE_WINE = r'''#!%s
import os, re, subprocess, sys
desktop, cmd, option, batch = sys.argv[2:6]
assert sys.argv[1] == "explorer" and cmd == "cmd" and option == "/c", sys.argv
host = lambda p: p[2:].replace("\\", "/").replace("%%%%", "%%")
text = open(host(batch), newline="").read()
image, out, err = re.search(r'^"([^"]*)" > "([^"]*)" 2> "([^"]*)"', text, re.M).groups()
status = re.search(r'> "([^"]*status\.txt)"', text).group(1)
with open("seen.txt", "w") as f:
    f.write("%%s display %%s\n" %% (desktop, os.environ.get("DISPLAY")))
if os.fork() == 0:
    with open(host(out), "w") as o, open(host(err), "w") as e:
        code = subprocess.call([host(image)], stdout=o, stderr=e)
    with open(host(status), "w") as f:
        f.write("status %%d\n" %% code)
    os._exit(0)
'''

# The program waits for the test to create IMAGE.over beside the executable.
# The test creates it after finding the program's ELF header in memory.
# The program's stderr and exit status identify what the runner must collect.
IMAGE = r"""#include <stdio.h>
#include <unistd.h>
int main(int count, char **words)
{
	char over[4096];
	snprintf(over, sizeof(over), "%s.over", words[0]);
	fprintf(stderr, "it runs\n");
	while (access(over, F_OK) != 0)
		usleep(10000);
	return 7;
}
"""


def wait(poll, seconds=120.0):
    """Return the first truthy result of poll(), or fail after seconds."""
    until = time.time() + seconds
    while time.time() < until:
        got = poll()
        if got:
            return got
        time.sleep(0.02)
    raise AssertionError("nothing came in %g s" % seconds)


def a_copy_runs_on_its_own_desktop(d):
    """Check that the runner can tell two copies of the same program apart.
    It uses the executable and each copy's own drive folder to find the
    process. Check the captured output, exit status and desktop settings,
    including the absence of DISPLAY."""
    wine, image = os.path.join(d, "wine"), os.path.join(d, "image")
    with open(wine, "w") as f:
        f.write(FAKE_WINE % sys.executable)
    os.chmod(wine, 0o755)
    with open(image + ".c", "w") as f:
        f.write(IMAGE)
    subprocess.run([shutil.which("clang") or "cc", "-o", image, image + ".c"], check=True)
    copies = []
    for i in range(2):
        folder = os.path.join(d, "copy%d" % i)
        os.makedirs(folder)
        env = dict(os.environ, HALO2_PORT_ROOT="Z:" + os.path.join(folder, "root").replace("/", "\\"), DISPLAY=":77")
        c = menu_copies.Copy("copy%d" % i, None, folder)
        c.windows = (image, 0)
        c.proc = menu_copies.DesktopCopy(link, wine, image, os.path.join(folder, "windows-desktop"),
                                         "800x600", "desk-%d" % i, env)
        copies.append(c)
    pids = [wait(lambda c=c: c.memory() and c.proc.pid) for c in copies]
    assert len(set(pids)) == 2 and all(p != c.proc.starter.pid for p, c in zip(pids, copies)), pids
    assert all(os.path.realpath("/proc/%d/exe" % p) == os.path.realpath(image) for p in pids)
    with open("/proc/%d/mem" % pids[0], "rb") as mem:       # (a descendant of this process: it may be read)
        mem.seek(copies[0].base)
        assert mem.read(4) == b"\x7fELF"
    assert copies[0].proc.poll() is None
    with open(image + ".over", "w"):
        pass
    start = time.time()
    copies[0].follower(copies[0].proc.stderr, start)        # returns once the copy has ended
    assert [l for _, l in copies[0].lines] == ["it runs"], copies[0].lines
    assert [wait(c.proc.poll) for c in copies] == [7, 7]
    with open(os.path.join(copies[1].proc.folder, "seen.txt")) as f:
        assert f.read() == "/desktop=desk-1,800x600,null display None\n"
    assert not [p for p in pids if os.path.exists("/proc/%d/exe" % p)], "a program is left"


def a_program_that_never_starts_ends_the_copy(d):
    """Wine's command ends with no status written: its own status stands."""
    folder = os.path.join(d, "never")
    os.makedirs(folder)
    was, menu_copies.DESKTOP_STATUS_WAIT = menu_copies.DESKTOP_STATUS_WAIT, 0.3
    try:
        wine = os.path.join(d, "wine-none")
        with open(wine, "w") as f:
            f.write("#!/bin/sh\nexit 3\n")
        os.chmod(wine, 0o755)
        copy = menu_copies.DesktopCopy(link, wine, os.path.join(d, "image"),
                                       os.path.join(folder, "windows-desktop"), "800x600",
                                       "desk", dict(os.environ, HALO2_PORT_ROOT="Z:\\never"))
        assert wait(copy.poll) == 3
    finally:
        menu_copies.DESKTOP_STATUS_WAIT = was


def the_option_is_refused_where_it_means_nothing(d):
    for more, words in ((["--windows-desktop"], "only a Windows copy"),
                        (["--windows", "--windows-desktop", "wide"], "a size as WxH")):
        p = subprocess.run([sys.executable, os.path.join(HERE, "menu_run.py"), "--tag", "none", "--drive-d", d,
                            "--copy", "a=system-link-host"] + more, capture_output=True, text=True)
        assert p.returncode and words in p.stderr, (more, p.returncode, p.stderr[-400:])


def a_caller_gets_its_own_calls():
    """The trace's number is the function's, whoever calls it. A second caller of it is not given the first one's calls."""
    line = "port online: call %s from 0x%08x, call %d, at 5 ms"
    calls = [("often", 0x1001, n) for n in list(range(1, 17)) + [32, 64]] + [("often", 0x2001, 128)] + \
        [("seldom", 0x1001, n) for n in range(1, 10)] + [("seldom", 0x2001, 10)]
    copy = types.SimpleNamespace(lines=[(float(i), line % call) for i, call in enumerate(calls)], moved=lambda: 0)
    names = types.SimpleNamespace(where=lambda at: {0x1000: "one", 0x2000: "two"}[at])
    got = [" ".join(row.split()[2:]) for row in menu_report.summarize_calls(copy, names)[1:]]
    assert got == ["often 18 (128+ in all) from one", "often 1 (128+ in all) from two", "seldom 9 from one", "seldom 1 from two"], got


def windows_reports_the_callers():
    """Check the place and the callers that the summary names for a Windows copy.
    A crash report is used before the time limit's. Each report has an image base
    of its own, which gives the load offset. Adjacent duplicate callers become one."""
    copy = types.SimpleNamespace(name="a", status=1, snapshots_kept=0, windows=("test.exe", 0x1000))
    names = types.SimpleNamespace(where=lambda at: {0x1010: "here", 0x1020: "one", 0x1030: "two"}[at])
    limit = "port windows: the main thread at 0x00002010 (image base 0x00002000)"
    crash = "port windows: crash: exception 0x00000001 at 0x00003010 (image base 0x00003000)"
    callers = "  callers found on its stack (a stale one may be among them): "
    copy.lines = [(1, limit + "; stack: 0x00002021 0x00002021 0x00002031")]
    assert menu_report.summarize_windows(copy, names, 1)[1:] == [
        "  the main thread at the time limit: here", callers + "one <- two"]
    copy.lines.append((2, crash + "; stack: 0x00003031"))
    assert menu_report.summarize_windows(copy, names, 1)[1:] == ["  exception 0x00000001 at here", callers + "two"]
    copy.lines = [(2, crash)]
    assert menu_report.summarize_windows(copy, names, 1)[1:] == ["  exception 0x00000001 at here"]


def plan_notes_follow_the_heading():
    """A plan always has its heading, even with no presses or waits."""
    planner = types.SimpleNamespace(steps=[], index=0, stopped=None, notes=[(0, "screens: none")],
                                    list_views=[], guest_outcomes=[], account_views=[], end_views=[], profile_taken=None)
    copy = types.SimpleNamespace(planner=planner)
    heading = "  plan: 0 of 0 steps done; presses and waits: "
    assert menu_report.summarize_plan(copy) == [heading + "0"]
    planner.notes.append((1.2, "press A"))
    assert menu_report.summarize_plan(copy) == [heading + "1", "        1.2 s  press A"]


def names_and_counts_in_lists():
    """Account names end at zero or the field boundary. A longer pool gets a note."""
    for tag, expected in [(b"\0next", ""), (b"A\xff\0B", "A\ufffd"), (b"0123456789abcdefX", "0123456789abcdef")]:
        assert menu_screens.read_gamertag(b"----" + tag, 4) == expected
    view = dict(items=[dict(name="item", index=None)], focus=0, data=1)
    for reader in (menu_screens.ProfileList, menu_screens.PauseList):
        assert reader.describe(view) == "1 item [focus]"
        assert reader.describe(dict(view, data=2)) == "1 item [focus]; 2 in the list's pool"


def session_changes_are_logged_once(d):
    """Check the order of the leadership, lobby state and player reports
    for a made-up session at the lowest accepted address. Moving between
    two live states must add no lines. Leaving the live range must end
    leadership and report no session, each just once. Changing the owner's
    state replaces its mark, and losing the manager removes the mark."""
    symbols = [(0, "D", menu_screens.SESSION_MANAGER), (256, "D", menu_screens.SLOTS)]
    with mock.patch.object(menu_screens, "image_symbols", return_value=(symbols, 0)):
        session = menu_screens.Session("test")
    copy = menu_copies.Copy("a", None, d)
    copy.memory = lambda: (0, 0)
    address = menu_screens.MIN_POINTER
    data = bytearray(address + menu_screens.SESSION_LIVE + 4)
    data[menu_screens.SESSION_INITIALIZED] = 1
    data[menu_screens.SESSION_STATE] = menu_screens.SESSION_PRE_GAME
    struct.pack_into("<I", data, menu_screens.SESSION_OBJECT, address)
    data[address + menu_screens.SESSION_MEMBERS] = 1
    data[address + menu_screens.SESSION_PLAYERS] = 2

    def open_copy(path, *args, **kwargs):
        return io.BytesIO(data) if path == "/proc/0/mem" else open(path, *args, **kwargs)

    history = {}
    with mock.patch.object(menu_screens, "open", open_copy, create=True):
        first_live, last_live = 3, 8
        for t, state in enumerate((first_live, last_live, last_live + 1, first_live - 1)):
            data[address + menu_screens.SESSION_LIVE] = state
            session.look(copy, t, history)
            session.log_session_details(copy, t)
        assert menu_screens.session_state(history[copy.name]) == menu_screens.SESSION_PRE_GAME
        data[menu_screens.SESSION_STATE] = menu_screens.SESSION_IN_GAME
        session.look(copy, 4, history)
        assert menu_screens.session_state(history[copy.name]) == menu_screens.SESSION_IN_GAME
        data[menu_screens.SESSION_INITIALIZED] = 0
        session.look(copy, 5, history)
        assert menu_screens.session_state(history[copy.name]) is None
    with open(os.path.join(d, "session.txt")) as log:
        assert log.read().splitlines() == [
            "     0.0 leads the session",
            "     0.0 1 pre-game (the lobby)",
            "     0.0 1 machine, 2 players, game type 0; this machine's own players: 0",
            "     2.0 does not lead the session",
            "     2.0 no session; this machine's own players: 0",
            "     4.0 3 in the game",
            "     5.0 no session manager"]


def main():
    link.child_subreaper(True)      # (so the test adopts the program and can read its memory)
    failed = 0
    with tempfile.TemporaryDirectory() as d:
        checks = (
            (a_copy_runs_on_its_own_desktop, d),
            (a_program_that_never_starts_ends_the_copy, d),
            (the_option_is_refused_where_it_means_nothing, d),
            (a_caller_gets_its_own_calls,),
            (windows_reports_the_callers,),
            (plan_notes_follow_the_heading,),
            (names_and_counts_in_lists,),
            (session_changes_are_logged_once, d),
        )
        for check, *args in checks:
            try:
                check(*args)
                print("ok      " + check.__name__)
            except AssertionError as e:
                failed += 1
                print("FAILED  %s: %s" % (check.__name__, e))
    return 1 if failed else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
