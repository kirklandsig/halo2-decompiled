/* port/runtime/gamepad_script_test.cpp: tests of the scripted gamepad
   (gamepad_script.c) through the game's declarations. The test writes a
   script, names it with HALO2_PORT_GAMEPAD_SCRIPT and calls XInitDevices as
   the game does; the game's XGetDeviceChanges, XInputOpen and
   XInputGetState must then see a gamepad in the first port, each step's
   buttons and sticks at its time (read half a step after it), a removal
   and an insertion where the script unplugs and plugs it, and the lines
   the script cannot read left out. Then its taps: a tap's button stays
   down until the game's next read and goes up after it, however late
   that read comes, and a tap waits for the one before it to be pressed,
   released and read. Then the times counted in the game's reads (the test
   makes each read itself, so it knows their number): a button up two
   reads after a step in seconds, a press held exactly three reads, a tap
   seen by exactly one read, a tap one read after another seen two reads
   after it, a time in seconds after a step in reads, and two reads after
   that. The script is followed (HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW): lines
   the test adds to the file while it runs become steps, a +TIME counted
   from when they were read, a line without its end of line not until the
   end comes, a passed time at once and +0r before the next read. Before
   the script starts, a claim of a free port (as the window makes at the
   game's first frame) is given the third port, not the script's first
   nor the second, whose pad 2 the file names; the
   script's port (port_gamepad_script_port) is -1 for no name and for a
   file that cannot be opened (a claim then gets the first port), 0 for a
   file that can, and stays 0 once the script has started. Then a second
   pad (pad 2, lines added to the followed file): out until its first
   step plugs it into the second port, its tap read on that port alone,
   taps at one time on two pads each read by its own pad, and its unplug
   a removal of the second port alone. Then the game's ticks and levels:
   the test is the game here, with time globals of its own (the script
   reads the game's by name, g_game_time_globals): a step at a level that has begun
   made at once, a mark at the next level's start and a tap three ticks
   into that level (not at its tick 2, at its tick 3), and a tap five ticks
   on that comes at the fifth tick counted when the level goes back to an
   earlier tick (a restored state, not a new level), and not before; then
   a level whose start comes between two looks with the last one's end (the
   first byte set throughout, the tick count back to 2 from 1,003) counted
   as the next level; a tick count back to 9 from 2,000 (a state saved at
   the level's start restored: the play's start after an opening) counted
   as the next level too, with a step 11 ticks after that level's mark
   made at the play's tick 11; and a tick count back to 600 from 2,000
   (past a level's first ticks: a later saved state restored) not counted.
   Then a drop: a line "+0 drop" added while
   a press is held and a later step and a step at the next level still
   wait keeps the press's release (B up after its hold) and drops the two
   others (X never down, Y not tapped at the next level's start); a drop
   of pad 2's steps leaves the first pad's tap, and plugs nothing in.
   Then the times from the moment a line is read: two lots of lines written together, so read together, the second
   beginning with "now": it is made while the first still waits, and the
   first at its own times; "now+2r" after a line a second away comes at
   the third read, "now+3t" at the third tick, and "now mark" with "level"
   after it at the next level's start, all of them long before the line
   above them.
   Then the steps that wait for a screen: the test keeps a window manager of
   the game's in its own memory, with screens and a list, and a count of
   players. A tap waits while no screen is there, while its screen opens and
   while a film plays, and is made at the first read after; a focus step
   waits for its row to come, taps the direction pad up and down until the
   focus is there, and the next line comes at that row; a line for a screen
   that did not come (maybe) is passed over, and made when it did; a dialog
   in front, or a screen on its way there, keeps the one behind it from
   counting; and a line waits for the second player. The offsets the script
   reads by (game_screens.h) are held against the game's own headers.
   Steps in seconds are 0.4 s apart, so a busy host has 0.2 s either side;
   after a tap's read the test waits 0.2 s for its release. */

#include "test.h"
#include "test_root.h"
#include "host_input.h"
#include "game_screens.h"
#include "window_channels.h"
#include "data_array.h"

/* the host's own calls: POSIX's on Linux (ELF); on Windows the C
   library's (msvcrt.dll), whose open flags differ (and need binary mode);
   setenv is test.h's */
extern "C" char *__cdecl getenv(const char *name);
#ifdef __ELF__
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl close(int fd);
enum { HOST_O_WRONLY = 1, HOST_O_CREAT = 0x40, HOST_O_TRUNC = 0x200, HOST_O_APPEND = 0x400 };
#else
extern "C" int __cdecl _open(const char *path, int flags, ...);
extern "C" int __cdecl _write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl _close(int fd);
enum { HOST_O_WRONLY = 1, HOST_O_APPEND = 0x8, HOST_O_CREAT = 0x100, HOST_O_TRUNC = 0x200, HOST_O_BINARY = 0x8000 };
static int open(const char *path, int flags, int mode) { return _open(path, flags | HOST_O_BINARY, mode); }
static int write(int fd, const void *data, unsigned int size) { return _write(fd, data, size); }
static int close(int fd) { return _close(fd); }
#endif

