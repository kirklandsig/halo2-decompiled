"""Stand-ins for the programs a check starts: games of a few lines of C, and harnesses that start them."""
import os
import shutil
import subprocess
import textwrap

from tests.common import Skip, not_built, written

# a stand-in for port/play/run.py: writes the report and the frame folder a run writes, for one script, under --out; it
# starts no game
STAND_IN = textwrap.dedent('''\
    import argparse, json, os, sys
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--every"); ap.add_argument("--png", action="store_true"); ap.add_argument("--out")
    ap.add_argument("--clean", action="store_true")
    ap.add_argument("--env", action="append"); ap.add_argument("--link-arg", action="append")
    a = ap.parse_args()
    if a.clean:
        print("clean"); sys.exit(0)
    d = os.path.join(a.out, a.name)
    os.makedirs(os.path.join(d, "frames"), exist_ok=True)
    open(os.path.join(d, "frames", "frame-000150.bmp"), "w").close()
    pad = [{"line": 3, "script second": 8, "run second": 10.0, "what": "start-button down", "note": ""},
           {"line": 3, "script second": 11, "run second": 13.0, "what": "start-button up", "note": ""},
           {"line": 4, "script second": 30, "run second": 32.0, "what": "a-button down", "note": ""},
           {"line": 5, "script second": 48, "run second": 50.0, "what": "a-button down", "note": ""}]
    frames = [{"number": 150, "second": 30.5, "lit": 900, "pixels": 1000, "colours": 12, "crc": "0badf00d",
               "size": "40 x 25"},
              {"number": 170, "second": 55.0, "lit": 800, "pixels": 1000, "colours": 9, "crc": "12345678",
               "size": "40 x 25"}]
    reached = {"frames": 200, "frames_last_changed": 59.0, "seconds": 60.0}
    stop = {"signal": 11, "at": {"text": "signin_screen_join_pressed+0x10 (src/signin_screen.cpp)"},
            "what": "a fault", "chain": [{"text": "x+0x1"}]}
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "reached": reached, "stop": stop}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
''')
SCRIPT = textwrap.dedent('''\
    # a test path
    # menus: --seconds 60
    8     press start-button 3    # title screen [0x9]: start
    30    press a-button 3        # main menu [0x6]: A
    48    press a-button 3        # settings, profiles [0xc1]: A
''')
# a stand-in game for the guard: the window manager's shared window of channel 5 shows screen 6 (the main menu), then
# the campaign options (0xda)
GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's guard check; it ends after
       62 s or as soon as its parent (the stand-in harness) is gone */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_window_manager[0x1268];
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
            usleep(100000);
    }
    int main(void)
    {
        pid_t parent = getppid();
        shown.id = 6;
        *(struct screen **)(g_window_manager + 0x19c) = &shown;
        wait_while_parent(parent, 20);
        shown.id = 0xda;
        wait_while_parent(parent, 600);
        return 0;
    }
''')
# a stand-in for port/play/run.py that starts the stand-in game and, as
# port/play/run.py does, stops its run on SIGTERM; with MENUS_TEST_SAVES
# it also makes a save folder on its scratch root's drive u at 0.5 s (as
# the runtime does for a new profile) and deletes it at 3 s. It ends with
# its game, and ends its game and itself when its own parent (the runner)
# is gone or MENUS_TEST_LIMIT seconds (90 by default) have passed, so a test that fails or is stopped leaves
# no stand-in behind;
# it never waits on the game without a time limit
GUARD_PLAY = textwrap.dedent('''\
    import argparse, os, shutil, signal, subprocess, sys, threading, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--every"); ap.add_argument("--png", action="store_true"); ap.add_argument("--out")
    a, _ = ap.parse_known_args()
    parent = os.getppid()
    game = subprocess.Popen([os.environ["MENUS_TEST_GAME"]])
    def end(code, marker=False):
        try:
            os.kill(game.pid, signal.SIGKILL)  # a stopped game ends too
        except OSError:
            pass
        try:
            game.wait(5)
        except Exception:
            pass
        if marker:
            try:
                open(os.environ["MENUS_TEST_GAME"] + ".stopped", "w").close()
            except OSError:
                pass
        os._exit(code)
    def saves():
        try:
            folder = os.path.join(a.out, a.name, "root", "u", "00000001")
            time.sleep(0.5)
            os.makedirs(folder)
            open(os.path.join(folder, "savename.port"), "w").close()
            open(os.path.join(a.out, a.name, "root", "u", "not-a-save"), "w").close()
            time.sleep(2.5)
            shutil.rmtree(folder)
        except OSError:
            pass
    if os.environ.get("MENUS_TEST_SAVES"):
        threading.Thread(target=saves, daemon=True).start()
    signal.signal(signal.SIGTERM, lambda signum, frame: end(1, True))
    deadline = time.time() + float(os.environ.get("MENUS_TEST_LIMIT", "90"))
    while game.poll() is None:
        if os.getppid() != parent or time.time() > deadline:
            end(2)
        time.sleep(0.05)
    os._exit(0)
