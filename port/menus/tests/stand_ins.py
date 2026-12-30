"""Supply the checks with small programs that take the place of the game, its run harnesses and Wine.
The scripts that these programs play are here too.
Start with GAME_C, GUARD_PLAY and GUARD_SCRIPT for a game, the program that starts it and a script.
build_game compiles a C source string into the run image for each requested tag.
CLOCK_C lets the runner's watch advance the games' clocks.

FRAME_WRITER supplies pictures and their notes. WINDOWS_GAME_C and WINE_SH let checks run the Windows path.
"""
import os
import shutil
import textwrap

from runner.gamepads import INPUT_STATES, READ_BUTTONS
from tests.common import Skip, compile_stand_in, raise_build_failure

# The options that STAND_IN, GUARD_PLAY and TAP_PLAY take, so that these name them in the same order in help and errors.
HARNESS_ARGUMENTS = textwrap.dedent('''\
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("--script")
    ap.add_argument("--name")
    ap.add_argument("--tag")
    ap.add_argument("--seconds")
    ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--every")
''')
PICTURE_ARGUMENTS = HARNESS_ARGUMENTS + 'ap.add_argument("--png", action="store_true")\n'
OUTPUT_ARGUMENT = 'ap.add_argument("--out")\n'

# a stand-in for port/play/run.py: writes the report and the frame folder a run writes, for one script, under --out; it
# starts no game
STAND_IN = PICTURE_ARGUMENTS + OUTPUT_ARGUMENT + textwrap.dedent('''\
    import json, os, sys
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
    frames = [{"number": 150, "second": 30.5, "lit": 900, "pixels": 1000, "colors": 12, "crc": "0badf00d",
               "size": "40 x 25"},
              {"number": 170, "second": 55.0, "lit": 800, "pixels": 1000, "colors": 9, "crc": "12345678",
               "size": "40 x 25"}]
    reached = {"frames": 200, "frames_last_changed": 59.0, "seconds": 60.0}
    stop = {"signal": 11, "at": {"text": "signin_screen_join_pressed+0x10 (src/menus_and_screens/signin_screen.cpp)"},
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
# the clock of every stand-in game that has a course of its own. The runner's watch moves it on by what a look takes.
# It waits up to 120 real seconds for the game to request a later time (watch_clock.py).
CLOCK_C = textwrap.dedent('''\
    #include <signal.h>
    #include <stdlib.h>
    #include <unistd.h>
    volatile struct { int now, waits_for; } g_watch_clock;     /* in milliseconds */
    static int passed;                                         /* the game's own time so far */
    /* lets so many milliseconds pass; the game ends as soon as its parent (the stand-in harness) is gone */
    static void pass(int milliseconds)
    {
        static pid_t parent;
        if (!parent)
            parent = getppid();
        passed += milliseconds;
        g_watch_clock.waits_for = passed;
        while (g_watch_clock.now < passed) {
            if (getppid() != parent)
                _exit(3);
            usleep(300);
        }
    }
''')
# Channel 5's shared window holds the current screen pointer (runner/screens.py).
WINDOW_MANAGER_C = textwrap.dedent('''\
    enum { SHARED_WINDOW = 0x19c, WINDOW_FOCUS = 0x2c, SCREEN_ID = 0x70 };
    char g_window_manager[0x1268];
''')
SIMPLE_SCREEN_C = WINDOW_MANAGER_C + textwrap.dedent('''\
    struct screen { char before[SCREEN_ID]; long id; };
    static struct screen shown;
    static void show_screen(long id)
    {
        shown.id = id;
        *(struct screen **)(g_window_manager + SHARED_WINDOW) = &shown;
    }
''')
GAME_C = CLOCK_C + SIMPLE_SCREEN_C + textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's guard check: the main menu, and from 2 s on a screen of the campaign's */
    int main(void)
    {
        show_screen(6);
        pass(2000);
        shown.id = 0xda;
        pass(60000);
        return 0;
    }
''')
# a stand-in for port/play/run.py that starts the stand-in game and, as
# port/play/run.py does, stops its run on SIGTERM; with MENUS_TEST_SAVES
# it also makes its scratch root's drive u, with a file on it that is no
# save, and names it to the game. It ends with its game, and ends its game and itself when its own parent (the runner)
# is gone or 90 seconds have passed, so a test that fails or is stopped leaves no stand-in behind;
# it never waits on the game without a time limit. On SIGTERM it leaves a file with the name of the game's image and
# .stopped added, by which a check sees that the run was stopped
GUARD_PLAY = PICTURE_ARGUMENTS + OUTPUT_ARGUMENT + textwrap.dedent('''\
    import os, signal, subprocess, time
    a, _ = ap.parse_known_args()
    parent = os.getppid()
    if os.environ.get("MENUS_TEST_SAVES"):
        os.environ["MENUS_TEST_SAVES"] = drive = os.path.join(a.out, a.name, "root", "u")
        os.makedirs(drive)
        open(os.path.join(drive, "not-a-save"), "w").close()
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
    signal.signal(signal.SIGTERM, lambda signum, frame: end(1, True))
    deadline = time.time() + 90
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
TAP_PLAY = HARNESS_ARGUMENTS + OUTPUT_ARGUMENT + textwrap.dedent("""\
    import json, os, signal, subprocess, time
    ap.add_argument("--env", action="append", default=[])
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
# The two lobby games put the session and local players where runner/session.py and runner/facts.py read them.
SESSION_C = textwrap.dedent('''\
    enum { MANAGER_INITIALIZED = 0, MANAGER_STATE = 4, MANAGER_SESSION = 0x34 };
    enum { PRE_GAME = 1, START_GAME = 2, IN_GAME = 3 };
    enum { SESSION_MEMBERS = 0x54, SESSION_PLAYERS = 0x1118, SESSION_COUNTDOWN = 0x49a8,
           SESSION_VARIANT = 0x4db0, SESSION_STATE = 0x741c };
    enum { SESSION_ESTABLISHED = 3, SESSION_HOSTING = 5 };
    enum { SLOT_SIZE = 0xc70, SLOT_FLAGS = 0, SLOT_SIGNED_IN = 1 << 4, SLOT_SESSION_USER = 4,
           SLOT_PROFILE = 0x1f8, SLOT_HANDICAP = 0x200, SLOT_OWNER = 0x208 };
    static unsigned char session[0x7420];
    unsigned char g_session_lifecycle_state[0x40];
    unsigned char g_player_slots[SLOT_SIZE * 4];

    static void open_session(long state, long machines, long players)
    {
        *(long *)(session + SESSION_STATE) = state;
        *(long *)(session + SESSION_MEMBERS) = machines;
        *(long *)(session + SESSION_PLAYERS) = players;
        g_session_lifecycle_state[MANAGER_INITIALIZED] = 1;
        *(long *)(g_session_lifecycle_state + MANAGER_STATE) = PRE_GAME;
        *(unsigned char **)(g_session_lifecycle_state + MANAGER_SESSION) = session;
    }
''')
# Two controllers sign in with the same profile a second apart. The lobby starts its countdown at two seconds.
LOBBY_GAME_C = CLOCK_C + SIMPLE_SCREEN_C + SESSION_C + textwrap.dedent('''\
    static void sign_in(int controller, long user)
    {
        unsigned char *slot = g_player_slots + controller * SLOT_SIZE;
        slot[SLOT_FLAGS] = SLOT_SIGNED_IN;
        *(long *)(slot + SLOT_PROFILE) = 0x1ec00000;
        *(long *)(slot + SLOT_OWNER) = controller;
        *(long *)(slot + SLOT_SESSION_USER) = user;
    }
    int main(void)
    {
        show_screen(0xe);
        open_session(SESSION_ESTABLISHED, 2, 2);
        sign_in(0, 0);
        pass(1000);
        sign_in(1, -1);  /* no session user yet */
        pass(1000);
        session[SESSION_COUNTDOWN] = 1;
        pass(60000);
        return 0;
    }
''')
# a stand-in game for the game-start guard check: a lobby whose countdown starts at 1 s (its time globals counting the
# menus' level's ticks), the session manager in its start game state at 1.5 s and in game at 2 s with a new level's tick
# 0, a pause screen in channel 5's window 1 at 2.5 s with a choice dialog (id 0xaf) over it at 3 s, and the campaign
# options (0xda) at 4 s; it ends after 34 s or as soon as its parent is gone. It also has what the runner reads of
# teams and options: two built-in variants, the lobby's options screen (0xde) and a Slayer variant until 1 s, a CTF
# variant from then on, the first player's handicap from 2.5 s and a finish countdown from 3 s
GAME_START_C = CLOCK_C + WINDOW_MANAGER_C + SESSION_C + textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's game-start check */
    enum { PLAYER_WINDOW = 0xdc, OPTIONS_WINDOW = 0x2bc, DIALOG_ID = 0x610 };
    struct screen { char before[SCREEN_ID]; long id; char rest[DIALOG_ID - SCREEN_ID - sizeof(long)]; long dialog; };
    static struct screen lobby_screen, pause_screen, dialog_screen, campaign_screen;
    /* the time globals (g_game_time_globals points to them): active, the tick at +8 */
    struct time_globals { unsigned char active; char pad[7]; long tick; };
    static struct time_globals times;
    struct time_globals *g_game_time_globals;
    /* The lobby's options screen lists settings by reference to the tag table.
       Each reference takes two words. The low 16 bits of the second word select the tag.
       Here refs[1] selects tag 5 and refs[3] selects tag 6. */
    struct option_list { long id; long pad; long count; long *refs; };
    enum { OPTION_CATEGORY = 0xc9c };
    struct options_screen { char before[SCREEN_ID]; long id; char rest[OPTION_CATEGORY - SCREEN_ID - sizeof(long)];
                            long category;
                            struct option_list *list; };
    static struct options_screen options_screen;
    static struct option_list option_list;
    static long refs[4], settings[2];
    struct tag { long a, b; long *data; long d; };
    static struct tag tags[8];
    struct tag *g_tag_instances;
    enum { FINISH_FLAG = 0x1128, FINISH_TICKS = 0x112c };
    struct game_options { char before[FINISH_FLAG]; unsigned char finish;
                          char pad[FINISH_TICKS - FINISH_FLAG - 1]; long finish_ticks; };
    static struct game_options options;
    struct game_options *g_current_game;
    enum { BUILTIN_COUNT = 0, BUILTIN_FILES = 4, BUILTIN_SIZE = 0x1e4, BUILTIN_DATA = 4, FILE_COUNT = 3 };
    enum { VARIANT_ENGINE = 0x44, VARIANT_FLAGS = 0x48 };
    enum { COMMON_FLAGS = 0xf9a, TEAMS = 1 << 0, TEAM_CHANGES = 1 << 6 };
    enum { CTF = 1, SLAYER = 2 };
    static unsigned char cache[BUILTIN_FILES + FILE_COUNT * BUILTIN_SIZE];
    unsigned char *g_saved_game_storage_cache;

    /* Each file starts with its type, followed by the variant. */
    static void set_builtin(int index, long type, long engine, long flags)
    {
        unsigned char *file = cache + BUILTIN_FILES + index * BUILTIN_SIZE;
        unsigned char *variant = file + BUILTIN_DATA;
        *(long *)file = type;
        *(long *)(variant + VARIANT_ENGINE) = engine;
        *(long *)(variant + VARIANT_FLAGS) = flags;
    }

    static void play(int milliseconds)
    {
        for (; milliseconds > 0; milliseconds -= 100)
        {
            pass(100);
            times.tick += 3;
            /* Run the finish countdown ten times as fast so it expires before the campaign screen opens. */
            if (options.finish && options.finish_ticks > 0)
                options.finish_ticks = options.finish_ticks > 30 ? options.finish_ticks - 30 : 0;
        }
    }
    int main(void)
    {
        lobby_screen.id = 0xe;
        pause_screen.id = 0xc3;
        dialog_screen.id = 7;
        dialog_screen.dialog = 0xaf;
        campaign_screen.id = 0xda;
        *(struct screen **)(g_window_manager + SHARED_WINDOW) = &lobby_screen;
        open_session(SESSION_HOSTING, 1, 1);
        times.active = 1;
        times.tick = 1000;  /* the menus' level, running */
        g_game_time_globals = &times;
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
        *(struct options_screen **)(g_window_manager + OPTIONS_WINDOW) = &options_screen;
        /* Leave file zero empty so the reader has to skip it. */
        *(long *)(cache + BUILTIN_COUNT) = FILE_COUNT;
        set_builtin(1, 7, CTF, COMMON_FLAGS | TEAMS | TEAM_CHANGES);
        set_builtin(2, 1, SLAYER, COMMON_FLAGS | TEAM_CHANGES);
        g_saved_game_storage_cache = cache;
        g_current_game = &options;
        *(long *)(session + SESSION_VARIANT + VARIANT_ENGINE) = SLAYER;
        *(long *)(g_player_slots + SLOT_FLAGS) = SLOT_SIGNED_IN;
        play(1000);
        *(struct options_screen **)(g_window_manager + OPTIONS_WINDOW) = 0;
        *(long *)(session + SESSION_VARIANT + VARIANT_ENGINE) = CTF;
        *(long *)(session + SESSION_VARIANT + VARIANT_FLAGS) = COMMON_FLAGS | TEAMS | TEAM_CHANGES;
        session[SESSION_COUNTDOWN] = 1;
        play(500);
        *(long *)(g_session_lifecycle_state + MANAGER_STATE) = START_GAME;
        play(500);
        *(long *)(g_session_lifecycle_state + MANAGER_STATE) = IN_GAME;
        times.tick = 0;     /* the game's level: its tick 0 */
        *(struct screen **)(g_window_manager + SHARED_WINDOW) = 0;
        play(500);
        *(struct screen **)(g_window_manager + PLAYER_WINDOW) = &pause_screen;
        *(long *)(g_player_slots + SLOT_HANDICAP) = 2;
        play(500);
        *(struct screen **)(g_window_manager + PLAYER_WINDOW) = &dialog_screen;
        options.finish = 1;
        options.finish_ticks = 210;
        play(1000);
        *(struct screen **)(g_window_manager + SHARED_WINDOW) = &campaign_screen;
        play(30000);
        return 0;
    }
''')
# This game shows the main menu and counts how many frames the up button stays down on the d-pad.
# The hold starts at 1 s and lasts the number of seconds in MENUS_TEST_HOLD. The game samples the button
# every 0.3 s, so the first sample during the hold is at 1.2 s. Its frame count wraps to zero after 255.
# input_read_gamepads caps the count at 255. The stand-in writes the highest count and counts a move
# on the first frame and every frame from the third on until the count wraps or the hold ends.
# If MENUS_TEST_SAVES names a folder, the game creates a directory with an empty savename.port there at 0.6 s.
# The runner counts it as a save. If the hold lasts more than 1 s, the game removes the file and directory at 3 s.
HELD_GAME_C = CLOCK_C + SIMPLE_SCREEN_C + textwrap.dedent("""\
    /* a stand-in game for port/menus/test.py: a d-pad press held down */
    #include <stdio.h>
    #include <sys/stat.h>
    enum { INPUT_STATES = 0x24, BUTTON_FRAMES = 0x18 };
    unsigned char g_input_globals[0x1b0];
    static void save(const char *drive, int comes)
    {
        char folder[4096], name[4200];
        snprintf(folder, sizeof(folder), "%s/00000001", drive);
        snprintf(name, sizeof(name), "%s/savename.port", folder);
        if (comes) {
            mkdir(folder, 0777);
            fclose(fopen(name, "w"));
        } else {
            unlink(name);
            rmdir(folder);
        }
    }
    int main(void)
    {
        const char *drive = getenv("MENUS_TEST_SAVES");
        int hold = 1000 * atoi(getenv("MENUS_TEST_HOLD"));
        volatile unsigned char *count = g_input_globals + INPUT_STATES + BUTTON_FRAMES;
        int most = 0, moves = 0;
        FILE *f;
        show_screen(6);
        while (passed < 1000 + hold + 2000)
        {
            *count = passed >= 1000 && passed < 1000 + hold ? *count + 1 : 0;
            if (*count > most)
                most = *count;
            if (*count == 1 || *count >= 3)
                moves++;
            if (drive && (passed == 600 || passed == 3000))
                save(drive, passed == 600);
            pass(300);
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
# The scripted games give each screen a list of rows and a focused item that the runner can read.
# Their START, A, B and UP are not defined here. The check gives BUTTON_DEFINES to build_game for them.
# Each is the place of that button's count in g_input_globals.
BUTTON_DEFINES = [(name, INPUT_STATES + READ_BUTTONS[button]) for name, button in (
    ("START", "start-button"), ("A", "a-button"), ("B", "b-button"), ("UP", "dpad-up"))]
MENU_C = CLOCK_C + WINDOW_MANAGER_C + textwrap.dedent("""\
    #include <string.h>
    enum { LIST_OF_WIDGETS = 1, WIDGET_ITEM = 2 };
    struct widget {
        long v, type, flags, value0c;
        struct widget *parent, *child, *next, *previous;
        char rest[SCREEN_ID - 0x20];
        union {
            struct record_pool *pool;
            long record_index;
            long screen_id;
        };
    };
    static struct widget shown, list, items[5];
    static struct record_pool {
        char name[0x20];
        long maximum, size;
        char gap[0x10];
        long high;
        char gap2[8];
        void *data;
        unsigned long *bitmap;
    } pool;
    static short data[8][2];
    static unsigned long bitmap[1];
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
        list.type = LIST_OF_WIDGETS;
        list.parent = &shown;
        list.child = items;
        list.pool = &pool;
        for (i = 0; i < 5; i++) {
            items[i].type = WIDGET_ITEM;
            items[i].parent = &list;
            items[i].next = i < 4 ? &items[i + 1] : 0;
            items[i].record_index = i < rows ? (data[i + 1][0] << 16) | (i + 1) : -1;
        }
        *(struct widget **)(g_window_manager + SHARED_WINDOW + WINDOW_FOCUS) = &items[at - 1];
        shown.screen_id = screen;
        *(struct widget **)(g_window_manager + SHARED_WINDOW) = &shown;
    }