/* the ports the script owns, by bit (runtime.h: the runtime's own call,
   not a host call; the C convention) */
extern "C" unsigned __cdecl port_gamepad_script_ports(void);

/* the game declares the counter itself (havok_processor_clock.cpp) */
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);

/* the game's time globals (include/globals.h): the script reads the first
   byte (a level runs) and the tick count at +8, through the game's own name
   for the pointer to them */
s_game_time_globals *g_game_time_globals;
static s_game_time_globals g_time;

/* game_screens.h against the game's own headers */
#define HOLDS(name, what) typedef char holds_##name[(what) ? 1 : -1];
#define X(offset, member) && offsetof(c_window_manager, member) == offset
HOLDS(windows, sizeof(c_window_channel) + offsetof(c_window_manager, keyboard_window) == PORT_GAME_WINDOWS_SIZE PORT_GAME_WINDOWS(X))
#undef X
HOLDS(window, offsetof(c_window_channel, current) == PORT_GAME_WINDOW_SCREEN && offsetof(c_window_channel, next) == PORT_GAME_WINDOW_NEXT &&
	offsetof(c_window_channel, focus) == PORT_GAME_WINDOW_FOCUS)
HOLDS(widget, offsetof(c_ui_widget, type) == PORT_GAME_WIDGET_TYPE && offsetof(c_ui_widget, parent) == PORT_GAME_WIDGET_PARENT &&
	offsetof(c_ui_widget, child) == PORT_GAME_WIDGET_CHILD && offsetof(c_ui_widget, next) == PORT_GAME_WIDGET_NEXT)
HOLDS(moves, offsetof(c_ui_widget, animation) + offsetof(s_ui_transition_state, flags) == PORT_GAME_WIDGET_MOVES &&
	offsetof(c_ui_screen, screen_id) == PORT_GAME_SCREEN_ID)
HOLDS(list, offsetof(c_ui_item_list, data) == PORT_GAME_LIST_ROWS && offsetof(c_ui_list_entry, datum_index) == PORT_GAME_ITEM_ROW)
HOLDS(rows, offsetof(s_record_pool, maximum_count) == PORT_GAME_ROWS_ROOM && offsetof(s_record_pool, high_water_index) == PORT_GAME_ROWS_END &&
	offsetof(s_record_pool, bitmap) == PORT_GAME_ROWS_USED)

/* the test's own screens: the window manager by the game's name for it, and
   the game's count of the players in its session */
unsigned char g_windows[PORT_GAME_WINDOWS_SIZE] __asm__("?g_window_manager@@3Vc_window_manager@@A");
static long g_players;
long session_party_player_count(void)
{
	return g_players;
}
struct s_test_widget
{
	unsigned char bytes[0x80];
	void put(unsigned offset, unsigned value) { *(unsigned *)(bytes + offset) = value; }
};
static s_test_widget g_screen, g_dialog, g_list, g_item, g_pool;
static unsigned g_used;
enum { WINDOW_SHARED = 0x194, WINDOW_FRONT = 0x404 }; /* menu_windows[4], where the menus are, and priority_dialog_window */

/* a screen in one of the windows, opening or open; its focus on row ROW of
   ROWS of a list of records, or on none */
static void show(unsigned window, s_test_widget *screen, unsigned number, bool opening, unsigned row, unsigned rows)
{
	*(unsigned *)(g_windows + window + PORT_GAME_WINDOW_SCREEN) = number ? (unsigned)screen : 0;
	*(unsigned *)(g_windows + window + PORT_GAME_WINDOW_FOCUS) = !number ? 0 : row ? (unsigned)&g_item : (unsigned)screen;
	screen->put(PORT_GAME_SCREEN_ID, number);
	screen->put(PORT_GAME_WIDGET_MOVES & ~3u, opening ? 2u << 16 : 0);
	g_list.put(PORT_GAME_WIDGET_PARENT, (unsigned)screen);
	g_list.put(PORT_GAME_LIST_ROWS, (unsigned)&g_pool);
	g_item.put(PORT_GAME_WIDGET_PARENT, (unsigned)&g_list);
	g_item.put(PORT_GAME_WIDGET_TYPE, PORT_GAME_TYPE_ITEM);
	/* the records in use are every second one, from 1 */
	g_item.put(PORT_GAME_ITEM_ROW, 0xabcd0000u | (2 * row - 1));
	g_used = 0;
	for (unsigned i = 0; i < rows; i++)
		g_used |= 2u << (2 * i);
	g_pool.put(PORT_GAME_ROWS_ROOM, 32);
	g_pool.put(PORT_GAME_ROWS_END, 2 * rows);
	g_pool.put(PORT_GAME_ROWS_USED, (unsigned)&g_used);
}

/* a folder's path and a name (the root is far shorter than the buffers) */
static void join(char *path, const char *folder, const char *name)
{
	test_copy(path, folder);
	test_copy(path + test_length(path), name);
}

