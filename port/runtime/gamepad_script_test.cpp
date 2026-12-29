/* port/runtime/gamepad_script_test.cpp: tests of the scripted gamepad
   (gamepad_script.c). The test is the game: it calls XInitDevices, opens the
   gamepads and reads them, and has a clock, screens and players of its own,
   which the script finds by the game's names for them. The script is a followed
   file, so each part adds its lines and reads what they press.

   Start at run_parts for the order of the tests. They share one replay.
   Its first steps are in g_script. Later tests add lines to the file.

   The test advances its own clock (test_clock.h) and reads the pad between
   timed steps. The script's thread and the test's thread run the due steps.
   Only the test's thread runs steps timed in reads, just before it reads
   the first pad. The test controls the read count by making each read itself.
   On Linux, HALO2_PORT_TEST_MODE set to "never" selects run_never, a
   separate run with a step that never comes. */

#include "test.h"
#include "test_root.h"
#include "test_clock.h"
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

/* the game declares the counter itself (physlib_processor_clock.cpp) */
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);

/* the game's time globals (include/main/globals.h). The script reads them through
   the game's own name for the pointer to them: the first byte (a level runs),
   the tick count at +8, and the ticks a second and the speed scale, from which
   it estimates how many ticks the game can have run */
s_game_time_globals *g_game_time_globals;
static s_game_time_globals g_time;

/* Checks the offsets of game_screens.h against the game's own headers while
   this file compiles. A false WHAT gives an array of a negative size, which is
   an error. X adds "&& the offset is right" for each window in
   PORT_GAME_WINDOWS, so the first check has no && before that list. */
#define HOLDS(name, what) typedef char holds_##name[(what) ? 1 : -1];
#define X(offset, member) && offsetof(c_window_manager, member) == offset
HOLDS(windows, sizeof(c_channel_window) + offsetof(c_window_manager, keyboard_window) == PORT_GAME_WINDOWS_SIZE PORT_GAME_WINDOWS(X))
#undef X
HOLDS(window, offsetof(c_channel_window, current) == PORT_GAME_WINDOW_SCREEN && offsetof(c_channel_window, next) == PORT_GAME_WINDOW_NEXT &&
	offsetof(c_channel_window, focus) == PORT_GAME_WINDOW_FOCUS)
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
static s_test_widget g_screen, g_dialog, g_list, g_item, g_pool, g_label, g_buttons[3];
static unsigned g_used;
enum
{
	WINDOW_SHARED = offsetof(c_window_manager, menu_windows[4]),
	WINDOW_FRONT = offsetof(c_window_manager, priority_dialog_window)
};

/* Sets up a screen in a window and puts the focus on row ROW of a list
   of ROWS records, or on the screen itself if ROW is zero. A screen
   number of zero clears the window. The transition flag used here marks
   the screen as closing: it is bit 1 of the short at
   PORT_GAME_WIDGET_MOVES, the upper half of the word written here. The
   script waits during either transition. The item names its record in the
   low half of a word. The 0xabcd in the upper half is filler that the
   script must ignore. */
