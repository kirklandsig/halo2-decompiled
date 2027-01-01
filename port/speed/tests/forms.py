"""Tests of compare_forms.py and the parts of measure/ that it uses, without the game.
A form has a name and can specify a program and drawing settings. A turn is a stretch of a run drawn by one form.
The checks cover a form's settings, the order and averages of turns, a run's processors and its way of drawing, and
access to a running program's memory."""
import argparse
import os
import shutil
import subprocess
import time

import compare_forms
from measure import builds, launch, processes, processors, scenes, symbols, turn_tables
from tests.common import check, close, compiled, scratch


def words_of_a_form():
    good = [tuple(compare_forms.parse_form(text)) for text in ("rows:port_a=1, port_b=-1", "start@build/x.elf:")]
    refused = 0
    for text in ("rows", ":port_a=1", "rows:port_a"):
        try:
            compare_forms.parse_form(text)
        except argparse.ArgumentTypeError:
            refused += 1
    check("turns: a form's name, image and settings, and three that are none",
          good == [("rows", None, {"port_a": 1, "port_b": -1}), ("start", "build/x.elf", {})] and refused == 3, good)


def order_and_windows():
    check("turns: every round each form once, every other round the other way round",
          turn_tables.order_of(3, 3) == [0, 1, 2, 2, 1, 0, 0, 1, 2] and turn_tables.order_of(1, 2) == [0, 0])
    turns = [{"at": at, "round": number, "draws": draws} for at, number, draws in (
        (1, 0, 697), (2, 0, 700), (3, 1, 697), (4, 1, 400), (5, 2, 690))]

    def seconds(text):
        return [t["at"] for t in turn_tables.in_window(turns, scenes.parse_window(text))]
    check("turns: a window of the run by its seconds, and by a scene's draws a frame",
          tuple(scenes.parse_window("a menu:12-30.5")) == ("a menu", 12.0, 30.5, None) and
          seconds("part:2-4") == [2, 3] and seconds("the scene:697") == [1, 2, 5])


def processors_of_a_run():
    nodes = [[0, 1, 2, 3, 4], [5, 6, 7, 8, 9]]
    held = [processors.own_processors(range(10), 4, number) for number in range(2)]
    near = [processors.own_processors(range(10), 4, number, nodes) for number in range(2)]
    try:
        processors.own_processors(range(10), 4, 2)
        room = True
    except ValueError:
        room = False
    check("turns: a run's own processors, the last ones first, beside one memory, and no more than there are",
          held == [{6, 7, 8, 9}, {2, 3, 4, 5}] and near == [{6, 7, 8, 9}, {1, 2, 3, 4}] and not room and
          processors.own_processors(range(10), 8, 0, nodes) == set(range(2, 10)), held + near)


def turn_means_and_summary():
    """Check turn measurements across a counter wrap, comparisons within rounds and the summary table."""
    mean, error = turn_tables.mean_error([1.0, 2.0, 3.0, 4.0])
    check("turns: a mean and its standard error, none for one value", mean == 2.5 and close(error, 0.6454972) and
          turn_tables.mean_error([5.0]) == (5.0, None) and turn_tables.mean_error([]) == (None, None))
    # (the load doubles in the second round)
    turns = [{"form": form, "round": number, "work": work, "fps": 10.0, "got": 2.0, "draws": 697.0}
             for form, number, work in ((0, 0, 100.0), (1, 0, 80.0), (1, 1, 160.0), (0, 1, 200.0))]
    rows = first, second = turn_tables.summarize(["start", "end"], turns, 4)
    check("turns: a form against the first of the same round, whatever the load between rounds",
          first["turns"] == second["turns"] == 2 and first["less"] is None and close(second["less"], 0.2) and
          close(second["less_error"], 0) and second["work"] == 120.0 and close(second["most"], 4000 / 120.0), rows)
    end = compare_forms.FrameEnd
    turn = turn_tables.turn_of(1, 3, end(10.0, 0xfffffffe, 1000, 5.0), end(12.0, 18, 14940, 9.0))
    check("turns: a turn between two frames' ends, its frame count come round",
          [turn[name] for name in ("form", "round", "work", "fps", "got", "draws")] == [1, 3, 200.0, 10.0, 2.0, 697.0], turn)
    text = turn_tables.turns_table(rows).splitlines()
    check("turns: the table, a row a form", len(text) == 4 and
          text[2].startswith("| start | 2 | 150.0 | 50.0 | - | - | 10.0 |") and
          text[3] == "| end | 2 | 120.0 | 40.0 | 20.0% | 0.0 | 10.0 | 2.00 | 33.3 | 697 |", text[-1])