''')
# the guard check's path: one press while the stand-in shows the main menu
GUARD_SCRIPT = textwrap.dedent('''\
    # a test path for the guard
    1     press start-button 8    # main menu [0x6]: start
''')
# a stand-in for port/play/run.py for the taps: starts the stand-in game and writes the report a run writes, with the
# runtime's steps at the script's lines; it notes its --script and --env for the check, ends its game and ends
TAP_PLAY = textwrap.dedent("""\
    import argparse, json, os, signal, subprocess, sys, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--every"); ap.add_argument("--out"); ap.add_argument("--env", action="append", default=[])
    a, _ = ap.parse_known_args()
    with open(a.script) as f:
        first = f.read()
    game = subprocess.Popen([os.environ["MENUS_TEST_GAME"]])
    time.sleep(1.0)
    lines = first.splitlines()
    pad = []
    for n, line in enumerate(lines, 1):
        words = line.split("#")[0].split()
        prefix = ""
        if len(words) >= 4 and words[1] == "pad":
            prefix = "pad %s: " % words[2]
            words = words[:1] + words[3:]
        if len(words) >= 3 and words[1] in ("press", "tap"):
            what = "%s down" % words[2] if words[1] == "press" else \\
                "%s tap (down for one read of the game)" % words[2]
            pad.append({"line": n, "script second": float(words[0]), "run second": float(words[0]) + 0.1,
                        "what": prefix + what, "note": ""})
            if words[1] == "tap":
                pad.append({"line": n, "script second": float(words[0]) + 0.05, "run second":
                            float(words[0]) + 0.15, "what": prefix + "%s up (read by the game)" % words[2],
                            "note": ""})
        elif len(words) >= 2 and words[1] == "plug" and prefix:
            pad.append({"line": n, "script second": float(words[0]), "run second": float(words[0]) + 0.1,
                        "what": prefix + "plug", "note": ""})
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    rep = {"settings": {}, "frames": [], "summary": {"gamepad": pad, "reached": {"frames": 10,
           "frames_last_changed": 3.0, "seconds": 3.0}, "stop": {"time limit": True}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
    with open(os.environ["MENUS_TEST_OUT"], "w") as f:
        json.dump({"script": a.script, "env": a.env}, f)
    try:
        os.kill(game.pid, signal.SIGKILL)
    except OSError:
        pass
    game.wait()
""")
TAP_SCRIPT = textwrap.dedent("""\
    # a test path for the taps and a second pad
    1     press start-button 3    # main menu [0x6]: start
    2     tap dpad-up             # main menu [0x6]: up
    2.5   pad 2 plug              # [any]: the second pad goes in
    3     tap dpad-down           # main menu [0x6]: down
    4     pad 2 press a-button 3  # main menu [0x6]: the second pad's A
    5     pad 2 tap dpad-up       # main menu [0x6]: the second pad's up
""")
# a stand-in game for the lobby's start: the window manager's shared window
# of channel 5 shows the lobby (0xe); the session manager (g_session_lifecycle_state) holds
# its pre-game state and a live session, whose countdown flag is set after
# 2 s, as the lobby's start entry sets it on the host
LOBBY_GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's lobby start check; it ends
       after 62 s or as soon as its parent (the stand-in harness) is gone */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    static unsigned char session[0x7420];
    char g_window_manager[0x1268];
    unsigned char g_session_lifecycle_state[0x40];
    unsigned char g_player_slots[0xc70 * 4];
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
            usleep(100000);
    }
    int main(void)
    {
        pid_t parent = getppid();
        shown.id = 0xe;
        *(struct screen **)(g_window_manager + 0x19c) = &shown;
        *(long *)(session + 0x741c) = 3;
        *(long *)(session + 0x54) = 2;      /* two machines */
        *(long *)(session + 0x1118) = 2;    /* two players */
        g_session_lifecycle_state[0] = 1;
        *(long *)(g_session_lifecycle_state + 4) = 1;
        *(unsigned char **)(g_session_lifecycle_state + 0x34) = session;
        /* the first two player slots signed in (bit 4), with one handle */
        g_player_slots[0] = 0x10;
        *(long *)(g_player_slots + 0x1f8) = 0x1ec00000;
        *(long *)(g_player_slots + 0x208) = 0;      /* its sign-in profile's controller */
        *(long *)(g_player_slots + 4) = 0;          /* its session user */
        wait_while_parent(parent, 10);
        g_player_slots[0xc70] = 0x10;
        *(long *)(g_player_slots + 0xc70 + 0x1f8) = 0x1ec00000;
        *(long *)(g_player_slots + 0xc70 + 0x208) = 1;
        *(long *)(g_player_slots + 0xc70 + 4) = -1; /* NONE */
        wait_while_parent(parent, 10);
        session[0x49a8] = 1;
        wait_while_parent(parent, 600);
        return 0;
    }
''')
# a stand-in game for the game-start guard check: a lobby whose countdown starts at 1 s (its time globals counting the
# menus' level's ticks), the session manager in its start game state at 1.5 s and in game at 2 s with a new level's tick
# 0, a pause screen in channel 5's window 1 at 2.5 s with a choice dialog (id 0xaf) over it at 3 s, and the campaign
# options (0xda) at 4 s; it ends after 34 s or as soon as its parent is gone
GAME_START_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's game-start check */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; char rest[0x610 - 0x74]; long dialog; };
    static struct screen lobby_screen, pause_screen, dialog_screen, campaign_screen;
    static unsigned char session[0x7420];
    /* the time globals (g_game_time_globals points to them): active, the tick at +8 */
    struct time_globals { unsigned char active; char pad[7]; long tick; };
    static struct time_globals times;
    struct time_globals *g_game_time_globals;
    char g_window_manager[0x1268];
    unsigned char g_session_lifecycle_state[0x40];
    unsigned char g_player_slots[0xc70 * 4];
    /* a lobby's game options screen (its category at +0xc9c, its
       option list at +0xca0), the tag table its rows' settings come from,
       the finish countdown (g_current_game: +0x1128, +0x112c) and the saved game
       cache's built-in files (g_saved_game_storage_cache) */
    struct option_list { long id; long pad; long count; long *refs; };
    struct options_screen { char before[0x70]; long id; char rest[0xc9c - 0x74]; long category;
                            struct option_list *list; };
    static struct options_screen options_screen;
    static struct option_list option_list;
    static long refs[4], settings[2];
    struct tag { long a, b; long *data; long d; };
    static struct tag tags[8];
    struct tag *g_tag_instances;
    struct game_options { char before[0x1128]; unsigned char finish; char pad[3]; long finish_ticks; };
    static struct game_options options;
    struct game_options *g_current_game;
    static unsigned char cache[4 + 3 * 0x1e4];
    unsigned char *g_saved_game_storage_cache;
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
        {
            usleep(100000);
            times.tick += 3;
            if (options.finish && options.finish_ticks > 0)
                options.finish_ticks = options.finish_ticks > 30 ? options.finish_ticks - 30 : 0;
        }
    }
    int main(void)
    {
        pid_t parent = getppid();
        lobby_screen.id = 0xe;
        pause_screen.id = 0xc3;
        dialog_screen.id = 7;
        dialog_screen.dialog = 0xaf;
        campaign_screen.id = 0xda;
        *(struct screen **)(g_window_manager + 0x19c) = &lobby_screen;
        *(long *)(session + 0x741c) = 5;
        *(long *)(session + 0x54) = 1;
        *(long *)(session + 0x1118) = 1;
        times.active = 1;
        times.tick = 1000;  /* the menus' level, running */
        g_game_time_globals = &times;
        g_session_lifecycle_state[0] = 1;
        *(long *)(g_session_lifecycle_state + 4) = 1;
        *(unsigned char **)(g_session_lifecycle_state + 0x34) = session;
        settings[0] = 0x2;
        settings[1] = 0x16;
        tags[5].data = &settings[0];
        tags[6].data = &settings[1];
        refs[1] = 0x10005;
        refs[3] = 0x20006;
        option_list.id = 0x16;
        option_list.count = 2;
        option_list.refs = refs;
        options_screen.id = 0xde;
        options_screen.category = 0x16;
        options_screen.list = &option_list;
        g_tag_instances = tags;
        *(struct options_screen **)(g_window_manager + 0x2bc) = &options_screen;
        *(long *)cache = 3;
        *(long *)(cache + 4 + 0x1e4) = 7;
        *(long *)(cache + 4 + 0x1e4 + 4 + 0x44) = 1;
        *(long *)(cache + 4 + 0x1e4 + 4 + 0x48) = 0xf9b | 0x40;
        *(long *)(cache + 4 + 2 * 0x1e4) = 1;
        *(long *)(cache + 4 + 2 * 0x1e4 + 4 + 0x44) = 2;
        *(long *)(cache + 4 + 2 * 0x1e4 + 4 + 0x48) = 0xf9a | 0x40;
        g_saved_game_storage_cache = cache;
        g_current_game = &options;
        *(long *)(session + 0x4db0 + 0x44) = 2;
        *(long *)g_player_slots = 1 << 4;
        wait_while_parent(parent, 10);
        *(struct options_screen **)(g_window_manager + 0x2bc) = 0;
        *(long *)(session + 0x4db0 + 0x44) = 1;
        *(long *)(session + 0x4db0 + 0x48) = 0xf9b | 0x40;
        session[0x49a8] = 1;
        wait_while_parent(parent, 5);
        *(long *)(g_session_lifecycle_state + 4) = 2;
        wait_while_parent(parent, 5);
        *(long *)(g_session_lifecycle_state + 4) = 3;
        times.tick = 0;     /* the game's level: its tick 0 */
        *(struct screen **)(g_window_manager + 0x19c) = 0;
        wait_while_parent(parent, 5);
        *(struct screen **)(g_window_manager + 0xdc) = &pause_screen;
        *(long *)(g_player_slots + 0x200) = 2;
        wait_while_parent(parent, 5);
        *(struct screen **)(g_window_manager + 0xdc) = &dialog_screen;
        options.finish = 1;
        options.finish_ticks = 210;
        wait_while_parent(parent, 10);
        *(struct screen **)(g_window_manager + 0x19c) = &campaign_screen;
        wait_while_parent(parent, 300);
        return 0;
    }