static void show(unsigned window, s_test_widget *screen, unsigned number, bool closing, unsigned row, unsigned rows)
{
	*(unsigned *)(g_windows + window + PORT_GAME_WINDOW_SCREEN) = number ? (unsigned)screen : 0;
	*(unsigned *)(g_windows + window + PORT_GAME_WINDOW_FOCUS) = !number ? 0 : row ? (unsigned)&g_item : (unsigned)screen;
	screen->put(PORT_GAME_SCREEN_ID, number);
	screen->put(PORT_GAME_WIDGET_MOVES & ~3u, closing ? 2u << 16 : 0);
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

/* a screen of three buttons behind a label, open; its focus on button ROW */
static void show_buttons(unsigned number, unsigned row)
{
	show(WINDOW_SHARED, &g_screen, number, false, 0, 0);
	*(unsigned *)(g_windows + WINDOW_SHARED + PORT_GAME_WINDOW_FOCUS) = (unsigned)&g_buttons[row - 1];
	g_screen.put(PORT_GAME_WIDGET_CHILD, (unsigned)&g_label);
	g_label.put(PORT_GAME_WIDGET_NEXT, (unsigned)&g_buttons[0]);
	for (unsigned i = 0; i < 3; i++)
	{
		g_buttons[i].put(PORT_GAME_WIDGET_TYPE, PORT_GAME_TYPE_BUTTON);
		g_buttons[i].put(PORT_GAME_WIDGET_PARENT, (unsigned)&g_screen);
		g_buttons[i].put(PORT_GAME_WIDGET_NEXT, i < 2 ? (unsigned)&g_buttons[i + 1] : 0);
	}
}

/* As much room as test_root_marked has for the root and its marker. */
typedef char script_path[1200];

static bool join(script_path &path, const char *folder, const char *name)
{
	const unsigned long length = test_length(folder);
	if (length >= sizeof(path) || test_length(name) >= sizeof(path) - length)
		return false;
	test_copy(path, folder);
	test_copy(path + length, name);
	return true;
}

/* Return true if the whole text was written in one call. */
static bool write_with_flags(const char *path, const char *text, int flags)
{
	int fd = open(path, HOST_O_WRONLY | flags, 0644);
	if (fd < 0)
		return false;
	const unsigned int length = (unsigned int)test_length(text);
	bool ok = write(fd, text, length) == (int)length;
	close(fd);
	return ok;
}

static bool write_file(const char *path, const char *text)
{
	return write_with_flags(path, text, HOST_O_CREAT | HOST_O_TRUNC);
}

/* text added at the end of a file (a followed script) */
static bool append_file(const char *path, const char *text)
{
	return write_with_flags(path, text, HOST_O_APPEND);
}

/* the analog buttons, and the bits of the others */
enum { A, B, X, Y, BLACK, WHITE, LEFT_TRIGGER };
enum { UP = 0x01, DOWN = 0x02, LEFT = 0x04, RIGHT = 0x08, START = 0x10, LEFT_THUMB = 0x40 };

static __int64 g_start, g_frequency;

/* seconds since just before XInitDevices */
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

/* Whether the state that read_state took has exactly these values.
   ANALOG_INDEX is the one analog button that is down, or -1 for none. */
static bool state_is(unsigned short buttons, int analog_index, BYTE analog_value, short lx, short ly, short rx, short ry)
{
	for (int i = 0; i < 8; i++)
		if (g_state.Gamepad.bAnalogButtons[i] != (i == analog_index ? analog_value : 0))
			return false;
	return g_state.Gamepad.wButtons == buttons && g_state.Gamepad.sThumbLX == lx && g_state.Gamepad.sThumbLY == ly &&
		g_state.Gamepad.sThumbRX == rx && g_state.Gamepad.sThumbRY == ry;
}

/* one read of the game's, and what it has: nothing down, one analog button all
   the way down, or these bits and nothing else */
static bool nothing_down(HANDLE pad)
{
	return read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0);
}

static bool analog_down(HANDLE pad, int index)
{
	return read_state(pad) && state_is(0, index, 255, 0, 0, 0, 0);
}

static bool digital_down(HANDLE pad, unsigned short bits)
{
	return read_state(pad) && state_is(bits, -1, 0, 0, 0, 0, 0);
}

/* the script the replay checks follow (times in seconds and in the game's reads) */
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
	"+3r   tap y-button           # k+6: read 7, with black's release; up at 8\n"
	"+1r   tap x-button           # k+7, but waits for Y's release's read: read 9\n"
	"+0.4  down dpad-left         # 0.4 s after X was made\n"
	"+2r   up dpad-left           # two reads after that\n"
	"900   pad 2 mark             # names pad 2, so a claim skips its port (never made)\n";

/* a script with lines it cannot read among 16 good ones (19 steps). The good
   ones are: 1 press, 6 down, +1 release, 9 unplug, 10r tap, +2r press,
   3t pad 2 press, level mark, level2 pad 3 unplug, 4r pad 2 plug, now tap,
   now+0.5 tap, now+3r tap, now+2t pad 2 tap, maybe:9:3 tap and
   screen:0x9 focus 4. test_reading says what is wrong with the others */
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

/* static: a frame past 4 KB would call _chkstk, which this test does not link */
static script_path g_path, g_bad_path, g_missing;
static DWORD g_insertions, g_removals;

static bool script_paths(const char *root)
{
	if (!join(g_path, root, "/script.txt") || !join(g_bad_path, root, "/bad_script.txt") ||
		!join(g_missing, root, "/no_such_script.txt"))
		return false;
#ifndef __ELF__
	/* test.h's setenv must also fit the setting name and '='. */
	if (test_length(g_missing) + sizeof("HALO2_PORT_GAMEPAD_SCRIPT=") > 1200)
		return false;
#endif
	return true;
}

static void test_script_paths()
{
	static char folder[1200];
	test_fill(folder, 'a', sizeof(folder) - 1);
	TEST_CHECK("port_gamepad_script_check", "a script path too long for its buffer is refused", !script_paths(folder));
	folder[1100] = 0;
	TEST_CHECK("port_gamepad_script_check", "a long root leaves room for all three script names",
		script_paths(folder) && test_same(g_path + 1100, "/script.txt") && test_same(g_bad_path + 1100, "/bad_script.txt") &&
		test_same(g_missing + 1100, "/no_such_script.txt"));
}

/* the scripts written, and read without running */
static void test_reading()
{
	const char *root = getenv("HALO2_PORT_ROOT");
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
	TEST_CHECK("port_gamepad_script_check", "and so does a folder, which Linux opens like a file", port_gamepad_script_check(root) == -1);
}