def names_of_a_program():
    source = "static int port_own = 3; int port_all = 4; int main(void) { return port_own + port_all; }\n"
    program, bare = compiled("names", source, "-O0"), compiled("bare", source, "-O0", "-s")
    if not program or not bare:
        return
    at = symbols.addresses_of(program, {"port_own", "port_all"})
    try:
        symbols.addresses_of(program, {"port_none"})
        missing = False
    except ValueError:
        missing = True
    check("turns: an image's numbers by name, local ones too, and a name it has not",
          len(at) == 2 and at["port_own"] != at["port_all"] and missing, at)
    shutil.copy(program, bare + ".debug")
    check("turns: the names of a program that keeps them in a file of their own",
          symbols.addresses_of(bare, {"port_own", "port_all"}) == at, bare)


def memory_of_a_run():
    """Check that compare_forms.Game can read a variable across a program restart and write it afterward.
    The program restarts itself as the port does to set up its memory layout.
    It waits for a byte from the test before calling execv. Only the new
    process image sets port_own to 5 and signals the test.
    After the program exits, a read must raise GameEnded and ending it again must be harmless."""
    program = compiled("again", r"""
#include <unistd.h>
int port_own = 3;
int main(int argc, char **argv)
{
	char *again[] = { argv[0], "again", 0 };
	char word;
	if (argc == 1)
	{
		if (read(0, &word, 1) == 1)
			execv("/proc/self/exe", again);
		return 1;
	}
	port_own = 5;
	int sent = write(1, "5", 1);
	int received = read(0, &word, 1);
	return sent + received;
}
""", "-O0", "-no-pie")
    if not program:
        return
    process = subprocess.Popen([program], start_new_session=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
    game = compare_forms.Game(os.path.dirname(program), process, symbols.addresses_of(program, {"port_own"}))
    got = [game.read_number("port_own")]
    process.stdin.write(b"1")
    if process.stdout.read(1) != b"5":
        process.stdin.close()
        process.stdout.close()
        check("turns: the program restarts", False, "exit %d" % process.wait(timeout=10))
        return
    got.append(game.read_number("port_own"))
    game.set({"port_own": 7})
    got.append(game.read_number("port_own"))
    process.kill()
    process.wait()
    process.stdin.close()
    process.stdout.close()
    try:
        game.read_number("port_own")
        gone = False
    except compare_forms.GameEnded:
        gone = True
    game.end()
    check("turns: the numbers of a run that starts itself again, read and written; none of one that ended",
          got == [3, 5, 7] and gone, got)


def work_of_the_main_thread():
    """Check that main-thread processor time excludes work done by other threads.
    A second thread works while the main thread sleeps."""
    program = compiled("two", (
        "#include <pthread.h>\n#include <unistd.h>\nstatic void *work(void *p) { for (;;) *(volatile int *)p += 1; }\n"
        "int main(void) { static int n; pthread_t t; pthread_create(&t, 0, work, &n); sleep(20); return 0; }\n"),
        "-O0", "-lpthread")
    if not program:
        return
    process = subprocess.Popen([program])
    limit = time.time() + 15
    while processes.processor_seconds(process.pid) < 0.2 and time.time() < limit:
        time.sleep(0.05)
    main, both = processes.processor_seconds(process.pid, True), processes.processor_seconds(process.pid)
    process.kill()
    process.wait()
    check("turns: the main thread's work alone, and that of all threads", both >= 0.2 and 0 < main < both / 4, (main, both))


def way_of_drawing():
    def environment(graphics, base):
        return launch.environment("/r", graphics=graphics, own=["A=1"], base=base)
    folder, before = scratch("card"), {"LD_LIBRARY_PATH": "/before"}
    card = launch.quiet_card(folder, before)["LD_LIBRARY_PATH"].split(os.pathsep)
    check("turns: the way of drawing: none asked for, the host's card, and the card that takes no time before any other",
          "HALO2_PORT_GRAPHICS" not in environment("software", {}) and
          [environment(graphics, {})["HALO2_PORT_GRAPHICS"] for graphics in ("vulkan", "quiet")] == ["vulkan"] * 2 and
          environment("quiet", {})["A"] == "1" and card == [builds.build_quiet_card(folder), "/before"] and
          os.path.exists(os.path.join(card[0], "libvulkan.so.1")), card)


def place_of_the_count():
    place = processes.swaps_offset()
    # i686 record layout of port_graphics_state in graphics_core.h, just after back_buffer_scale[2].
    check("turns: the frame count's place in its structure", place == 928, place)