""")
# a stand-in game that plays a whole path: the title (9), start opens the main menu (6), A the settings (0x13), B goes
# back, and one d-pad tap, at 0.85, 1.35, 1.85 and 2.35 s. MENUS_TEST_MODE 'unread' leaves
# the last tap uncounted, 'ends' shows a dialog (8) after it. After B, 'row' puts the focus on the main menu's
# second row, and 'rows' gives that menu four rows in place of five
WHOLE_GAME_C = MENU_C + textwrap.dedent("""\
    static void press(int place, int screen, int rows, int at)
    {
        pass(350);
        g_input_globals[place] = 1;
        pass(150);
        g_input_globals[place] = 0;
        menu(screen, rows, at);
    }
    int main(void)
    {
        const char *mode = getenv("MENUS_TEST_MODE");
        menu(9, 1, 1);
        pass(500);
        press(START, 6, 5, 1);
        press(A, 0x13, 3, 1);
        press(B, 6, strcmp(mode, "rows") ? 5 : 4, strcmp(mode, "row") ? 1 : 2);
        press(strcmp(mode, "unread") ? UP : 0, strcmp(mode, "ends") ? 6 : 8, 5, 5);
        pass(600);
        return 0;
    }
""")
# a stand-in for port/play/run.py that plays WHOLE_GAME_C and writes the report a run writes, but what its name (the
# path's) asks for: 'missed' leaves the last press out, 'fault' reports a signal, 'black' reports a black picture
# after the last press, 'silent' ends before its game starts and leaves
# nothing at all, 'broken' leaves the first 200 characters of the report
WHOLE_PLAY = textwrap.dedent("""\
    import argparse, json, os, subprocess, sys
    ap = argparse.ArgumentParser()
    ap.add_argument("--name"); ap.add_argument("--tag"); ap.add_argument("--out"); ap.add_argument("--script")
    a, _ = ap.parse_known_args()
    mode = a.name[len("menus-"):]
    image = os.path.join(os.environ["MENUS_TEST_PORT"], a.tag, "image-run.elf")
    if mode == "silent":
        sys.exit(1)
    game = subprocess.Popen([image], env=dict(os.environ, MENUS_TEST_MODE=mode))
    game.wait(timeout=300)              # Limit the wait in case the watch stops advancing the game's clock.
    # the runtime notes a press a little before the game reads it
    presses = ((3, 5.8, 0.8, "start-button down"), (4, 6.3, 1.3, "a-button down"), (5, 6.8, 1.8, "b-button down"),
               (6, 7.3, 2.3, "dpad-up tap (down for one read of the game)"))
    pad = [{"line": line, "script second": at, "run second": came, "what": what, "note": ""}
           for line, at, came, what in presses]
    if mode == "missed":
        pad.pop()
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    stop = {"signal": 11, "at": {"text": "somewhere"}, "what": "a fault"} if mode == "fault" else {"time limit": True}
    # a kept picture of 100 pixels after each press, the last one black only in 'black' mode
    frames = [{"number": i + 1, "second": 0.9 + i * 0.5, "lit": 0 if mode == "black" and i == 3 else 99,
               "pixels": 100, "colors": 9, "crc": "0"} for i in range(4)]
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "stop": stop, "reached": {
           "frames": 10, "frames_last_changed": 3.0, "seconds": 3.1}}}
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
    """Compile the C source in TEXT and return the path to the first tag's executable under D/port.
    Copy that executable into each remaining tag's directory.
    DEFINES gives (name, integer) pairs for the preprocessor. Raise Skip if clang is missing or cannot build
    a 32-bit program, and AssertionError if only this source does not build."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    images = [os.path.join(d, "port", tag, "image-run.elf") for tag in tags]
    for image in images:
        os.makedirs(os.path.dirname(image))
    p = compile_stand_in(clang, images[0], text, defines, source=os.path.join(d, "game.c"))
    if p.returncode:
        raise_build_failure(clang, p)
    for image in images[1:]:
        shutil.copy(images[0], image)
    return images[0]


# The part that READY_GAME_C and WINDOWS_GAME_C share: a game that follows a script as the runtime does.
# Each of the two adds its own log_press and main. The game reads times in seconds and accepts "+0" lines
# added while it runs. It pauses for 2.5 seconds after any press on the title screen and for one second
# after a press on any other screen. It misses a timed hold that begins and ends during a pause.
# A tap waits until the game reads it once.
# Before reading more input, the game checks whether MENUS_TEST_SECONDS has elapsed and ends if so.
# Otherwise it kills itself if MENUS_TEST_DIES has elapsed. Neither check runs during a pause.
# If MENUS_TEST_PICTURES names a file, the game draws into it by its own clock. This keeps a picture
# ready when the watch looks, however busy the PC is.
FOLLOW_SCRIPT_C = MENU_C + textwrap.dedent("""\
    #include <stdio.h>
    char port_graphics[0x10000];        /* the graphics device's record. Its frame count stays at zero. */
    /* renames a file with these bytes into place, as port/graphics does with a picture and its note */
    static void put(const char *name, const void *data, int size)
    {
        char coming[1024];
        FILE *file;
        snprintf(coming, sizeof(coming), "%s.tmp", name);
        file = fopen(coming, "wb");
        fwrite(data, 1, size, file);
        fclose(file);
        rename(coming, name);
    }
    /* Draw the next 64 x 48 picture with every pixel lit if it is due.
       Picture N is due at N times 40 ms on the game's clock. Each call draws at most one picture. */
    static void draw(void)
    {
        enum { WIDE = 64, HIGH = 48, HEAD = 54, BYTES = HEAD + WIDE * HIGH * 4 };
        static unsigned char picture[BYTES];
        static int drawn;
        const char *file = getenv("MENUS_TEST_PICTURES");
        char note[1024], words[64];
        if (!file || passed < 40 * (drawn + 1))
            return;
        drawn++;
        memset(picture, 0, HEAD);
        memset(picture + HEAD, 7, BYTES - HEAD);
        memcpy(picture, "BM", 2);
        picture[10] = HEAD, picture[14] = 40, picture[18] = WIDE, picture[22] = HIGH, picture[26] = 1, picture[28] = 32;
        put(file, picture, BYTES);
        snprintf(note, sizeof(note), "%s.txt", file);
        put(note, words, snprintf(words, sizeof(words), "backend\\tstand-in\\nframe\\t%d\\n", drawn));
    }
    static struct { double at, until; int place, tap, line; const char *name; } presses[64];
    static double now(void) { return passed / 1000.0; }
    static int comes(const char *setting) { return getenv(setting) && now() >= atof(getenv(setting)); }
    /* Each harness reads its own log format from the same sequence of presses. */
    static void log_press(FILE *log, int line, double second, const char *button);
    static int play(FILE *script, FILE *log)
    {
        static const struct { const char *name; int place; } buttons[] = {
            {"start-button", START}, {"a-button", A}, {"b-button", B}, {"dpad-up", UP}};
        double still = 0;
        int n = 0, line = 0, screen = 9, row = 1, i, j;
        char text[256], button[32], action[32];
        menu(9, 1, 1);
        while (!comes("MENUS_TEST_SECONDS")) {
            double at, hold;
            if (comes("MENUS_TEST_DIES"))
                raise(SIGKILL);
            clearerr(script);
            while (fgets(text, sizeof(text), script)) {
                line++;
                hold = 0.5;
                if (text[0] == '#' || sscanf(text, "%lf %31s %31s %lf", &at, action, button, &hold) < 3)
                    continue;
                for (i = 0; i < 4; i++)
                    if (!strcmp(button, buttons[i].name)) {
                        presses[n].at = text[0] == '+' ? now() : at;
                        presses[n].until = presses[n].at + hold;
                        presses[n].place = buttons[i].place;
                        presses[n].name = buttons[i].name;
                        presses[n].line = line;
                        presses[n++].tap = !strcmp(action, "tap");
                    }
            }
            pass(10);
            draw();
            for (j = 0; j < n; j++) {
                double t = now();
                if (!presses[j].place || t < presses[j].at)
                    continue;
                if (presses[j].tap || t < presses[j].until) {
                    log_press(log, presses[j].line, t, presses[j].name);
                    fflush(log);
                    g_input_globals[presses[j].place] = 1;
                    pass(150);
                    g_input_globals[presses[j].place] = 0;
                    pass(50);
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
                pass(10), draw();
            menu(screen, screen == 6 ? 5 : screen == 9 ? 1 : 3, screen == 6 ? row : 1);
        }
        return 0;
    }
""")
READY_GAME_C = FOLLOW_SCRIPT_C + textwrap.dedent("""\
    static void log_press(FILE *log, int line, double second, const char *button)
    {
        fprintf(log, "%d %.2f %s\\n", line, second, button);
    }
    int main(void)
    {
        FILE *script = fopen(getenv("MENUS_TEST_SCRIPT"), "r");
        return play(script, fopen(getenv("MENUS_TEST_LOG"), "w"));
    }
""")
# a stand-in for port/play/run.py and link.py that starts READY_GAME_C on the script it is given and reports what the
# game read, and how the run ended
READY_PLAY = textwrap.dedent("""\
    import argparse, json, os, signal, subprocess
    ap = argparse.ArgumentParser()
    for o in ("--name", "--tag", "--out", "--script", "--seconds"):
        ap.add_argument(o)
    a, _ = ap.parse_known_args()
    d = os.path.join(a.out, a.name)
    os.makedirs(d, exist_ok=True)
    log = os.path.join(d, "log")
    env = dict(os.environ, MENUS_TEST_SCRIPT=a.script, MENUS_TEST_LOG=log, MENUS_TEST_SECONDS=str(min(float(a.seconds), 40)))
    p = subprocess.Popen([os.path.join(os.environ["MENUS_TEST_PORT"], a.tag, "image-run.elf")], env=env)
    status = p.wait(300)                # Limit the wait in case the watch stops advancing the game's clock.
    pad = []
    for row in open(log):
        line, at, button = row.split()
        pad.append({"line": int(line), "run second": float(at), "what": button + " tap", "note": ""})
    last = pad[-1]["run second"] if pad else 0.0
    stop = {"time limit": True} if status == 0 else {"ended": {
        "kind": "interrupt" if status == -signal.SIGTERM else "signal", "words": "status %s" % status}}
    # (a picture right before each press and one right after it)
    seconds = [q["run second"] + off for q in pad for off in (-0.1, 0.1)]
    frames = [{"number": i + 1, "second": at, "lit": 99, "pixels": 100, "colors": 9, "crc": "0"}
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
# a stand-in for the graphics device's frame file: frame k's picture (64 x 48, 32 bits a pixel, k * 100 pixels lit) is
# renamed into place and then its note, as port/graphics does. As a program it does both every 0.04 s; a check that runs
# this text by itself makes each step when it likes
FRAME_WRITER = textwrap.dedent('''\
    import os, struct, sys, time
    w, h = 64, 48
    def put(name, data):
        with open(name + ".tmp", "wb") as f:
            f.write(data)
        os.rename(name + ".tmp", name)
    def picture(path, k):
        px = bytearray(w * h * 4)
        for i in range(k * 100):
            px[i * 4 + (k % 3)] = 7
        px[(w * h - 1) * 4 + 3] = 255  # the fourth byte alone: still black
        head = b"BM" + struct.pack("<IHHI", 54 + len(px), 0, 0, 54) + \\
            struct.pack("<iiiHHIIiiII", 40, w, h, 1, 32, 0, len(px), 0, 0, 0, 0)
        put(path, head + bytes(px))
    def note(path, k):
        put(path + ".txt", b"backend\\tstand-in\\nframe\\t%d\\n" % k)
    if __name__ == "__main__":
        for k in range(1, int(sys.argv[2]) + 1):
            picture(sys.argv[1], k)
            note(sys.argv[1], k)
            time.sleep(0.04)
''')
# READY_GAME_C as the Windows program is seen from outside: it takes its script from the port's setting, spelled for
# Wine's Z: drive, maps the image it is given at a place of its own (the harness finds the process by it), says what the
# start-up and the runtime say, and ends through its own handler at an interrupt
WINDOWS_GAME_C = FOLLOW_SCRIPT_C + textwrap.dedent("""\
    #include <fcntl.h>
    #include <signal.h>
    #include <sys/mman.h>
    static void log_press(FILE *log, int line, double second, const char *button)
    {
        fprintf(log, "port runtime: gamepad script: %.2f s (line %d): %s tap (down for one read of the game)\\n",
                second, line, button);
    }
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
        return play(fopen(getenv("HALO2_PORT_GAMEPAD_SCRIPT") + 2, "r"), stderr);
    }
""")
# WHERE for WINDOWS_GAME_C: the address at which it maps its image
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