static bool write_file(const char *path, const char *text)
{
	int fd = open(path, HOST_O_WRONLY | HOST_O_CREAT | HOST_O_TRUNC, 0644);
	if (fd < 0)
		return false;
	bool ok = write(fd, text, (unsigned int)test_length(text)) == (int)test_length(text);
	close(fd);
	return ok;
}

/* text added at the end of a file (a followed script) */
static bool append_file(const char *path, const char *text)
{
	int fd = open(path, HOST_O_WRONLY | HOST_O_APPEND, 0644);
	if (fd < 0)
		return false;
	bool ok = write(fd, text, (unsigned int)test_length(text)) == (int)test_length(text);
	close(fd);
	return ok;
}

static __int64 g_start, g_frequency;

/* seconds since the script started */
static double now()
{
	__int64 count;
	QueryPerformanceCounter(&count);
	return (double)(count - g_start) / (double)g_frequency;
}

static void wait_until(double at)
{
	while (now() < at)
		Sleep(5);
}

static XINPUT_STATE g_state;

static bool read_state(HANDLE pad)
{
	test_fill(&g_state, 0, sizeof(g_state));
	return SUCCEEDED(XInputGetState(pad, &g_state));
}

static bool state_is(unsigned short buttons, int analog_index, BYTE analog_value, short lx, short ly, short rx, short ry)
{
	for (int i = 0; i < 8; i++)
		if (g_state.Gamepad.bAnalogButtons[i] != (i == analog_index ? analog_value : 0))
			return false;
	return g_state.Gamepad.wButtons == buttons && g_state.Gamepad.sThumbLX == lx && g_state.Gamepad.sThumbLY == ly &&
		g_state.Gamepad.sThumbRX == rx && g_state.Gamepad.sThumbRY == ry;
}

/* the script the replay checks follow (times in seconds after the start) */
static const char g_script[] =
	"# the replay test's script\n"
	"0.4   down a-button\n"
	"0.8   up a-button            # an up and a down at one time:\n"
	"0.8   down dpad-up           # one state\n"
	"1.2   press start-button 0.4\n"
	"+0.8  stick left 0.5 -1      # at 2.0\n"
	"2.4   stick right -1 1\n"
	"2.4   down left-trigger 0.5\n"
	"\n"
	"2.8   release\n"
	"3.2   unplug\n"
	"3.6   plug\n"
	"3.6   press b-button 0.8\n"
	"5.0   tap x-button           # read at 5.2: up after it\n"
	"5.6   tap dpad-down          # read only at 6.2: down until then\n"
	"6.6   tap a-button           # read at 7.2\n"
	"6.8   tap b-button           # waits for A's read and its release's\n"
	"# times in the game's reads (the test reads at 8.2 and on: k reads before)\n"
	"8.0   down white-button      # made at read count k\n"
	"+2r   up white-button        # k+2: reads 1 and 2 see it down\n"
	"+1r   press black-button 3r  # k+3: reads 4, 5 and 6, up at 7\n"
	"+3r   tap y-button           # k+6: read 7, with B's release; up at 8\n"
	"+1r   tap x-button           # k+7, but waits for Y's release's read: read 9\n"
	"+0.4  down dpad-left         # 0.4 s after X was made\n"
	"+2r   up dpad-left           # two reads after that\n"
	"900   pad 2 mark             # names pad 2, so a claim skips its port (never made)\n";

/* a script with lines it cannot read: 16 good lines (19 steps), times in
   reads, ticks and levels, from the line's own read, pads and screens among
   them */
static const char g_bad_script[] =
	"1 press a-button\n"
	"2 press a-buton\n"
	"x down b-button\n"
	"3 jump\n"
	"4 stick left 2 0\n"
	"5 stick middle 0 0\n"
	"6 down left-trigger 0.25\n"
	"7 down start-button 1 2\n"
	"+1 release\n"
	"9 unplug   # a comment\n"
	"10r tap a-button\n"
	"+2r press b-button 1r\n"
	"3x tap a-button\n"
	"4r plug\n"
	"5r press a-button 0r\n"
	"2.5r up a-button\n"
	"3t pad 2 press a-button 2t\n"
	"level mark\n"
	"level2 pad 3 unplug\n"
	"4r pad 2 plug\n"
	"1 pad 5 tap a-button\n"
	"1 pad tap a-button\n"
	"level0 mark\n"
	"+level mark\n"
	"2.5t mark\n"
	"4r pad 1 plug\n"
	"1 mark now\n"
	"now tap a-button\n"
	"now+0.5 tap a-button\n"
	"now+3r tap a-button\n"
	"now+2t pad 2 tap a-button\n"
	"now+ mark\n"
	"now-1 mark\n"
	"now+-1 mark\n"
	"now+2.5r mark\n"
	"now+level mark\n"
	"nowhere mark\n"
	"now+2r plug\n"
	"maybe:9:3 tap a-button\n"
	"screen:0x9 focus 4\n"
	"screen:0x9 focus 0\n"
	"screen:0x9 focus\n"
	"screen: mark\n"
	"screen:0x mark\n"
	"screen:9:0 mark\n"
	"screen:9:x mark\n"
	"title:9 mark\n"
	"players:0 mark\n"
	"players:2:1 mark\n";