''')
# a stand-in game with a d-pad press that stays down: its window manager shows the main menu, and
# its input globals count a d-pad up press down one a frame (a frame every
# 0.3 s) while its own clock says the press is down (from 1 s, for the
# hold given), as input_read_gamepads does; it writes the most frames counted
# and the moves the menu would make (controller_button_is_repeating at slow frames)
HELD_GAME_C = textwrap.dedent("""\
    /* a stand-in game for port/menus/test.py: a d-pad press held down */
    #include <stdio.h>
    #include <stdlib.h>
    #include <time.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_window_manager[0x1268];
    unsigned char g_input_globals[0x1b0];
    static struct timespec start;
    static double now(void)
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return (t.tv_sec - start.tv_sec) + (t.tv_nsec - start.tv_nsec) / 1e9;
    }
    int main(void)
    {
        struct timespec frame = {0, 300000000};
        double hold = atof(getenv("MENUS_TEST_HOLD"));
        unsigned char *count = (unsigned char *)g_input_globals + 0x24 + 0x18;
        int most = 0, moves = 0;
        FILE *f;
        shown.id = 6;
        *(struct screen **)(g_window_manager + 0x19c) = &shown;
        clock_gettime(CLOCK_MONOTONIC, &start);
        while (now() < 1.0 + hold + 2.0)
        {
            double t = now();
            *(volatile unsigned char *)count = (t >= 1.0 && t < 1.0 + hold) ? *count + 1 : 0;
            if (*count > most)
                most = *count;
            if (*count == 1 || *count >= 3)
                moves++;
            nanosleep(&frame, NULL);
        }
        f = fopen(getenv("MENUS_TEST_OUT"), "w");
        fprintf(f, "%d %d\\n", most, moves);
        fclose(f);
        return 0;
    }
""")
HELD_SCRIPT = textwrap.dedent("""\
    # a test path with a d-pad press that the game sees held
    0.2   press start-button 0.1  # main menu [0x6]: start (the stand-in counts only the d-pad)
    1     tap dpad-up             # main menu [0x6]: focus up
""")
# a stand-in game that plays a whole path: the title (9), start opens the main menu (6), A the settings (0x13), B goes
# back, and one d-pad tap; it counts each press down for a few of the runner's polls. MENUS_TEST_MODE 'unread' leaves
# the last tap uncounted, 'ends' shows a dialog (8) after it
WHOLE_GAME_C = textwrap.dedent("""\
    /* a stand-in game for port/menus/test.py's whole path check: each screen
       has a list, its widgets and record pool at the console's places */
    #include <stdlib.h>
    #include <string.h>
    #include <unistd.h>
    struct widget { long v, type, flags, value0c; struct widget *parent, *child, *next, *previous;
                    char rest[0x70 - 0x20]; long at70; };
    static struct widget shown, list, items[5];
    static struct { char name[0x20]; long maximum, size; char gap[0x10]; long high; char gap2[8]; void *data;
                    unsigned long *bitmap; } pool;
    static short data[8][2];
    static unsigned long bitmap[1];
    char g_window_manager[0x1268];
    volatile unsigned char g_input_globals[0x1b0];
    /* the screen with a list of ROWS rows and the focus on row AT; the pool's
       first entry is not in use */
    static void menu(int screen, int rows, int at)
    {
        int i;
        for (i = 0; i < 8; i++)
            data[i][0] = (short)(0x7f00 + i);
        pool.maximum = 8;
        pool.size = sizeof(data[0]);
        pool.high = rows + 1;
        pool.data = data;
        pool.bitmap = bitmap;
        bitmap[0] = ((1ul << rows) - 1) << 1;
        shown.child = &list;
        list.type = 1;
        list.parent = &shown;
        list.child = items;
        list.at70 = (long)&pool;
        for (i = 0; i < 5; i++) {
            items[i].type = 2;
            items[i].parent = &list;
            items[i].next = i < 4 ? &items[i + 1] : 0;
            items[i].at70 = i < rows ? (data[i + 1][0] << 16) | (i + 1) : -1;
        }
        *(struct widget **)(g_window_manager + 0x19c + 0x2c) = &items[at - 1];
        shown.at70 = screen;
        *(struct widget **)(g_window_manager + 0x19c) = &shown;
    }
    static void press(int place, int screen, int rows, int at)
    {
        usleep(350000);
        g_input_globals[place] = 1;
        usleep(150000);
        g_input_globals[place] = 0;
        menu(screen, rows, at);
    }
    int main(void)
    {
        const char *mode = getenv("MENUS_TEST_MODE");
        char go;
        menu(9, 1, 1);
        if (read(0, &go, 1) != 1) /* the runner has found its game (WHOLE_PLAY) */
            return 1;
        usleep(500000);
        press(START, 6, 5, 1);
        press(A, 0x13, 3, 1);
        press(B, 6, strcmp(mode, "rows") ? 5 : 4, strcmp(mode, "row") ? 1 : 2);
        press(strcmp(mode, "unread") ? UP : 0, strcmp(mode, "ends") ? 6 : 8, 5, 5);
        usleep(600000);
        return 0;
    }
""")
# a stand-in for port/play/run.py that plays WHOLE_GAME_C, whose presses begin
# once the runner has its memory open or 30 s have passed,
# and writes the report a run writes, but what its name (the path's) asks for: 'missed'
# leaves the last press out, 'fault' reports a signal, 'black' reports a black picture
# after the last press, 'silent' ends before its game starts and leaves
# nothing at all, 'broken' leaves the first 200 characters of the report
WHOLE_PLAY = textwrap.dedent("""\
    import argparse, json, os, subprocess, sys, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--name"); ap.add_argument("--tag"); ap.add_argument("--out"); ap.add_argument("--script")
    a, _ = ap.parse_known_args()
    mode = a.name[len("menus-"):]
    image = os.path.join(os.environ["MENUS_TEST_PORT"], a.tag, "image-run.elf")
    if mode == "silent":
        sys.exit(1)
    def opened(folder, target):
        for n in os.listdir(folder):
            try:
                if os.readlink(os.path.join(folder, n)) == target:
                    return True
            except OSError:
                pass
        return False
    began = time.time()
    game = subprocess.Popen([image], env=dict(os.environ, MENUS_TEST_MODE=mode), stdin=subprocess.PIPE)
    while time.time() - began < 30 and not opened("/proc/%d/fd" % os.getppid(), "/proc/%d/mem" % game.pid):
        time.sleep(0.02)
    late = time.time() - began - 5.0    # the script's own times are for a game found in 5 s
    game.stdin.write(b"g")
    game.stdin.flush()
    game.wait(timeout=30)
    presses = ((3, 5.8, "start-button down"), (4, 6.3, "a-button down"), (5, 6.8, "b-button down"),
               (6, 7.3, "dpad-up tap (down for one read of the game)"))
    pad = [{"line": line, "script second": at, "run second": at + late, "what": what, "note": ""}
           for line, at, what in presses]
    if mode == "missed":
        pad.pop()
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    stop = {"signal": 11, "at": {"text": "somewhere"}, "what": "a fault"} if mode == "fault" else {"time limit": True}
    # a kept picture of 100 pixels after each press, the last one black only in 'black' mode
    frames = [{"number": i + 1, "second": 5.9 + late + i * 0.5, "lit": 0 if mode == "black" and i == 3 else 99,
               "pixels": 100, "colours": 9, "crc": "0"} for i in range(4)]
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "stop": stop, "reached": {
           "frames": 10, "frames_last_changed": 8.0 + late, "seconds": 8.1 + late}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        f.write(json.dumps(rep)[:200 if mode == "broken" else None])
""")
WHOLE_SCRIPT = textwrap.dedent("""\
    # a test path back to the main menu
    # menus: --seconds 9 --tag %s
    5.8   press start-button 0.1  # title screen [0x9]: start
    6.3   press a-button 0.1      # main menu [0x6 1/5]: A
    6.8   press b-button 0.1      # settings [0x13 ?/3]: B
    7.3   tap dpad-up             # main menu [0x6 1/5]: the menu still answers
""")


def build_game(d, text, tags=("menus",), defines=()):
    """TEXT built as each tag's run image under D/port; the first image."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    src = written(os.path.join(d, "game.c"), text)
    images = [os.path.join(d, "port", tag, "image-run.elf") for tag in tags]
    for image in images:
        os.makedirs(os.path.dirname(image))
    p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", images[0], src] + ["-D%s=%d" % x for x in defines],
                       capture_output=True, text=True)
    if p.returncode:
        not_built(clang, p)
    for image in images[1:]:
        shutil.copy(images[0], image)
    return images[0]


# a stand-in game that follows its script file as the runtime does (the times in seconds, "+0" lines added while it
# runs, a tap down until one read) and stands still for 2.5 seconds after the title's start and for a second after
# each other press: a press that begins and ends while it stands still is never read
READY_GAME_C = WHOLE_GAME_C.split("static void press(")[0] + textwrap.dedent("""\
    #include <stdio.h>
    #include <time.h>
    char port_graphics[0x10000];        /* the graphics device's record, with its count of frames */
    static struct { double at, until; int place, tap, line; const char *name; } presses[64];
    static double now(void)
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return t.tv_sec + t.tv_nsec / 1e9;
    }
    int main(void)
    {
        static const struct { const char *name; int place; } buttons[] = {
            {"start-button", START}, {"a-button", A}, {"b-button", B}, {"dpad-up", UP}};
        FILE *script = fopen(getenv("MENUS_TEST_SCRIPT"), "r"), *log = fopen(getenv("MENUS_TEST_LOG"), "w");
        double start = now(), still = 0;
        int n = 0, line = 0, screen = 9, row = 1, i, j;
        char text[256], button[32], action[32];
        menu(9, 1, 1);
        for (;;) {
            double at, hold;
            clearerr(script);
            while (fgets(text, sizeof(text), script)) {
                line++;
                hold = 0.5;
                if (text[0] == '#' || sscanf(text, "%lf %31s %31s %lf", &at, action, button, &hold) < 3)
                    continue;
                for (i = 0; i < 4; i++)
                    if (!strcmp(button, buttons[i].name)) {
                        presses[n].at = text[0] == '+' ? now() - start : at;
                        presses[n].until = presses[n].at + hold;
                        presses[n].place = buttons[i].place;
                        presses[n].name = buttons[i].name;
                        presses[n].line = line;
                        presses[n++].tap = !strcmp(action, "tap");
                    }
            }
            usleep(10000);
            if (now() < still)
                continue;
            for (j = 0; j < n; j++) {
                double t = now() - start;
                if (!presses[j].place || t < presses[j].at)
                    continue;
                if (presses[j].tap || t < presses[j].until) {
                    fprintf(log, "%d %.2f %s\\n", presses[j].line, t, presses[j].name);
                    fflush(log);
                    g_input_globals[presses[j].place] = 1;
                    usleep(150000);
                    g_input_globals[presses[j].place] = 0;
                    usleep(50000);
                    still = now() + (screen == 9 ? 2.5 : 1.0);
                    if (screen == 9 && presses[j].place == START)
                        screen = 6, row = 1;
                    else if (screen == 6 && presses[j].place == UP)
                        row = row == 1 ? 5 : row - 1;
                    else if (screen == 6 && presses[j].place == A)
                        screen = 0x13;
                    else if (screen == 0x13 && presses[j].place == B)
                        screen = 6;
                }
                presses[j].place = 0;
                break;
            }
            /* the new screen shows when the game goes on */
            while (now() < still)
                usleep(10000);
            menu(screen, screen == 6 ? 5 : screen == 9 ? 1 : 3, screen == 6 ? row : 1);
        }
    }
""")
# a stand-in for port/play/run.py and link.py that starts READY_GAME_C on the script it is given and reports what the
# game read, and how the run ended
READY_PLAY = textwrap.dedent("""\
    import argparse, json, os, signal, subprocess, sys
    ap = argparse.ArgumentParser()
    for o in ("--name", "--tag", "--out", "--script", "--seconds"):
        ap.add_argument(o)
    a, _ = ap.parse_known_args()
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    log = os.path.join(d, "log")
    env = dict(os.environ, MENUS_TEST_SCRIPT=a.script, MENUS_TEST_LOG=log)
    p = subprocess.Popen([os.path.join(os.environ["MENUS_TEST_PORT"], a.tag, "image-run.elf")], env=env)
    try:
        status = p.wait(min(float(a.seconds), 40))
    except subprocess.TimeoutExpired:
        status = None
        p.kill()
    pad = []
    for row in open(log):
        line, at, button = row.split()
        pad.append({"line": int(line), "run second": float(at), "what": button + " tap", "note": ""})
    last = pad[-1]["run second"] if pad else 0.0
    stop = {"time limit": True} if status is None else {"ended": {
        "kind": "interrupt" if status == -signal.SIGTERM else "signal", "words": "status %s" % status}}
    # (a picture right before each press and one right after it)
    seconds = [q["run second"] + off for q in pad for off in (-0.1, 0.1)]
    frames = [{"number": i + 1, "second": at, "lit": 99, "pixels": 100, "colours": 9, "crc": "0"}
              for i, at in enumerate(seconds)]
    os.makedirs(os.path.join(d, "frames"), exist_ok=True)
    for frame in frames:
        with open(os.path.join(d, "frames", "frame-%06d.bmp" % frame["number"]), "w") as f:
            f.write(str(frame["number"]))
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "stop": stop,
           "reached": {"frames": 10, "frames_last_changed": last, "seconds": last + 3.0}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
""")
READY_SCRIPT = textwrap.dedent("""\
    # a test path to the settings and back
    # menus: --seconds 14
    2     press start-button 0.5  # title screen [0x9]: start
    3     tap dpad-up             # main menu [0x6 1/5]: up to the last entry
    3.5   press a-button 0.3      # main menu [0x6 5/5]: A on the settings
    4     press b-button 0.3      # settings [0x13 1/3]: B goes back
    4.5   tap dpad-up             # main menu [0x6 5/5]: the menu still answers
""")
# a stand-in for the graphics device's frame file: frame k's picture (64 x 48, 32 bits a pixel, k * 100
# pixels lit) is renamed into place and then its note, as port/graphics does, every 0.04 s
FRAME_WRITER = textwrap.dedent('''\
    import os, struct, sys, time
    path, count = sys.argv[1], int(sys.argv[2])
    w, h = 64, 48
    def put(name, data):
        with open(name + ".tmp", "wb") as f:
            f.write(data)
        os.rename(name + ".tmp", name)
    for k in range(1, count + 1):
        px = bytearray(w * h * 4)
        for i in range(min(k * 100, w * h - 1)):
            px[i * 4 + (k % 3)] = 7
        px[(w * h - 1) * 4 + 3] = 255  # the fourth byte alone: still black
        head = b"BM" + struct.pack("<IHHI", 54 + len(px), 0, 0, 54) + \\
            struct.pack("<iiiHHIIiiII", 40, w, h, 1, 32, 0, len(px), 0, 0, 0, 0)
        put(path, head + bytes(px))
        put(path + ".txt", b"backend\\tstand-in\\nframe\\t%d\\n" % k)
        time.sleep(0.04)