/* the port the script will take, asked before it starts, as the window does (host_input.h). The answer is -1 when no
   script is named or its file cannot be opened, and a claim then gets the first port. Leaves g_path set as the script,
   and as a followed one, for start_replay */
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
	g_time.scale = 1.0f; /* the normal speed, which the script's estimate of ticks uses. These four bytes lie behind game_time and are no part of its count */
	QueryPerformanceFrequency(&g_frequency);
	test_clock_take(1); /* the script's thread, from here on */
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
	TEST_CHECK("XInputGetState", "before the first step: nothing pressed, sticks centred", nothing_down(pad));
	wait_until(0.6);
	TEST_CHECK("XInputGetState", "down a-button: analog button 0 at 255", analog_down(pad, A));
	wait_until(1.0);
	TEST_CHECK("XInputGetState", "an up and a down at one time: A up, the pad up (bit 0x01)", digital_down(pad, UP));
	wait_until(1.4);
	TEST_CHECK("XInputGetState", "press start-button: bit 0x10 with the pad up still held", digital_down(pad, UP | START));
	wait_until(1.8);
	TEST_CHECK("XInputGetState", "the press ends after its hold time", digital_down(pad, UP));
	wait_until(2.2);
	TEST_CHECK("XInputGetState", "+0.8 after the press: the left stick half right and fully down",
		read_state(pad) && state_is(UP, -1, 0, 16384, -32767, 0, 0));
	wait_until(2.6);
	TEST_CHECK("XInputGetState", "the right stick left and up, the left trigger half down (128)",
		read_state(pad) && state_is(UP, LEFT_TRIGGER, 128, 16384, -32767, -32767, 32767));
	wait_until(3.0);
	TEST_CHECK("XInputGetState", "release: every button up, the sticks centred", nothing_down(pad));
}

/* the pad taken out and put in again: closes the old handle and gives the game's handle of the new one */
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
		pad != NULL && analog_down(pad, B));
	wait_until(4.6);
	TEST_CHECK("XInputGetState", "after the press the gamepad stays, nothing pressed",
		nothing_down(pad));
	return pad;
}

/* the taps */
static void test_taps(HANDLE pad)
{
	wait_until(5.2);
	TEST_CHECK("XInputGetState", "tap x-button: down at the game's read (analog button 2 at 255)",
		analog_down(pad, X));
	wait_until(5.4);
	TEST_CHECK("XInputGetState", "and up at the next read", nothing_down(pad));
	wait_until(6.2);
	TEST_CHECK("XInputGetState", "tap dpad-down with no read for 0.6 s: still down at the late read (bit 0x02)",
		digital_down(pad, DOWN));
	wait_until(6.4);
	TEST_CHECK("XInputGetState", "and up at the next", nothing_down(pad));
	wait_until(7.2);
	TEST_CHECK("XInputGetState", "tap a-button, then b-button before A is read: A alone at the read",
		analog_down(pad, A));
	wait_until(7.4);
	TEST_CHECK("XInputGetState", "then A up, B not yet (it waits for this read of the release)",
		nothing_down(pad));
	wait_until(7.6);
	TEST_CHECK("XInputGetState", "then B down", analog_down(pad, B));
	wait_until(7.8);
	TEST_CHECK("XInputGetState", "and B up: each tap one press", nothing_down(pad));
}

/* times in reads: every read here is one the script counts */
static void test_times_in_reads(HANDLE pad)
{
	wait_until(8.2);
	bool white = true;
	for (int i = 1; i <= 2; i++)
		white = white && analog_down(pad, WHITE);
	TEST_CHECK("XInputGetState", "down white-button at 8.0 s, up +2r: down at the next two reads", white);
	TEST_CHECK("XInputGetState", "and up at the third", nothing_down(pad));
	bool black = true;
	for (int i = 4; i <= 6; i++)
		black = black && analog_down(pad, BLACK);
	TEST_CHECK("XInputGetState", "press black-button 3r one read later: down at exactly three reads", black);
	TEST_CHECK("XInputGetState", "then up, and the tap of Y three reads after the press seen with it",
		analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "the tap seen by that one read: Y up at the next",
		nothing_down(pad));
	double before_x = now();
	TEST_CHECK("XInputGetState", "a tap one read after another: X at the read after the release's (two reads on)",
		analog_down(pad, X));
	TEST_CHECK("XInputGetState", "and up at the next", nothing_down(pad));
	wait_until(before_x + 0.2);
	TEST_CHECK("XInputGetState", "+0.4 s after the tap of X: not yet at 0.2 s", nothing_down(pad));
	wait_until(before_x + 0.6);
	TEST_CHECK("XInputGetState", "and the pad left down (bit 0x04) at 0.6 s", digital_down(pad, LEFT));
	TEST_CHECK("XInputGetState", "+2r after a step in seconds: counted from the reads when it was made (still down)",
		digital_down(pad, LEFT));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
}