/* the steps that wait for a screen (a function of its own: main's frame is
   near the size that would call _chkstk) */
#define NOTHING (read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0))
#define BUTTON(index) (read_state(pad) && state_is(0, index, 255, 0, 0, 0, 0))
#define DIGITAL(bit) (read_state(pad) && state_is(bit, -1, 0, 0, 0, 0, 0))
static __declspec(noinline) void screen_steps(const char *path, HANDLE pad)
{
	/* (a weak name that is no longer the game's would link too, and see no screen ever; volatile, since the compiler takes
	   two names for two places) */
	void *volatile game = (void *)&g_window_manager;
	TEST_CHECK("port_gamepad_script_check", "the script's window manager is the game's by its name of today", game == (void *)g_windows);
	const int up = 0x01, down = 0x02, start = 0x10;
	double added = now();
	append_file(path, "screen:0x9 tap start-button\nscreen:0xa focus 2\nscreen:0xa:2 tap a-button\nmaybe:0x14 tap b-button\n"
		"screen:6 press x-button 2r\nplayers:2 tap y-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "a tap for a screen: not while no screen is there", NOTHING);
	show(WINDOW_SHARED, &g_screen, 9, true, 0, 0);
	TEST_CHECK("XInputGetState", "nor while the screen opens", NOTHING);
	show(WINDOW_SHARED, &g_screen, 9, false, 0, 0);
	port_gamepad_film(1);
	TEST_CHECK("XInputGetState", "nor while a film plays in front of it", NOTHING);
	port_gamepad_film(0);
	TEST_CHECK("XInputGetState", "at the first read after: start down (0x10)", DIGITAL(start));
	TEST_CHECK("XInputGetState", "then up", NOTHING);
	show(WINDOW_SHARED, &g_screen, 0xa, false, 1, 1);
	TEST_CHECK("XInputGetState", "a focus on row 2 of a list of one: nothing, the row is not there", NOTHING && NOTHING);
	show(WINDOW_SHARED, &g_screen, 0xa, false, 3, 3);
	TEST_CHECK("XInputGetState", "from row 3 of 3: the direction pad up", DIGITAL(up));
	show(WINDOW_SHARED, &g_screen, 0xa, false, 1, 3);
	TEST_CHECK("XInputGetState", "then its release", NOTHING);
	TEST_CHECK("XInputGetState", "from row 1, where the game put it: down", DIGITAL(down));
	show(WINDOW_SHARED, &g_screen, 0xa, false, 2, 3);
	TEST_CHECK("XInputGetState", "and its release", NOTHING);
	TEST_CHECK("XInputGetState", "row 2 has the focus: the next line's A", BUTTON(0));
	TEST_CHECK("XInputGetState", "then up", NOTHING);
	show(WINDOW_SHARED, &g_screen, 6, false, 0, 0);
	bool waited = BUTTON(2) && BUTTON(2);
	TEST_CHECK("XInputGetState", "screen 6 with no screen 0x14 before it: that line's B passed over, X down for two reads", waited);
	TEST_CHECK("XInputGetState", "then up", NOTHING);
	g_players = 1;
	TEST_CHECK("XInputGetState", "a line for two players, one there: nothing", NOTHING && NOTHING);
	g_players = 2;
	TEST_CHECK("XInputGetState", "the second comes: Y", BUTTON(3));
	TEST_CHECK("XInputGetState", "then up", NOTHING);
	show(WINDOW_SHARED, &g_screen, 0x14, false, 0, 0);
	added = now();
	append_file(path, "maybe:0x14 tap b-button\nscreen:0x6 tap x-button\n+2r mark\nscreen:0x6 tap a-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "screen 0x14 there this time: its B", BUTTON(1));
	TEST_CHECK("XInputGetState", "then up, and nothing more on that screen", NOTHING && NOTHING);
	show(WINDOW_SHARED, &g_screen, 6, false, 0, 0);
	TEST_CHECK("XInputGetState", "and X on the next", BUTTON(2));
	show(WINDOW_FRONT, &g_dialog, 7, false, 0, 0);
	TEST_CHECK("XInputGetState", "a dialog in front of a screen: the screen's line waits", NOTHING && NOTHING && NOTHING);
	show(WINDOW_FRONT, &g_dialog, 0, false, 0, 0);
	*(unsigned *)(g_windows + WINDOW_FRONT + PORT_GAME_WINDOW_NEXT) = (unsigned)&g_dialog;
	TEST_CHECK("XInputGetState", "and while another is on its way there", NOTHING);
	*(unsigned *)(g_windows + WINDOW_FRONT + PORT_GAME_WINDOW_NEXT) = 0;
	TEST_CHECK("XInputGetState", "with nothing in front of it: A", BUTTON(0));
	TEST_CHECK("XInputGetState", "then up", NOTHING);
}

/* static: a frame past 4 KB would call _chkstk, which this test does not link */
static char g_path[1024], g_bad_path[1024], g_missing[1024];
static DWORD g_insertions, g_removals;

/* the scripts written, and read without running */
static void test_reading()
{
	const char *root = getenv("HALO2_PORT_ROOT");
	join(g_path, root ? root : ".", "/script.txt");
	join(g_bad_path, root ? root : ".", "/bad_script.txt");
	join(g_missing, root ? root : ".", "/no_such_script.txt");
	bool written = write_file(g_path, g_script) && write_file(g_bad_path, g_bad_script);
	TEST_CHECK("port_gamepad_script_check", "the test's scripts are written", written);

	TEST_CHECK("port_gamepad_script_check", "counts a script's steps (a press is two, a tap one)",
		port_gamepad_script_check(g_path) == 26);
	TEST_CHECK("port_gamepad_script_check", "leaves out the lines it cannot read (bad button, time, action, stick, words; "
		"reads not a whole number, a hold of 0 reads, plug in reads; a pad not 1 to 4 or with no number, level0, "
		"+level, ticks not a whole number, the first pad's plug in reads, a mark with more words; now+ with nothing, "
		"a time below 0 or half a read after it, now-1, now+level, a longer word; a screen with no number, row 0 or a "
		"row that is none, a focus on row 0 or on none, no players, and a word before the : that says nothing)",
		port_gamepad_script_check(g_bad_path) == 19);
	TEST_CHECK("port_gamepad_script_check", "a file that cannot be read gives -1", port_gamepad_script_check(g_missing) == -1);
}

/* the port the script will take, asked before it starts (host_input.h, for the window): none for no name or a file
   that cannot be opened, whose port a claim gets then */
static void test_port_before_start()
{
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", "", 1);
	TEST_CHECK("port_gamepad_script_port", "no script named: -1", port_gamepad_script_port() == -1);
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", g_missing, 1);
	TEST_CHECK("port_gamepad_script_port", "a script file that cannot be opened: -1 (the script would plug nothing in)",
		port_gamepad_script_port() == -1);
	int free_port = port_gamepad_claim();
	TEST_CHECK("port_gamepad_claim", "with a script file that cannot be opened, a claim gets the first port", free_port == 0);
	if (free_port >= 0)
		port_gamepad_disconnect(free_port);
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", g_path, 1);
	TEST_CHECK("port_gamepad_script_port", "a script file that can be opened: the first port, before the script starts",
		port_gamepad_script_port() == 0);
	setenv("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW", "1", 1);
	TEST_CHECK("port_gamepad_script_ports", "before the start: the first port and pad 2's, which the file names",
		port_gamepad_script_ports() == 3);
}

/* the script owns the first port even before it starts, and the port of each pad its file names: a claim gets the
   third */
static void test_claim_before_start()
{
	int claimed = port_gamepad_claim();
	TEST_CHECK("port_gamepad_claim", "with a script set, a claim before XInitDevices gets the third port, not the "
		"script's nor pad 2's", claimed == 2);
	port_gamepad_disconnect(claimed);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
}

/* the replay, started by the game's own XInitDevices, with the game's time globals made and no level running yet */
static HANDLE start_replay()
{
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	g_game_time_globals = &g_time;
	g_time.ticks_per_second = 30;
	g_time.scale = 1.0f; /* the four bytes behind game_time, no part of the count */
	QueryPerformanceFrequency(&g_frequency);
	QueryPerformanceCounter(&g_start);
	XInitDevices(1, device_types);
	TEST_CHECK("XInitDevices", "with HALO2_PORT_GAMEPAD_SCRIPT, a gamepad is in the first port at once",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 1 && g_removals == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "the scripted gamepad opens on port 0", pad != NULL);
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", g_missing, 1);
	TEST_CHECK("port_gamepad_script_port", "once the script has started: its port, whatever the variable names now",
		port_gamepad_script_port() == 0);
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", g_path, 1);
	return pad;
}

/* the steps of g_script, by the clock */
static void test_steps(HANDLE pad)
{
	wait_until(0.2);
	TEST_CHECK("XInputGetState", "before the first step: nothing pressed, sticks centred", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(0.6);
	TEST_CHECK("XInputGetState", "down a-button: analog button 0 at 255", read_state(pad) && state_is(0, 0, 255, 0, 0, 0, 0));
	wait_until(1.0);
	TEST_CHECK("XInputGetState", "an up and a down at one time: A up, the pad up (bit 0x01)", read_state(pad) && state_is(0x01, -1, 0, 0, 0, 0, 0));
	wait_until(1.4);
	TEST_CHECK("XInputGetState", "press start-button: bit 0x10 with the pad up still held", read_state(pad) && state_is(0x11, -1, 0, 0, 0, 0, 0));
	wait_until(1.8);
	TEST_CHECK("XInputGetState", "the press ends after its hold time", read_state(pad) && state_is(0x01, -1, 0, 0, 0, 0, 0));
	wait_until(2.2);
	TEST_CHECK("XInputGetState", "+0.8 after the press: the left stick half right and fully down", read_state(pad) && state_is(0x01, -1, 0, 16384, -32767, 0, 0));
	wait_until(2.6);
	TEST_CHECK("XInputGetState", "the right stick left and up, the left trigger half down (128)",
		read_state(pad) && state_is(0x01, 6, 128, 16384, -32767, -32767, 32767));
	wait_until(3.0);
	TEST_CHECK("XInputGetState", "release: every button up, the sticks centred", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* the pad taken out and put in again: the game's handle of the new one */
static HANDLE test_unplug(HANDLE pad)
{
	wait_until(3.4);
	TEST_CHECK("XGetDeviceChanges", "unplug: a removal on the first port",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 0 && g_removals == 1);
	TEST_CHECK("XInputGetState", "unplugged: the state fails (not SUCCEEDED)", !read_state(pad));
	XInputClose(pad);
	wait_until(3.8);
	TEST_CHECK("XGetDeviceChanges", "plug: an insertion on the first port",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 1 && g_removals == 0);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "plugged in again with the step at the same time: B down",
		pad != NULL && read_state(pad) && state_is(0, 1, 255, 0, 0, 0, 0));
	wait_until(4.6);
	TEST_CHECK("XInputGetState", "after the press the gamepad stays, nothing pressed",
		read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	return pad;
}

/* the taps */
static void test_taps(HANDLE pad)
{
	wait_until(5.2);
	TEST_CHECK("XInputGetState", "tap x-button: down at the game's read (analog button 2 at 255)",
		read_state(pad) && state_is(0, 2, 255, 0, 0, 0, 0));
	wait_until(5.4);
	TEST_CHECK("XInputGetState", "and up at the next read", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(6.2);
	TEST_CHECK("XInputGetState", "tap dpad-down with no read for 0.6 s: still down at the late read (bit 0x02)",
		read_state(pad) && state_is(0x02, -1, 0, 0, 0, 0, 0));
	wait_until(6.4);
	TEST_CHECK("XInputGetState", "and up at the next", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(7.2);
	TEST_CHECK("XInputGetState", "tap a-button, then b-button before A is read: A alone at the read",
		read_state(pad) && state_is(0, 0, 255, 0, 0, 0, 0));
	wait_until(7.4);
	TEST_CHECK("XInputGetState", "then A up, B not yet (it waits for this read of the release)",
		read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(7.6);
	TEST_CHECK("XInputGetState", "then B down", read_state(pad) && state_is(0, 1, 255, 0, 0, 0, 0));
	wait_until(7.8);
	TEST_CHECK("XInputGetState", "and B up: each tap one press", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* times in reads: every read here is one the script counts */
static void test_times_in_reads(HANDLE pad)
{
	wait_until(8.2);
	bool white = true;
	for (int i = 1; i <= 2; i++)
		white = white && read_state(pad) && state_is(0, 5, 255, 0, 0, 0, 0);
	TEST_CHECK("XInputGetState", "down white-button at 8.0 s, up +2r: down at the next two reads", white);
	TEST_CHECK("XInputGetState", "and up at the third", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	bool black = true;
	for (int i = 4; i <= 6; i++)
		black = black && read_state(pad) && state_is(0, 4, 255, 0, 0, 0, 0);
	TEST_CHECK("XInputGetState", "press black-button 3r one read later: down at exactly three reads", black);
	TEST_CHECK("XInputGetState", "then up, and the tap of Y three reads after the press seen with it",
		read_state(pad) && state_is(0, 3, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "the tap seen by that one read: Y up at the next",
		read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	double before_x = now();
	TEST_CHECK("XInputGetState", "a tap one read after another: X at the read after the release's (two reads on)",
		read_state(pad) && state_is(0, 2, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "and up at the next", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(before_x + 0.2);
	TEST_CHECK("XInputGetState", "+0.4 s after the tap of X: not yet at 0.2 s", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(before_x + 0.6);
	TEST_CHECK("XInputGetState", "and the pad left down (bit 0x04) at 0.6 s", read_state(pad) && state_is(0x04, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "+2r after a step in seconds: counted from the reads when it was made (still down)",
		read_state(pad) && state_is(0x04, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* the followed file: lines added while it runs */
static void test_followed_file(HANDLE pad)
{
	double added = now();
	bool appended = append_file(g_path, "+0.4 down dpad-right\n");
	wait_until(added + 0.2);
	TEST_CHECK("XInputGetState", "followed: a line added to the file, +0.4 counted from when it was read: not yet at 0.2 s",
		appended && read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(added + 0.7);
	TEST_CHECK("XInputGetState", "and the pad right down (bit 0x08) at 0.7 s", read_state(pad) && state_is(0x08, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "+0 tap left-thumb");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "a line without its end of line is not read yet",
		read_state(pad) && state_is(0x08, -1, 0, 0, 0, 0, 0));
	append_file(g_path, "   # its end comes\n");
	wait_until(added + 0.6);
	TEST_CHECK("XInputGetState", "with its end: +0 tap at once (left thumb 0x40, seen once)",
		read_state(pad) && state_is(0x48, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "and up at the next read", read_state(pad) && state_is(0x08, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "1.0 up dpad-right   # long passed\n+0r tap start-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "a time that has passed is made at once, and +0r tap at the next read (start 0x10)",
		read_state(pad) && state_is(0x10, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XGetDeviceChanges", "no other change of the gamepad's port",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
}

/* a second pad: out until its first step */
static void test_second_pad(HANDLE pad)
{
	double added = now();
	append_file(g_path, "+0 pad 2 tap a-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XGetDeviceChanges", "pad 2's first step plugs a gamepad into the second port (an insertion there alone)",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 2 && g_removals == 0);
	TEST_CHECK("port_gamepad_script_ports", "once started: the first port and pad 2's", port_gamepad_script_ports() == 3);
	HANDLE pad2 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "pad 2's tap: A down on the second port", pad2 != NULL && read_state(pad2) &&
		state_is(0, 0, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "the first pad untouched", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "and pad 2's A up at its next read", read_state(pad2) && state_is(0, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "+0 tap b-button\n+0 pad 2 tap x-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "taps at one time on two pads: B on the first", read_state(pad) &&
		state_is(0, 1, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "and X on the second", read_state(pad2) && state_is(0, 2, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "each up at its own pad's next read", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0) && read_state(pad2) && state_is(0, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "+0 pad 2 unplug\n");
	wait_until(added + 0.3);
	TEST_CHECK("XGetDeviceChanges", "pad 2's unplug: a removal of the second port alone",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 0 && g_removals == 2);
	XInputClose(pad2);
}

/* the game's ticks and levels; the reads let the script look at the game's tick just before each of them */
static void test_levels(HANDLE pad)
{
	g_time.game_time = 0;
	g_time.active = true; /* level 1 begins */
	TEST_CHECK("XInputGetState", "a level begins: nothing pressed", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	double added = now();
	append_file(g_path, "level mark\n+3t tap y-button\nlevel1 tap dpad-up\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "level1, which has begun: its tap made at once (pad up 0x01)", read_state(pad) &&
		state_is(0x01, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 40;
	TEST_CHECK("XInputGetState", "40 ticks into level 1: the next level's steps wait", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.active = false; /* level 1 ends */
	TEST_CHECK("XInputGetState", "between levels: nothing", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 0;
	g_time.active = true; /* level 2 begins */
	TEST_CHECK("XInputGetState", "level 2's start: the mark made, the tap not yet", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 2;
	TEST_CHECK("XInputGetState", "level 2's tick 2: not yet", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 3;
	TEST_CHECK("XInputGetState", "+3t after the level's mark: Y down at its tick 3", read_state(pad) &&
		state_is(0, 3, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* on to a tick far past a level's first ticks and the few a look can see, so that going back from it is a later
   state restored on any host */
static void test_ticks_replayed(HANDLE pad)
{
	g_time.game_time = 1000;
	TEST_CHECK("XInputGetState", "level 2's tick 1,000: nothing", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	double added = now();
	append_file(g_path, "+5t tap a-button\n");
	wait_until(added + 0.3);
	g_time.game_time = 1003;
	TEST_CHECK("XInputGetState", "+5t: three ticks on, not yet", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 1001;
	TEST_CHECK("XInputGetState", "the level back at an earlier tick (a restored state, no new level): not yet",
		read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 1002;
	TEST_CHECK("XInputGetState", "four ticks counted: not yet", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 1003;
	TEST_CHECK("XInputGetState", "the fifth tick counted, a replayed one: A down", read_state(pad) &&
		state_is(0, 0, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* a level whose start came between two looks, the last one's end with it: the first byte never seen clear, the tick
   count back to the few ticks the game runs between two looks */
static void test_start_unseen(HANDLE pad)
{
	double added = now();
	append_file(g_path, "level tap x-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "a step at the next level: not yet", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 2; /* level 3 begins, level 2's end not seen */
	TEST_CHECK("XInputGetState", "the tick count back to 2 from 1,003 with the byte set throughout: level 3, X down",
		read_state(pad) && state_is(0, 2, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 2000;
	TEST_CHECK("XInputGetState", "level 3's tick 2,000: nothing", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* the play's start after an opening scene: the game restores the state the level's script saved at its first ticks,
   so the tick count goes back into them with the byte set throughout. It counts as the next level, and a step in
   ticks after its mark counts from that level's tick 0 */
static void test_after_opening_scene(HANDLE pad)
{
	double added = now();
	append_file(g_path, "level mark\n+11t tap y-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "a mark at the next level and a tap 11 ticks after it: not yet", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 9; /* the state saved at the level's start restored */
	TEST_CHECK("XInputGetState", "the tick count back to 9 from 2,000 (a level's first ticks): level 4, its mark "
		"made, the tap not yet", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 10;
	TEST_CHECK("XInputGetState", "level 4's tick 10: not yet", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 11;
	TEST_CHECK("XInputGetState", "+11t after the mark: Y down at the play's tick 11, not 11 ticks after the restore",
		read_state(pad) && state_is(0, 3, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 2000;
	TEST_CHECK("XInputGetState", "level 4's tick 2,000: nothing", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* a later saved state restored (a checkpoint): far past a level's first ticks on any host, so no new level */
static void test_checkpoint(HANDLE pad)
{
	double added = now();
	append_file(g_path, "level tap y-button\n");
	wait_until(added + 0.3);
	g_time.game_time = 600; /* a state restored, 1,400 ticks back */
	TEST_CHECK("XInputGetState", "the tick count back to 600 from 2,000, past a level's first ticks: no new level, Y "
		"not down", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(now() + 0.2);
	TEST_CHECK("XInputGetState", "nor at the script thread's later looks", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
}

/* a drop: "level tap y-button" (test_checkpoint) still waits for the next level */
static void test_drop(HANDLE pad)
{
	double added = now();
	append_file(g_path, "+0 press b-button 0.5\n+1.0 down x-button\n");
	wait_until(added + 0.25);
	TEST_CHECK("XInputGetState", "a press held while a later step and a step at the next level wait: B down",
		read_state(pad) && state_is(0, 1, 255, 0, 0, 0, 0));
	append_file(g_path, "+0 drop\n");
	wait_until(added + 0.75);
	TEST_CHECK("XInputGetState", "+0 drop then: the press keeps its release (B up after its hold)", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(added + 1.4);
	TEST_CHECK("XInputGetState", "the later step dropped: X not down at its time", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
	g_time.game_time = 0; /* the next level (level 5) begins */
	TEST_CHECK("XInputGetState", "the next level begins: the dropped tap of Y not made", read_state(pad) &&
		state_is(0, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "+0.4 tap a-button\n");
	wait_until(added + 0.15);
	append_file(g_path, "+0 pad 2 drop\n");
	wait_until(added + 0.6);
	TEST_CHECK("XInputGetState", "pad 2's drop leaves the first pad's steps: its tap of A at 0.4 s", read_state(pad) &&
		state_is(0, 0, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XGetDeviceChanges", "and the drop plugs no gamepad in",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
}

/* times from the moment the line is read */
static void test_from_now(HANDLE pad)
{
	double added = now();
	append_file(g_path, "+0.4 down dpad-left\n+0.8 up dpad-left\nnow press white-button 0.8\n+0.4 mark\n");
	wait_until(added + 0.25);
	TEST_CHECK("XInputGetState", "two lots of lines read together, the second begun with now: made at once, the first "
		"still to come", read_state(pad) && state_is(0, 5, 255, 0, 0, 0, 0));
	wait_until(added + 0.65);
	TEST_CHECK("XInputGetState", "the first lot at its own time (the pad left 0x04), the second still held",
		read_state(pad) && state_is(0x04, 5, 255, 0, 0, 0, 0));
	wait_until(added + 1.05);
	TEST_CHECK("XInputGetState", "the second's hold over, the first's not", read_state(pad) &&
		state_is(0x04, -1, 0, 0, 0, 0, 0));
	wait_until(added + 1.45);
	TEST_CHECK("XInputGetState", "and the first's over", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

/* the same with reads, ticks and a level's start after it */
static void test_now_and_more(HANDLE pad)
{
	double added = now();
	append_file(g_path, "+30 mark\nnow+2r tap x-button\n");
	wait_until(added + 0.3);
	bool waited = read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0) && read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0);
	TEST_CHECK("XInputGetState", "now+2r after a line half a minute away: X at the third read after the line was read",
		waited && read_state(pad) && state_is(0, 2, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "+30 mark\nnow+3t tap y-button\n");
	wait_until(added + 0.3);
	g_time.game_time += 2;
	waited = read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0);
	g_time.game_time += 1;
	TEST_CHECK("XInputGetState", "now+3t: Y at the third tick after it", waited && read_state(pad) &&
		state_is(0, 3, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	added = now();
	append_file(g_path, "+30 mark\nnow mark\nlevel tap b-button\n");
	wait_until(added + 0.3);
	g_time.active = false; /* this level ends */
	waited = read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0);
	g_time.game_time = 0;
	g_time.active = true; /* and the next begins */
	TEST_CHECK("XInputGetState", "now mark, then level: B at the next level's start", waited && read_state(pad) &&
		state_is(0, 1, 255, 0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "then up", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
}

int main()
{
	test_own_root();
	test_reading();
	test_port_before_start();
	test_claim_before_start();
	HANDLE pad = start_replay();
	test_steps(pad);
	pad = test_unplug(pad);
	test_taps(pad);
	test_times_in_reads(pad);
	test_followed_file(pad);
	test_second_pad(pad);
	test_levels(pad);
	test_ticks_replayed(pad);
	test_start_unseen(pad);
	test_after_opening_scene(pad);
	test_checkpoint(pad);
	test_drop(pad);
	test_from_now(pad);
	test_now_and_more(pad);
	screen_steps(g_path, pad);
	XInputClose(pad);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