''')
# READY_GAME_C as the Windows program is seen from outside: it takes its script from the port's setting, spelled for
# Wine's Z: drive, maps the image it is given at a place of its own (the harness finds the process by it), says what the
# start-up and the runtime say, and ends through its own handler at an interrupt
WINDOWS_GAME_C = READY_GAME_C.replace("int main(void)", "static int play(void)").replace(
    'fopen(getenv("MENUS_TEST_SCRIPT"), "r")', 'fopen(getenv("HALO2_PORT_GAMEPAD_SCRIPT") + 2, "r")').replace(
    '*log = fopen(getenv("MENUS_TEST_LOG"), "w")', '*log = stderr').replace(
    'fprintf(log, "%d %.2f %s\\n", presses[j].line, t, presses[j].name);',
    'fprintf(log, "port runtime: gamepad script: %.2f s (line %d): %s tap (down for one read of the game)\\n", t, '
    'presses[j].line, presses[j].name);') + textwrap.dedent("""\
    #include <fcntl.h>
    #include <signal.h>
    #include <sys/mman.h>
    static void interrupted(int signal)
    {
        static const char said[] = "port windows: Ctrl+C; the program ends through exit\\n";
        write(2, said, sizeof(said) - 1);
        _exit(58);
    }
    int main(int argc, char **argv)
    {
        int image = open(argv[1], O_RDONLY);
        if (argc < 2 || strncmp(getenv("HALO2_PORT_GAMEPAD_SCRIPT"), "Z:/", 3) || getenv("DISPLAY")
            || mmap((void *)WHERE, 4096, PROT_READ, MAP_PRIVATE | MAP_FIXED, image, 0) != (void *)WHERE)
            return 9;
        signal(SIGINT, interrupted);
        usleep(700000);
        fprintf(stderr, "port windows: start-up done; calling main\\n");
        return play();
    }
""")
WINDOWS_GAME_AT = 0x1000000
# a stand-in for the wine command: a prefix made, a version, and the image "run" by starting the stand-in game on it
WINE_SH = textwrap.dedent("""\
    #!/bin/sh
    case "$1" in
    --version) echo wine-0.0; exit 0;;
    cmd) mkdir -p "$WINEPREFIX/drive_c"; : > "$WINEPREFIX/system.reg"; exit 0;;
    esac
    exec "$MENUS_TEST_GAME" "$1"
""")