/* Adds TEXT to the followed script and waits until DELAY seconds after the
   moment just before that. Returns that moment, for checks that need a
   second deadline. */
static double append_and_wait(const char *text, double delay)
{
	const double added = now();
	append_file(g_path, text);
	wait_until(added + delay);
	return added;
}

/* the followed file: lines added while it runs */
static void test_followed_file(HANDLE pad)
{
	double added = now();
	bool appended = append_file(g_path, "+0.4 down dpad-right\n");
	wait_until(added + 0.2);
	TEST_CHECK("XInputGetState", "followed: a line added to the file, +0.4 counted from when it was read: not yet at 0.2 s",
		appended && nothing_down(pad));
	wait_until(added + 0.7);
	TEST_CHECK("XInputGetState", "and the pad right down (bit 0x08) at 0.7 s", digital_down(pad, RIGHT));
	added = append_and_wait("+0 tap left-thumb", 0.3);
	TEST_CHECK("XInputGetState", "a line without its end of line is not read yet",
		digital_down(pad, RIGHT));
	append_file(g_path, "   # its end comes\n");
	wait_until(added + 0.6);
	TEST_CHECK("XInputGetState", "with its end: +0 tap at once (left thumb 0x40, seen once)",
		digital_down(pad, RIGHT | LEFT_THUMB));
	TEST_CHECK("XInputGetState", "and up at the next read", digital_down(pad, RIGHT));
	append_and_wait("1.0 up dpad-right   # long passed\n+0r tap start-button\n", 0.3);
	TEST_CHECK("XInputGetState", "a time that has passed is made at once, and +0r tap at the next read (start 0x10)",
		digital_down(pad, START));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	TEST_CHECK("XGetDeviceChanges", "no other change of the gamepad's port",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
}

/* a press just after a tap of the same button: the game reads the tap, its
   release and then the press, which has its whole hold. A press of another
   button does not wait */
static void test_press_after_tap(HANDLE pad)
{
	append_and_wait("+0r tap b-button\n+1r press b-button 3r\n", 0.3);
	TEST_CHECK("XInputGetState", "a tap of B, and a press of it one read later: B at the first read", analog_down(pad, B));
	TEST_CHECK("XInputGetState", "up at the second, the tap's release", nothing_down(pad));
	bool held = true;
	for (int i = 3; i <= 5; i++)
		held = held && analog_down(pad, B);
	TEST_CHECK("XInputGetState", "then the press, down at its three reads", held);
	TEST_CHECK("XInputGetState", "and up", nothing_down(pad));
	append_and_wait("+0 tap x-button\n+0.1 press x-button 0.6\n", 1.0);
	TEST_CHECK("XInputGetState", "the same in seconds, with no read before the press's end: X at the first read", analog_down(pad, X));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	double pressed = now();
	wait_until(pressed + 0.3);
	TEST_CHECK("XInputGetState", "0.3 s later the press, which lasts 0.6 s", analog_down(pad, X));
	wait_until(pressed + 0.9);
	TEST_CHECK("XInputGetState", "and up at 0.9 s", nothing_down(pad));
	append_and_wait("+0r tap a-button\n+1r press y-button 1r\n", 0.3);
	TEST_CHECK("XInputGetState", "a tap of A, and a press of Y one read later: A", analog_down(pad, A));
	TEST_CHECK("XInputGetState", "and Y at the next read", analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
}

/* The tap of B waits for A's release. The press of X due with B waits too. */
static void test_delayed_group(HANDLE pad)
{
	append_and_wait("+0r tap a-button\n+1r tap b-button\n+0r press x-button 2r\n", 0.3);
	TEST_CHECK("XInputGetState", "A alone, then its release", analog_down(pad, A) && nothing_down(pad));
	TEST_CHECK("XInputGetState", "the delayed tap and press start together",
		read_state(pad) && g_state.Gamepad.bAnalogButtons[B] == 255 && g_state.Gamepad.bAnalogButtons[X] == 255);
	TEST_CHECK("XInputGetState", "X keeps its second read after B goes up", analog_down(pad, X));
	TEST_CHECK("XInputGetState", "then X goes up", nothing_down(pad));
}

/* Checks that a script's gamepad plays on while another program is in front of the game's window. The window then says that
   the player is away from every port but its own (window_player.c). 13 has the bits of ports 0, 2 and 3, and 0 says that the
   player is back. Nobody is away from a script's gamepad, so it keeps its held button and its unread tap. */
static void test_other_program_in_front(HANDLE pad)
{
	append_and_wait("+0 down a-button\n+0 tap b-button\n", 0.3);
	port_gamepad_away(13);
	port_gamepad_away(0);
	TEST_CHECK("port_gamepad_away", "a script's button that is held, and its tap that the game has not read, are the game's all the same",
		read_state(pad) && g_state.Gamepad.bAnalogButtons[A] && g_state.Gamepad.bAnalogButtons[B]);
	TEST_CHECK("port_gamepad_away", "and the button stays down", analog_down(pad, A));
	append_and_wait("+0 up a-button\n", 0.3);
	TEST_CHECK("XInputGetState", "until the script lets it go", nothing_down(pad));
}

/* a second pad: out until its first step */
static void test_second_pad(HANDLE pad)
{
	append_and_wait("+0 pad 2 tap a-button\n", 0.3);
	TEST_CHECK("XGetDeviceChanges", "pad 2's first step plugs a gamepad into the second port (an insertion there alone)",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 2 && g_removals == 0);
	TEST_CHECK("port_gamepad_script_ports", "once started: the first port and pad 2's", port_gamepad_script_ports() == 3);
	HANDLE pad2 = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "pad 2's tap: A down on the second port", pad2 != NULL && analog_down(pad2, A));
	TEST_CHECK("XInputGetState", "the first pad untouched", nothing_down(pad));
	TEST_CHECK("XInputGetState", "and pad 2's A up at its next read", nothing_down(pad2));
	append_and_wait("+0 tap b-button\n+0 pad 2 tap x-button\n", 0.3);
	TEST_CHECK("XInputGetState", "taps at one time on two pads: B on the first", analog_down(pad, B));
	TEST_CHECK("XInputGetState", "and X on the second", analog_down(pad2, X));
	TEST_CHECK("XInputGetState", "each up at its own pad's next read", nothing_down(pad) && nothing_down(pad2));
	append_and_wait("+0 pad 2 unplug\n", 0.3);
	TEST_CHECK("XGetDeviceChanges", "pad 2's unplug: a removal of the second port alone",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 0 && g_removals == 2);
	XInputClose(pad2);
}

/* pad 2 taken out before the game has read its tap: the steps after that do not
   wait for the read, which cannot come */
static void test_tap_unplugged(HANDLE pad)
{
	append_and_wait("+0 pad 2 plug\n+0.2 pad 2 tap a-button\n+0.2 pad 2 unplug\n+0.1 pad 2 tap b-button\n+0 tap y-button\n", 0.8);
	TEST_CHECK("XInputGetState", "pad 2 is taken out with a tap unread, and tapped again: the first pad's Y all the same", analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	TEST_CHECK("XGetDeviceChanges", "of pad 2 the game sees that it is out", XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) &&
		g_insertions == 0 && g_removals == 2);
}

/* the game's ticks and levels; the reads let the script look at the game's tick just before each of them */
static void test_levels(HANDLE pad)
{
	g_time.game_time = 0;
	g_time.active = true; /* level 1 begins */
	TEST_CHECK("XInputGetState", "a level begins: nothing pressed", nothing_down(pad));
	append_and_wait("level mark\n+3t tap y-button\nlevel1 tap dpad-up\n", 0.3);
	TEST_CHECK("XInputGetState", "level1, which has begun: its tap made at once (pad up 0x01)", digital_down(pad, UP));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	g_time.game_time = 40;
	TEST_CHECK("XInputGetState", "40 ticks into level 1: the next level's steps wait", nothing_down(pad));
	g_time.active = false; /* level 1 ends */
	TEST_CHECK("XInputGetState", "between levels: nothing", nothing_down(pad));
	g_time.game_time = 0;
	g_time.active = true; /* level 2 begins */
	TEST_CHECK("XInputGetState", "level 2's start: the mark made, the tap not yet", nothing_down(pad));
	g_time.game_time = 2;
	TEST_CHECK("XInputGetState", "level 2's tick 2: not yet", nothing_down(pad));
	g_time.game_time = 3;
	TEST_CHECK("XInputGetState", "+3t after the level's mark: Y down at its tick 3", analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
}

/* Checks that ticks played again after a restore count toward a delay
   in ticks. The test starts far enough into the level that the earlier
   tick still counts as a restored state on any host. It is past both
   the level's first ticks and the few ticks between checks. */
static void test_ticks_replayed(HANDLE pad)
{
	g_time.game_time = 1000;
	TEST_CHECK("XInputGetState", "level 2's tick 1,000: nothing", nothing_down(pad));
	append_and_wait("+5t tap a-button\n", 0.3);
	g_time.game_time = 1003;
	TEST_CHECK("XInputGetState", "+5t: three ticks on, not yet", nothing_down(pad));
	g_time.game_time = 1001;
	TEST_CHECK("XInputGetState", "the level back at an earlier tick (a restored state, no new level): not yet",
		nothing_down(pad));
	g_time.game_time = 1002;
	TEST_CHECK("XInputGetState", "four ticks counted: not yet", nothing_down(pad));
	g_time.game_time = 1003;
	TEST_CHECK("XInputGetState", "the fifth tick counted, a replayed one: A down", analog_down(pad, A));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
}

/* a level whose start came between two looks, the last one's end with it: the first byte never seen clear, the tick
   count back to the few ticks the game runs between two looks */
static void test_start_unseen(HANDLE pad)
{
	append_and_wait("level tap x-button\n", 0.3);
	TEST_CHECK("XInputGetState", "a step at the next level: not yet", nothing_down(pad));
	g_time.game_time = 2; /* level 3 begins, level 2's end not seen */
	TEST_CHECK("XInputGetState", "the tick count back to 2 from 1,003 with the byte set throughout: level 3, X down",
		analog_down(pad, X));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	g_time.game_time = 2000;
	TEST_CHECK("XInputGetState", "level 3's tick 2,000: nothing", nothing_down(pad));
}

/* the play's start after an opening scene: the game restores the state the level's script saved at its first ticks,
   so the tick count goes back into them with the byte set throughout. It counts as the next level, and a step in
   ticks after its mark counts from that level's tick 0 */
static void test_after_opening_scene(HANDLE pad)
{
	append_and_wait("level mark\n+11t tap y-button\n", 0.3);
	TEST_CHECK("XInputGetState", "a mark at the next level and a tap 11 ticks after it: not yet", nothing_down(pad));
	g_time.game_time = 9; /* the state saved at the level's start restored */
	TEST_CHECK("XInputGetState", "the tick count back to 9 from 2,000 (a level's first ticks): level 4, its mark "
		"made, the tap not yet", nothing_down(pad));
	g_time.game_time = 10;
	TEST_CHECK("XInputGetState", "level 4's tick 10: not yet", nothing_down(pad));
	g_time.game_time = 11;
	TEST_CHECK("XInputGetState", "+11t after the mark: Y down at the play's tick 11, not 11 ticks after the restore",
		analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	g_time.game_time = 2000;
	TEST_CHECK("XInputGetState", "level 4's tick 2,000: nothing", nothing_down(pad));
}

/* a later saved state restored (a checkpoint): far past a level's first ticks on any host, so no new level */
static void test_checkpoint(HANDLE pad)
{
	append_and_wait("level tap y-button\n", 0.3);
	g_time.game_time = 600; /* a state restored, 1,400 ticks back */
	TEST_CHECK("XInputGetState", "the tick count back to 600 from 2,000, past a level's first ticks: no new level, Y "
		"not down", nothing_down(pad));
	wait_until(now() + 0.2);
	TEST_CHECK("XInputGetState", "nor at the script thread's later looks", nothing_down(pad));
}

/* Checks that drop cancels a pad's pending steps but keeps the release
   of a press already under way. A drop on another pad leaves these steps
   alone. The "level tap y-button" from test_checkpoint is still waiting
   for the next level when this test starts. */
static void test_drop(HANDLE pad)
{
	double added = append_and_wait("+0 press b-button 0.5\n+1.0 down x-button\n", 0.25);
	TEST_CHECK("XInputGetState", "a press held while a later step and a step at the next level wait: B down",
		analog_down(pad, B));
	append_file(g_path, "+0 drop\n");
	wait_until(added + 0.75);
	TEST_CHECK("XInputGetState", "+0 drop then: the press keeps its release (B up after its hold)", nothing_down(pad));
	wait_until(added + 1.4);
	TEST_CHECK("XInputGetState", "the later step dropped: X not down at its time", nothing_down(pad));
	g_time.game_time = 0; /* the next level (level 5) begins */
	TEST_CHECK("XInputGetState", "the next level begins: the dropped tap of Y not made", nothing_down(pad));
	added = append_and_wait("+0.4 tap a-button\n", 0.15);
	append_file(g_path, "+0 pad 2 drop\n");
	wait_until(added + 0.6);
	TEST_CHECK("XInputGetState", "pad 2's drop leaves the first pad's steps: its tap of A at 0.4 s", analog_down(pad, A));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	TEST_CHECK("XGetDeviceChanges", "and the drop plugs no gamepad in",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
}

/* times from the moment the line is read */
static void test_from_now(HANDLE pad)
{
	double added = append_and_wait("+0.4 down dpad-left\n+0.8 up dpad-left\nnow press white-button 0.8\n+0.4 mark\n", 0.25);
	TEST_CHECK("XInputGetState", "two lots of lines read together, the second begun with now: made at once, the first "
		"still to come", analog_down(pad, WHITE));
	wait_until(added + 0.65);
	TEST_CHECK("XInputGetState", "the first lot at its own time (the pad left 0x04), the second still held",
		read_state(pad) && state_is(LEFT, WHITE, 255, 0, 0, 0, 0));
	wait_until(added + 1.05);
	TEST_CHECK("XInputGetState", "the second's hold over, the first's not", digital_down(pad, LEFT));
	wait_until(added + 1.45);
	TEST_CHECK("XInputGetState", "and the first's over", nothing_down(pad));
}

/* the same with reads, ticks and a level's start after it */
static void test_now_and_more(HANDLE pad)
{
	append_and_wait("+30 mark\nnow+2r tap x-button\n", 0.3);
	bool waited = nothing_down(pad) && nothing_down(pad);
	TEST_CHECK("XInputGetState", "now+2r after a line half a minute away: X at the third read after the line was read",
		waited && analog_down(pad, X));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	append_and_wait("+30 mark\nnow+3t tap y-button\n", 0.3);
	g_time.game_time += 2;
	waited = nothing_down(pad);
	g_time.game_time += 1;
	TEST_CHECK("XInputGetState", "now+3t: Y at the third tick after it", waited && analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	append_and_wait("+30 mark\nnow mark\nlevel tap b-button\n", 0.3);
	g_time.active = false; /* this level ends */
	waited = nothing_down(pad);
	g_time.game_time = 0;
	g_time.active = true; /* and the next begins */
	TEST_CHECK("XInputGetState", "now mark, then level: B at the next level's start", waited && analog_down(pad, B));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
}

/* the steps that wait for a screen, a row of its list or players */
static void test_screens(HANDLE pad)
{
	/* The script finds the window manager by a weak name. If that were no longer the game's name, the script would still
	   link but would never see a screen. (volatile, since the compiler takes two names for two places) */
	void *volatile game = (void *)&g_window_manager;
	TEST_CHECK("port_gamepad_script_check", "the script's window manager is the game's by its name of today", game == (void *)g_windows);
	append_and_wait("screen:0x9 tap start-button\nscreen:0xa focus 2\nscreen:0xa:2 tap a-button\nmaybe:0x14 tap b-button\n"
		"screen:6 press x-button 2r\nplayers:2 tap y-button\n", 0.3);
	TEST_CHECK("XInputGetState", "a tap for a screen: not while no screen is there", nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 9, true, 0, 0);
	TEST_CHECK("XInputGetState", "nor while the screen closes", nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 9, false, 0, 0);
	port_gamepad_film(1);
	TEST_CHECK("XInputGetState", "nor while a film plays in front of it", nothing_down(pad));
	port_gamepad_film(0);
	TEST_CHECK("XInputGetState", "at the first read after: start down (0x10)", digital_down(pad, START));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 0xa, false, 1, 1);
	TEST_CHECK("XInputGetState", "a focus on row 2 of a list of one: nothing, the row is not there", nothing_down(pad) && nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 0xa, false, 3, 3);
	TEST_CHECK("XInputGetState", "from row 3 of 3: the direction pad up", digital_down(pad, UP));
	show(WINDOW_SHARED, &g_screen, 0xa, false, 1, 3);
	TEST_CHECK("XInputGetState", "then its release", nothing_down(pad));
	TEST_CHECK("XInputGetState", "from row 1, where the game put it: down", digital_down(pad, DOWN));
	show(WINDOW_SHARED, &g_screen, 0xa, false, 2, 3);
	TEST_CHECK("XInputGetState", "and its release", nothing_down(pad));
	TEST_CHECK("XInputGetState", "row 2 has the focus: the next line's A", analog_down(pad, A));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 6, false, 0, 0);
	bool waited = analog_down(pad, X) && analog_down(pad, X);
	TEST_CHECK("XInputGetState", "screen 6 with no screen 0x14 before it: that line's B passed over, X down for two reads", waited);
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	g_players = 1;
	TEST_CHECK("XInputGetState", "a line for two players, one there: nothing", nothing_down(pad) && nothing_down(pad));
	g_players = 2;
	TEST_CHECK("XInputGetState", "the second comes: Y", analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 0x14, false, 0, 0);
	append_and_wait("maybe:0x14 tap b-button\nscreen:0x6 tap x-button\n+2r mark\nscreen:0x6 tap a-button\n", 0.3);
	TEST_CHECK("XInputGetState", "screen 0x14 there this time: its B", analog_down(pad, B));
	TEST_CHECK("XInputGetState", "then up, and nothing more on that screen", nothing_down(pad) && nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 6, false, 0, 0);
	TEST_CHECK("XInputGetState", "and X on the next", analog_down(pad, X));
	show(WINDOW_FRONT, &g_dialog, 7, false, 0, 0);
	TEST_CHECK("XInputGetState", "a dialog in front of a screen: the screen's line waits", nothing_down(pad) && nothing_down(pad) && nothing_down(pad));
	show(WINDOW_FRONT, &g_dialog, 0, false, 0, 0);
	*(unsigned *)(g_windows + WINDOW_FRONT + PORT_GAME_WINDOW_NEXT) = (unsigned)&g_dialog;
	TEST_CHECK("XInputGetState", "and while another is on its way there", nothing_down(pad));
	*(unsigned *)(g_windows + WINDOW_FRONT + PORT_GAME_WINDOW_NEXT) = 0;
	TEST_CHECK("XInputGetState", "with nothing in front of it: A", analog_down(pad, A));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	append_and_wait("screen:6 tap a-button\n+0r tap b-button\n", 0.3);
	const DWORD before = g_state.port_change_count;
	TEST_CHECK("XInputGetState", "a screen tap and a tap at +0r arrive in one state",
		read_state(pad) && g_state.port_change_count == before + 1 &&
		g_state.Gamepad.bAnalogButtons[A] == 255 && g_state.Gamepad.bAnalogButtons[B] == 255);
	TEST_CHECK("XInputGetState", "both up at the next read and neither tapped again", nothing_down(pad) && nothing_down(pad));
}

/* a screen with buttons and no list: a button's row is its place among them */
static void test_buttons(HANDLE pad)
{
	double added = now();
	show_buttons(9, 1);
	append_file(g_path, "screen:0x9:2 tap x-button\nscreen:0x9 focus 3\nscreen:0x9:3 tap a-button\n");
	wait_until(added + 0.3);
	TEST_CHECK("XInputGetState", "a line for the second button, the focus on the first: nothing", nothing_down(pad) && nothing_down(pad));
	show_buttons(9, 2);
	TEST_CHECK("XInputGetState", "the focus on the second: X", analog_down(pad, X));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	TEST_CHECK("XInputGetState", "a focus on the third: the direction pad down", digital_down(pad, DOWN));
	show_buttons(9, 3);
	TEST_CHECK("XInputGetState", "then its release", nothing_down(pad));
	TEST_CHECK("XInputGetState", "the third has the focus: the next line's A", analog_down(pad, A));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
	show(WINDOW_SHARED, &g_screen, 6, false, 0, 0);
}

/* a maybe passed over, and a line that counts its time from it. (Screen 6 is
   in front) */
static void test_after_passed_over(HANDLE pad)
{
	append_and_wait("maybe:0x14 tap b-button\n+2r tap y-button\nscreen:0x6 tap x-button\n", 0.3);
	TEST_CHECK("XInputGetState", "a line passed over, and +2r after it: not at the next two reads", nothing_down(pad) && nothing_down(pad));
	TEST_CHECK("XInputGetState", "at the third: Y", analog_down(pad, Y));
	TEST_CHECK("XInputGetState", "then up, and the line after that goes on: X", nothing_down(pad) && analog_down(pad, X));
	TEST_CHECK("XInputGetState", "then up", nothing_down(pad));
}

#ifdef __ELF__
/* a run of its own, not followed: a step that never comes. The script's thread
   sleeps meanwhile. (clock: the processor time of the program, in millionths of
   a second) */
extern "C" long __cdecl clock(void);
static int run_never()
{
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	write_file(g_path, "0 mark\n+inf mark\n");
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", g_path, 1);
	XInitDevices(1, device_types);
	const long before = clock();
	Sleep(1000);
	const long used = clock() - before;
	TEST_CHECK("XInitDevices", "a step that never comes: the script's thread sleeps, under a tenth of the time at work", used < 100000);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
#endif

/* the first run's parts, each going on from where the one before left the game.
   (Not inlined: test_own_root's buffers leave main no room for them below the
   4 KB of a frame that calls _chkstk) */
static __declspec(noinline) void run_parts()
{
	test_reading();
	test_port_before_start();
	test_claim_before_start();
	HANDLE pad = start_replay();
	test_steps(pad);
	pad = test_unplug(pad);
	test_taps(pad);
	test_times_in_reads(pad);
	test_followed_file(pad);
	test_press_after_tap(pad);
	test_delayed_group(pad);
	test_other_program_in_front(pad);
	test_second_pad(pad);
	test_tap_unplugged(pad);
	test_levels(pad);
	test_ticks_replayed(pad);
	test_start_unseen(pad);
	test_after_opening_scene(pad);
	test_checkpoint(pad);
	test_drop(pad);
	test_from_now(pad);
	test_now_and_more(pad);
	test_screens(pad);
	test_buttons(pad);
	test_after_passed_over(pad);
	XInputClose(pad);
}

int main()
{
	test_own_root();
	test_script_paths();
	if (!script_paths(getenv("HALO2_PORT_ROOT")))
	{
		TEST_CHECK("port_gamepad_script_check", "the script paths fit under HALO2_PORT_ROOT", false);
		printf("done with failures\n");
		return 1;
	}
#ifdef __ELF__
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (mode && test_same(mode, "never"))
		return run_never();
#endif
	run_parts();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
