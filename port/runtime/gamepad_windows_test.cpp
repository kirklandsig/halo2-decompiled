/* port/runtime/gamepad_windows_test.cpp: tests of the Windows gamepad
   backend (gamepad_windows.c and the readers beside it) through the game's
   declarations, as a Windows program (port/runtime/test.py --windows --wine).
   No real gamepad is needed: the backend is given a stand-in for the system's
   gamepad library (HALO2_PORT_GAMEPAD_LIBRARY), whose gamepads the test plugs
   in, moves and unplugs, and which records what the backend asks of it.

   This one file makes both sides. Built with PORT_FAKE_GAMEPAD_LIBRARY it is
   the stand-in library (windows_tests.py links it as port_fake_gamepads.dll, beside
   the test program, with its calls exported under the system's names); built
   without, it is the test. Its parts:

     gamepad_windows_test_pads.h         the records both sides share, but for
                                         fake_gamepad, which is below
     gamepad_windows_test_library.h      the stand-in library
     gamepad_windows_test_ends.h         the motors as the program ends
     gamepad_windows_test_joypads.h      pads read by the joystick calls
     gamepad_windows_test_playstation.h  PlayStation pads, by their reports
     gamepad_windows_test_switch.h       Switch Pro Controllers, the same
     gamepad_windows_test_halves.h       gamepads in two halves, the same

   HALO2_PORT_TEST_MODE selects a test mode from the table above main.
   windows_tests.py sets the environment for each run. An empty or
   unset mode runs the library gamepad tests. */

/* ---- what both sides share: the gamepads of the gamepad library ---- */

/* one gamepad as the test sets it and the library shows it */
struct fake_gamepad
{
	/* set by the test */
	volatile long plugged_in;
	volatile unsigned short buttons;
	volatile unsigned char left_trigger;
	volatile unsigned char right_trigger;
	volatile short left_x;
	volatile short left_y;
	volatile short right_x;
	volatile short right_y;
	/* kept by the library: the motor speeds last sent, and how often the
	   backend asked for the state and sent speeds */
	volatile unsigned short motor_left;
	volatile unsigned short motor_right;
	volatile long state_calls;
	volatile long motor_calls;
};

/* the library's button bits (PORT_WINPAD_* in gamepad_windows.h) */
enum
{
	FAKE_UP = 0x0001, FAKE_DOWN = 0x0002, FAKE_LEFT = 0x0004, FAKE_RIGHT = 0x0008,
	FAKE_START = 0x0010, FAKE_BACK = 0x0020, FAKE_LEFT_THUMB = 0x0040, FAKE_RIGHT_THUMB = 0x0080,
	FAKE_LEFT_BUMPER = 0x0100, FAKE_RIGHT_BUMPER = 0x0200,
	FAKE_A = 0x1000, FAKE_B = 0x2000, FAKE_X = 0x4000, FAKE_Y = 0x8000
};

#include "gamepad_windows_test_pads.h"

#ifdef PORT_FAKE_GAMEPAD_LIBRARY
#include "gamepad_windows_test_library.h"
#else

#include "test.h"
#include "test_root.h"
#include "test_clock.h"
#include "host_input.h"
#include "stick_reach.h"

/* the host's own calls (kernel32.dll and the C library; none is a name
   the game uses). The first two are imported as the backend imports them;
   the third is bound by its plain name, as windows_tests.py's import
   libraries give calls outside their lists of argument sizes. */
extern "C" __declspec(dllimport) void *__stdcall LoadLibraryA(const char *name);
extern "C" __declspec(dllimport) void *__stdcall GetProcAddress(void *library, const char *name);
extern "C" void *__stdcall GetModuleHandleA(const char *name) __asm__("_GetModuleHandleA");
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl _flushall(void);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" unsigned long __cdecl _beginthread(void (__cdecl *function)(void *), unsigned stack, void *data);

#define FAKE_LIBRARY "port_fake_gamepads.dll"

static fake_gamepad *g_fake;

static XDEVICE_PREALLOC_TYPE g_device_types[] =
{
	{ XDEVICE_TYPE_GAMEPAD, 4 },
	{ XDEVICE_TYPE_VOICE_MICROPHONE, 4 },
	{ XDEVICE_TYPE_VOICE_HEADPHONE, 4 }
};

/* What has to happen is waited for this long, in milliseconds: a wait ends when
   it has happened, and only a test that stands still comes to the end of the time */
enum { TEST_STANDS_STILL = 60000 };

/* Collects insertions and removals in *seen_in and *seen_out until all
   requested port bits appear or the time runs out. With both requested
   masks zero, watches for the full interval. */
static void wait_for_changes(DWORD wanted_in, DWORD wanted_out, DWORD milliseconds, DWORD *seen_in, DWORD *seen_out)
{
	DWORD start = GetTickCount();
	*seen_in = 0;
	*seen_out = 0;
	for (;;)
	{
		DWORD insertions = 0, removals = 0;
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
		{
			*seen_in |= insertions;
			*seen_out |= removals;
		}
		if (((*seen_in & wanted_in) == wanted_in && (*seen_out & wanted_out) == wanted_out && (wanted_in | wanted_out)) ||
			GetTickCount() - start >= milliseconds)
			return;
		Sleep(10);
	}
}

/* Returns true if the combined insertion mask is exactly WANTED_IN and
   no gamepad leaves. Waits up to TEST_STANDS_STILL milliseconds for the
   requested insertions, then watches for another MILLISECONDS. With an
   empty mask it watches only for MILLISECONDS. */
static bool just_these_come(DWORD wanted_in, DWORD milliseconds)
{
	DWORD seen_in = 0, seen_out = 0, later_in, later_out;
	if (wanted_in)
		wait_for_changes(wanted_in, 0, TEST_STANDS_STILL, &seen_in, &seen_out);
	wait_for_changes(0, 0, milliseconds, &later_in, &later_out);
	return (seen_in | later_in) == wanted_in && (seen_out | later_out) == 0;
}

enum { PAST_A_SEARCH_MS = 1800 };        /* longer than from one search for new gamepads to the next, a second */

/* whether no port gets or loses a gamepad in so long */
static bool nothing_changes(DWORD milliseconds)
{
	return just_these_come(0, milliseconds);
}

/* whether the ports of these bits, and no others, get and lose a gamepad */
static bool changes_are(DWORD wanted_in, DWORD wanted_out)
{
	DWORD seen_in, seen_out;
	wait_for_changes(wanted_in, wanted_out, TEST_STANDS_STILL, &seen_in, &seen_out);
	return seen_in == wanted_in && seen_out == wanted_out;
}

/* the gamepad in one of the game's ports, from 0 on, or NULL */
static HANDLE open_port(DWORD port)
{
	return XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
}

static XINPUT_STATE g_state;

static bool read_state(HANDLE pad)
{
	test_fill(&g_state, 0, sizeof(g_state));
	return SUCCEEDED(XInputGetState(pad, &g_state));
}

/* Two steps of the backend that the test takes itself: read each library or
   joystick pad that has a port or waits for one, and send pending reports. */
extern "C" void __cdecl port_winpad_read_all(void);
extern "C" void __cdecl port_report_pads_send(void);

/* Has the backend read the pads now, then reads the state as the game does.
   Returns true if the game's read succeeds. This is for checks that move a
   stick through every position. The game's read itself must never poll a
   driver. */
static bool sample_and_read(HANDLE pad)
{
	port_winpad_read_all();
	return read_state(pad);
}

/* Returns true if the state last read has exactly these digital buttons, one
   analog button at a value and the others at 0 (index -1: all eight at 0).
   The digital bits are up 1, down 2, left 4, right 8, start 0x10, back 0x20,
   left stick press 0x40 and right stick press 0x80. The analog indices 0 to 7
   are A, B, X, Y, black, white, left trigger and right trigger. */
static bool buttons_are(unsigned short digital, int analog_index, BYTE analog_value)
{
	if (g_state.Gamepad.wButtons != digital)
		return false;
	for (int i = 0; i < 8; i++)
		if (g_state.Gamepad.bAnalogButtons[i] != (i == analog_index ? analog_value : 0))
			return false;
	return true;
}

/* whether the game's next read has a press of A and those after it have none:
   the press was over before the pad had a port */
static bool one_press_is_read(HANDLE pad)
{
	const bool down = pad && read_state(pad) && buttons_are(0, 0, 0xff);
	const bool up = down && read_state(pad) && buttons_are(0, -1, 0);
	return up && read_state(pad) && buttons_are(0, -1, 0);
}

static void set_buttons(int number, unsigned short buttons)
{
	g_fake[number].buttons = buttons;
}

/* Asks for motor speeds through the game's call. The status starts as a number
   other than ERROR_SUCCESS, so a caller can tell that the call set it. */
static void rumble(HANDLE pad, WORD left, WORD right, XINPUT_FEEDBACK *feedback)
{
	test_fill(feedback, 0, sizeof(*feedback));
	feedback->Header.dwStatus = 0x12345678;
	feedback->Rumble.wLeftMotorSpeed = left;
	feedback->Rumble.wRightMotorSpeed = right;
	XInputSetState(pad, feedback);
}

/* waits until a stand-in gamepad's motors are at the speeds */
static bool motors_reach(int number, WORD left, WORD right)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < TEST_STANDS_STILL)
	{
		if (g_fake[number].motor_left == left && g_fake[number].motor_right == right)
			return true;
		Sleep(2);
	}
	return g_fake[number].motor_left == left && g_fake[number].motor_right == right;
}

/* Prints the final result of this test mode. Returns 0 if all checks
   pass and 1 if any check fails. */
static int test_done()
{
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* Returns the value the game should read for a trigger at PLACE, 0 to 255.
   The runtime takes 30 and less as let go and gives 0
   (PORT_INPUT_TRIGGER_REST in input_presses.h). */
static int trigger_place(long place)
{
	return place > 30 ? (int)place : 0;
}

/* Compare the game's four stick values against an exact expectation. */
static bool stick_values_are(short left_x, short left_y, short right_x, short right_y)
{
	return g_state.Gamepad.sThumbLX == left_x && g_state.Gamepad.sThumbLY == left_y && g_state.Gamepad.sThumbRX == right_x &&
		g_state.Gamepad.sThumbRY == right_y;
}

/* whether the game reads the sticks at these places of the pad, with the reach that input.c gives a real one */
static bool sticks_are(int lx, int ly, int rx, int ry)
{
	short left_x = (short)lx, left_y = (short)ly, right_x = (short)rx, right_y = (short)ry;
	port_stick_reach(&left_x, &left_y);
	port_stick_reach(&right_x, &right_y);
	return stick_values_are(left_x, left_y, right_x, right_y);
}

/* which parts of its list of devices the stand-in shows (FAKE_LIST_...) */
static long *g_listed;

/* A simulated driver delay while holding a lock cannot depend on
   other threads reaching their next wait on the test clock. */
static void driver_delay(long milliseconds)
{
	const test_moment delay = {milliseconds / 1000, milliseconds % 1000 * 1000000, 0};
	TEST_CLOCK_SLEEP(__real_)(&delay, NULL);
}

/* Closing a handle can hold a lock the search needs. Let the close
   finish on the host clock. Counting that wait as a sleeping reader
   could advance the test clock while another thread is still at work. */
static void __cdecl wait_a_moment(int closing)
{
	if (closing)
		driver_delay(1);
	else
		Sleep(1);
}

/* Prepares the stand-in library to read device reports. Returns false
   if the library lacks its wait hook or device list. Otherwise it clears
   the list, installs a one-millisecond wait for reads and returns true.
   The library has no system calls of its own. */
static bool reports_can_be_read(void *library)
{
	void (__cdecl **wait)(int) = (void (__cdecl **)(int))GetProcAddress(library, "port_fake_wait_hook");
	g_listed = (long *)GetProcAddress(library, "port_fake_listed");
	if (!wait || !g_listed)
		return false;
	*wait = wait_a_moment;
	*g_listed = 0;
	return true;
}

/* ---- the modes without the stand-in's gamepads or with other pads beside them ---- */

/* Checks that no gamepad library loads and no pad opens when the backend
   is turned off ("off") or HALO2_PORT_GAMEPAD_LIBRARY names a library
   that is not there ("missing"). */
static int run_without_library(const char *mode, void *)
{
	const bool off = test_same(mode, "off");
	XInitDevices(3, g_device_types);
	TEST_CHECK("XInitDevices", "returns", true);
	const bool none = nothing_changes(1500);
	TEST_CHECK("port_windows_gamepad_library", off ? "with HALO2_PORT_GAMEPADS=0 the library is never loaded" : "a library that is not there is not in use",
		port_windows_gamepad_library() == NULL && GetModuleHandleA(FAKE_LIBRARY) == NULL);
	TEST_CHECK("XGetDeviceChanges", off ? "no gamepads when turned off" : "no gamepads without a library", none);
	bool any_opens = false;
	for (DWORD port = 0; port < 4; port++)
		any_opens = open_port(port) != NULL || any_opens;
	TEST_CHECK("XInputOpen", "fails on every port", !any_opens);
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with no backend", true);
	return test_done();
}

/* "script" gives the scripted pad the first port and leaves the library
   unloaded. Wait for A to reach the game. The next step in PAD_SCRIPT
   (windows_tests.py) is far enough away that the script thread sleeps
   through exit. Under Wine, exiting while that thread starts can give
   the program a crash status even when every check passes. */
static int run_with_script(const char *, void *)
{
	bool pressed = false;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XInitDevices", "with a script set, the scripted gamepad is plugged into the first port", changes_are(1, 0));
	TEST_CHECK("port_windows_gamepad_library", "with a script set, no library is loaded",
		port_windows_gamepad_library() == NULL && GetModuleHandleA(FAKE_LIBRARY) == NULL);
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputOpen", "with a script set, opens the scripted gamepad", pad != NULL);
	const DWORD start = GetTickCount();
	while (pad && !pressed && GetTickCount() - start < TEST_STANDS_STILL)
	{
		pressed = read_state(pad) && buttons_are(0, 0, 0xff);
		if (!pressed)
			Sleep(5);
	}
	TEST_CHECK("XInputGetState", "with a script set, the script's press reaches the game's read", pressed);
	if (pad)
		XInputClose(pad);
	return test_done();
}

/* "system": no stand-in; the backend loads the system's own library, and the test
   passes on whatever gamepads the host has (usually none) */
static int run_with_system_library(const char *, void *)
{
	DWORD seen_in, seen_out;
	XInitDevices(3, g_device_types);
	const char *name = port_windows_gamepad_library();
	TEST_CHECK("XInitDevices", "returns with the system's library", true);
	TEST_CHECK("port_windows_gamepad_library", "names one of the system's three",
		name && (test_same(name, "xinput1_4.dll") || test_same(name, "xinput1_3.dll") || test_same(name, "xinput9_1_0.dll")));
	printf("NOTE the system's gamepad library: %s\n", name ? name : "none");
	wait_for_changes(0, 0, 2500, &seen_in, &seen_out);
	int found = 0;
	bool all_read = true;
	for (DWORD port = 0; port < 4; port++)
	{
		if (!(seen_in & (1u << port)) || (seen_out & (1u << port)))
			continue;
		found++;
		HANDLE pad = open_port(port);
		if (!pad || !read_state(pad))
			all_read = false;
		if (pad)
			XInputClose(pad);
	}
	printf("NOTE gamepads the system's library reports on this host: %d\n", found);
	TEST_CHECK("XGetDeviceChanges", "reports the host's gamepads on the four ports only (none on a host without one)",
		(seen_in & ~ALL_FOUR_PORTS) == 0 && (seen_out & ~ALL_FOUR_PORTS) == 0);
	TEST_CHECK("XInputGetState", "reads each gamepad the system's library reports", all_read);
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with the system's library", true);
	return test_done();
}

/* "others" and "others-playing": pads that Windows has and the gamepad library
   does not present, two nobody knows and two PlayStation pads that another
   program keeps. No port gets one, for longer than two searches take. output_checks.py
   reads what the program said of them: one line for each, once, and only the
   two kept ones while a gamepad plays ("others-playing") */
static int run_with_others(const char *mode, void *library)
{
	const bool playing = test_same(mode, "others-playing");
	long *listed = (long *)GetProcAddress(library, "port_fake_listed");
	TEST_CHECK("XInitDevices", "the stand-in library lists the input devices", listed != NULL);
	fake_report_pad *pads = (fake_report_pad *)GetProcAddress(library, "port_fake_report_pads");
	if (listed && pads)
	{
		*listed = FAKE_LIST_MIXED | FAKE_LIST_REPORT_1 | FAKE_LIST_REPORT_2;
		pads[0].kept = pads[1].kept = 1;
	}
	g_fake[0].plugged_in = playing;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XGetDeviceChanges", playing ? "only the library's gamepad is in a port" :
		"a pad that the gamepad library does not present is in no port", just_these_come(playing, 3500));
	return test_done();
}

#include "gamepad_windows_test_ends.h"
#include "gamepad_windows_test_joypads.h"

/* Start the test clock before XInitDevices. Wait for the search and
   library reader, plus the active pad readers counted by READERS. */
static void take_gamepad_clock(int (*readers)())
{
	test_clock_take(2);
	g_test_clock_others = readers;
}

#include "gamepad_windows_test_playstation.h"
#include "gamepad_windows_test_switch.h"
#include "gamepad_windows_test_halves.h"

/* ---- short presses between two of the game's reads ---- */

/* the library's calls, as port_fake_slow_hook is told of them: about a number
   with no gamepad, for motor speeds, and for a gamepad's state */
enum { CALL_NONE = -1, CALL_EMPTY = 0, CALL_MOTORS = 1, CALL_READ = 2 };

/* what the stand-in library's slow answers take, in milliseconds */
static volatile long g_slow_empty, g_slow_motors;
static volatile long g_game_calls; /* how many the game's own thread made */

/* the kind of call that does not come back while it is named here, and how many
   wait so now */
static volatile long g_held_call = CALL_NONE, g_held;

/* when the backend read a gamepad last, and the shortest time between two reads
   since the test set it */
static volatile DWORD g_read_last, g_read_shortest;

/* Counts calls from the game's thread and measures the shortest interval
   between reads of a connected pad. The test can delay calls about empty
   slots or motor speeds. It can also hold calls of one type until it
   clears g_held_call. g_held counts the calls still waiting. */
static void __cdecl slow_library(int call)
{
	const bool on_main_thread = thread_id() == g_main_thread;
	if (on_main_thread)
		g_game_calls++;
	long wait = call == CALL_MOTORS ? g_slow_motors : call == CALL_EMPTY ? g_slow_empty : 0;
	/* At exit the owner sends the final motor command under the send
	   lock. It cannot wait for a worker that needs that lock. */
	if (wait && on_main_thread)
		driver_delay(wait);
	else if (wait)
		Sleep((DWORD)wait);
	if (call == CALL_READ)
	{
		const DWORD now = GetTickCount();
		if (now - g_read_last < g_read_shortest)
			g_read_shortest = now - g_read_last;
		g_read_last = now;
	}
	if (call != g_held_call)
		return;
	__sync_add_and_fetch(&g_held, 1);
	while (call == g_held_call)
		Sleep(1);
	__sync_add_and_fetch(&g_held, -1);
}

enum { TAPS = 20, TAP_NUMBER = 2 };

/* Sets the pad's buttons, waits until the backend has read them, and then waits
   MILLISECONDS more. Returns true if the backend has read them. It has when its
   second read from now on begins, since the first one is over then. (The game
   sees a press that lasts a frame of the console or longer, counted from that
   read: port_input_console_looks in input_presses.h) */
static bool buttons_until_read(unsigned short buttons, DWORD milliseconds)
{
	set_buttons(TAP_NUMBER, buttons);
	const long from = g_fake[TAP_NUMBER].state_calls;
	const DWORD start = GetTickCount();
	while (g_fake[TAP_NUMBER].state_calls < from + 2 && GetTickCount() - start < TEST_STANDS_STILL)
		Sleep(1);
	Sleep(milliseconds);
	return g_fake[TAP_NUMBER].state_calls >= from + 2;
}

/* Counts consecutive taps of Start and A together that appear on the next
   game read and disappear on the following read. Stops at the first failure
   or after TAPS successes. HELD names the library call that stays blocked
   during a tap, or CALL_NONE. */
static int taps_kept(HANDLE pad, int held)
{
	static XINPUT_FEEDBACK feedback;
	int kept = 0;
	for (int i = 0; i < TAPS && kept == i; i++)
	{
		g_held_call = held;
		if (held == CALL_MOTORS)
			rumble(pad, (WORD)(1000 + i), (WORD)(2000 + i), &feedback);
		for (DWORD start = GetTickCount(); held != CALL_NONE && !g_held && GetTickCount() - start < TEST_STANDS_STILL;)
			Sleep(1);
		read_state(pad);
		const bool seen = buttons_until_read(FAKE_START | FAKE_A, 50) && buttons_until_read(0, 0);
		const bool pressed = read_state(pad) && buttons_are(0x10, 0, 0xff);
		const bool over = read_state(pad) && buttons_are(0, -1, 0);
		kept += seen && pressed && over && (held == CALL_NONE || g_held);
		g_held_call = CALL_NONE;
		while (g_held)
			Sleep(1);
	}
	return kept;
}

/* A driver can stall on any of its calls, so the game's own thread makes none:
   the backend's threads read the state and send the motor speeds. */
static void check_game_calls_no_driver(HANDLE pad)
{
	static XINPUT_FEEDBACK running;
	rumble(pad, 500, 600, &running);
	const bool runs = motors_reach(TAP_NUMBER, 500, 600);
	TEST_CHECK("XInputGetState", "the game reads the last sample without calling the driver",
		read_state(pad) && !g_game_calls);
	g_game_calls = 0;
	port_gamepad_away(ALL_FOUR_PORTS);
	const bool stopped = motors_reach(TAP_NUMBER, 0, 0);
	port_gamepad_away(0);
	TEST_CHECK("port_gamepad_away", "the worker stops and restarts the motors on a change of focus",
		runs && stopped && motors_reach(TAP_NUMBER, 500, 600) && !g_game_calls);
}

/* At quick frames every sample lasts until the next one. */
static void check_quick_frames(HANDLE pad)
{
	bool same = true;
	for (int i = 0; i < 200; i++)
	{
		bool down = i % 7 < 3;
		set_buttons(TAP_NUMBER, down ? FAKE_START | FAKE_A : 0);
		same = same && sample_and_read(pad) && (down ? buttons_are(0x10, 0, 0xff) : buttons_are(0, -1, 0));
		Sleep(5);
	}
	set_buttons(TAP_NUMBER, 0);
	TEST_CHECK("XInputGetState", "with quick frames every read gives the latest sample", same);
}

/* Slow frames see each short press once, with a library that answers at once and
   with one that does not come back from a question about an empty number or from
   motor speeds during the press. */
static void check_short_presses(HANDLE pad)
{
	g_read_last = 0;
	g_read_shortest = TEST_STANDS_STILL;
	const int quick = taps_kept(pad, CALL_NONE);
	const int empty = taps_kept(pad, CALL_EMPTY);
	const int motors = taps_kept(pad, CALL_MOTORS);
	printf("NOTE presses between two reads, of %d: %d kept; %d with a library that does not answer about an empty number; "
		"%d with one that does not come back from motor speeds; the shortest time between two reads of the backend's: %lu ms\n",
		(int)TAPS, quick, empty, motors, g_read_shortest);
	TEST_CHECK("XInputGetState", "a press that begins and ends between two reads is in the next one, once", quick == TAPS);
	TEST_CHECK("XInputGetState", "and so while the library does not answer whether a number has a gamepad", empty == TAPS);
	TEST_CHECK("XInputGetState", "and so while the library does not come back from motor speeds", motors == TAPS);
	TEST_CHECK("XInputGetState", "the backend reads a pad again soon enough for a press of 50 ms", g_read_shortest <= 25);
}

/* Checks the largest number of calls to any empty gamepad number
   against the time since START. */
static void check_empty_numbers(DWORD start)
{
	const long seconds = (long)((GetTickCount() - start) / 1000);
	long asks = 0;
	for (int i = 0; i < 4; i++)
		if (i != TAP_NUMBER && g_fake[i].state_calls > asks)
			asks = g_fake[i].state_calls;
	printf("NOTE in %ld s: %ld asks for an empty number\n", seconds, asks);
	TEST_CHECK("XGetDeviceChanges", "an empty number is asked about once a second at most through it all",
		asks >= 2 && asks <= seconds + 2);
}

/* "taps" checks which short presses reach the game and how often the
   backend calls the library. At the end the library delays calls about
   empty gamepad numbers and motor speeds. Main returns with the motors
   running. The runtime's stop at exit is its last motor command. */
static int run_taps(const char *, void *library)
{
	test_clock_take(2);
	const DWORD start = GetTickCount();
	static XINPUT_FEEDBACK feedback;
	typedef void (__cdecl *slow_hook)(int call);
	slow_hook *slow = (slow_hook *)GetProcAddress(library, "port_fake_slow_hook");
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	TEST_CHECK("XInitDevices", "the stand-in library has its two hooks", slow != NULL && hook != NULL);
	if (!slow || !hook)
		return test_done();
	g_main_thread = thread_id();
	*slow = slow_library;
	g_fake[TAP_NUMBER].plugged_in = 1;
	XInitDevices(3, g_device_types);
	const bool found = changes_are(1, 0);
	HANDLE pad = open_port(0);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", found && pad != NULL);

	check_game_calls_no_driver(pad);
	check_quick_frames(pad);
	check_short_presses(pad);
	check_empty_numbers(start);

	rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", motors_reach(TAP_NUMBER, 3000, 6000));
	g_slow_empty = 100;
	g_slow_motors = 100;
	Sleep(1100); /* Give the search a turn with the slow library. */
	g_way_out = "main returns while the library is slow: the stop at exit is heard";
	_flushall();
	*hook = way_out_heard;
	return test_failures != 0;
}

/* ---- the gamepads of the library ---- */

/* the checks of run_with_gamepads(), in their order; each goes on from the
   state the one before it left. These are the game's handles of the first
   three ports */
static HANDLE g_first, g_second, g_third;

/* Checks that a pad plugged in before start-up gets the first free port,
   has its motors stopped and still reports its initial trigger position. */
static void check_found_at_start()
{
	g_fake[1].plugged_in = 1;
	g_fake[1].left_trigger = 77;
	g_fake[1].motor_left = 4000;
	g_fake[1].motor_right = 5000;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XInitDevices", "returns", true);
	TEST_CHECK("XGetDeviceChanges", "a gamepad plugged in before the start is an insertion on the first free port",
		changes_are(1, 0));
	const char *name = port_windows_gamepad_library();
	TEST_CHECK("port_windows_gamepad_library", "names the library in use", name && test_same(name, FAKE_LIBRARY));
	TEST_CHECK("XInputSetState", "a gamepad's motors are stopped when it is plugged in",
		g_fake[1].motor_calls == 1 && g_fake[1].motor_left == 0 && g_fake[1].motor_right == 0);
	g_first = open_port(0);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", g_first != NULL);
	XINPUT_CAPABILITIES capabilities;
	capabilities.SubType = 0;
	TEST_CHECK("XInputGetCapabilities", "a gamepad (sub-type 1)",
		XInputGetCapabilities(g_first, &capabilities) == ERROR_SUCCESS && capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD);
	TEST_CHECK("XInputGetState", "reads the state the gamepad had when found (a trigger at 77)",
		sample_and_read(g_first) && buttons_are(0, 6, 77));
}

/* Every button alone, on the first read after the sample. */
static void check_buttons()
{
	static const struct
	{
		unsigned short library_bit;
		unsigned short digital;
		int analog;
		const char *name;
	} buttons[] = {
		{FAKE_UP, 0x01, -1, "pad up"}, {FAKE_DOWN, 0x02, -1, "pad down"},
		{FAKE_LEFT, 0x04, -1, "pad left"}, {FAKE_RIGHT, 0x08, -1, "pad right"},
		{FAKE_START, 0x10, -1, "start"}, {FAKE_BACK, 0x20, -1, "back"},
		{FAKE_LEFT_THUMB, 0x40, -1, "left stick press"}, {FAKE_RIGHT_THUMB, 0x80, -1, "right stick press"},
		{FAKE_A, 0, 0, "A"}, {FAKE_B, 0, 1, "B"}, {FAKE_X, 0, 2, "X"}, {FAKE_Y, 0, 3, "Y"},
		{FAKE_RIGHT_BUMPER, 0, 4, "right bumper (black)"}, {FAKE_LEFT_BUMPER, 0, 5, "left bumper (white)"},
	};
	g_fake[1].left_trigger = 0;
	bool each_right = true;
	for (unsigned int i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
	{
		set_buttons(1, buttons[i].library_bit);
		if (!sample_and_read(g_first) || !buttons_are(buttons[i].digital, buttons[i].analog, 0xff))
		{
			printf("NOTE wrong for %s: digital %04x, analog %d %d %d %d %d %d %d %d\n", buttons[i].name, g_state.Gamepad.wButtons,
				g_state.Gamepad.bAnalogButtons[0], g_state.Gamepad.bAnalogButtons[1], g_state.Gamepad.bAnalogButtons[2],
				g_state.Gamepad.bAnalogButtons[3], g_state.Gamepad.bAnalogButtons[4], g_state.Gamepad.bAnalogButtons[5],
				g_state.Gamepad.bAnalogButtons[6], g_state.Gamepad.bAnalogButtons[7]);
			each_right = false;
		}
	}
	TEST_CHECK("XInputGetState", "each of the 14 buttons alone is the game's bit or analog button, read at once", each_right);
	set_buttons(1, 0xf3ff);
	bool all_down = sample_and_read(g_first) && g_state.Gamepad.wButtons == 0xff;
	for (int i = 0; i < 6; i++)
		all_down = all_down && g_state.Gamepad.bAnalogButtons[i] == 0xff;
	TEST_CHECK("XInputGetState", "all 14 buttons down together", all_down);
	set_buttons(1, 0);
	TEST_CHECK("XInputGetState", "all buttons up again", sample_and_read(g_first) && buttons_are(0, -1, 0));
}

/* Checks the full range of both triggers and both sticks. Trigger values
   through 30 read as zero (input_presses.h). Higher values pass through unchanged.
   Stick values are positive up and right. Near the edge, input.c extends
   the stick's reach. */
static void check_sticks_and_triggers()
{
	/* Keep one fixed expectation independent of the reach calculation used in the sweep below. */
	g_fake[1].left_trigger = 31;
	g_fake[1].right_trigger = 254;
	g_fake[1].left_x = -32768;
	g_fake[1].left_y = 32767;
	g_fake[1].right_x = 1234;
	g_fake[1].right_y = -4321;
	TEST_CHECK("XInputGetState", "triggers past their rest and sticks as the library gives them",
		sample_and_read(g_first) && g_state.Gamepad.bAnalogButtons[6] == 31 && g_state.Gamepad.bAnalogButtons[7] == 254 &&
		stick_values_are(-32768, 32767, 1234, -4321));
	/* and so at every place past a trigger's rest, but for the sticks' reach near their edge.
	   The exclusive or with 0x5555 and with its complement, -0x5556, gives each of the four
	   axes a different number, so a mix-up of two shows */
	bool every = true;
	for (long value = -32768; value <= 32767 && every; value++)
	{
		g_fake[1].left_x = (short)value;
		g_fake[1].left_y = (short)(-1 - value);
		g_fake[1].right_x = (short)(value ^ 0x5555);
		g_fake[1].right_y = (short)(value ^ -0x5556);
		g_fake[1].left_trigger = (unsigned char)(value & 0xff);
		g_fake[1].right_trigger = (unsigned char)(255 - (value & 0xff));
		every = sample_and_read(g_first) && sticks_are(value, -1 - value, (short)(value ^ 0x5555), (short)(value ^ -0x5556)) &&
			g_state.Gamepad.bAnalogButtons[6] == trigger_place(value & 0xff) &&
			g_state.Gamepad.bAnalogButtons[7] == trigger_place(255 - (value & 0xff));
	}
	TEST_CHECK("XInputGetState", "every place of the sticks, with their reach, and of the triggers past their rest, one by one, is the library's number", every);
	g_fake[1].right_x = 1234;
	g_fake[1].left_trigger = 0;
	g_fake[1].right_trigger = 0;
}

/* nothing is passed on while nothing changes (the state's first word counts
   the changes), though the thread keeps reading; and an empty number is asked
   about once a second, not at every step */
static void check_nothing_new()
{
	sample_and_read(g_first);
	DWORD changes_before = g_state.port_change_count;
	long empty_before = g_fake[2].state_calls, plugged_before = g_fake[1].state_calls;
	Sleep(2100);
	long empty_asks = g_fake[2].state_calls - empty_before, plugged_asks = g_fake[1].state_calls - plugged_before;
	printf("NOTE in 2.1 s: %ld asks for the plugged-in gamepad, %ld for an empty number\n", plugged_asks, empty_asks);
	TEST_CHECK("XInputGetState", "an unchanged gamepad's state is not passed on again",
		sample_and_read(g_first) && g_state.port_change_count == changes_before);
	TEST_CHECK("XGetDeviceChanges", "a plugged-in gamepad is read often, an empty number about once a second",
		plugged_asks >= 20 && empty_asks >= 1 && empty_asks <= 4);
}

/* the motors: sent once when the game changes them, by the backend's thread */
static void check_motors()
{
	static XINPUT_FEEDBACK feedback;
	long sends_before = g_fake[1].motor_calls;
	rumble(g_first, 0x1234, 0xabcd, &feedback);
	TEST_CHECK("XInputSetState", "the request is done at once (ERROR_SUCCESS, input_send_rumble)",
		feedback.Header.dwStatus == ERROR_SUCCESS);
	TEST_CHECK("XInputSetState", "the motor speeds reach the gamepad", motors_reach(1, 0x1234, 0xabcd));
	Sleep(150); /* No further motor command should arrive. */
	TEST_CHECK("XInputSetState", "speeds are sent once, not at every step", g_fake[1].motor_calls == sends_before + 1);
	rumble(g_first, 0x1234, 0xabcd, &feedback);
	Sleep(150); /* No further motor command should arrive. */
	TEST_CHECK("XInputSetState", "the same speeds again are not sent again", g_fake[1].motor_calls == sends_before + 1);
	rumble(g_first, 0xffff, 1, &feedback);
	TEST_CHECK("XInputSetState", "changed speeds are sent", motors_reach(1, 0xffff, 1));

	/* The request stops at once. The worker sends it. */
	port_gamepad_stop_rumble();
	WORD left = 9, right = 9;
	port_gamepad_rumble(0, &left, &right);
	TEST_CHECK("port_gamepad_stop_rumble", "stops the motors", left == 0 && right == 0 && motors_reach(1, 0, 0));
}

/* a second gamepad, plugged in later (the library's number 3): the next free
   port, with a state of its own; then a third with X and Y swapped, as the
   variable says at that moment */
static void check_more_gamepads()
{
	static XINPUT_FEEDBACK feedback;
	g_fake[3].plugged_in = 1;
	g_fake[3].right_x = 111;
	TEST_CHECK("XGetDeviceChanges", "a gamepad plugged in later is an insertion on the next free port", changes_are(2, 0));
	g_second = open_port(1);
	set_buttons(3, FAKE_B);
	set_buttons(1, FAKE_A);
	bool second_right = g_second && sample_and_read(g_second) && buttons_are(0, 1, 0xff) && g_state.Gamepad.sThumbRX == 111;
	TEST_CHECK("XInputGetState", "each gamepad has its own state",
		second_right && sample_and_read(g_first) && buttons_are(0, 0, 0xff) && g_state.Gamepad.sThumbRX == 1234);
	rumble(g_second, 700, 800, &feedback);
	TEST_CHECK("XInputSetState", "each gamepad has its own motors",
		motors_reach(3, 700, 800) && g_fake[1].motor_left == 0 && g_fake[1].motor_right == 0);

	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	g_fake[0].plugged_in = 1;
	bool swapped = changes_are(4, 0);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "", 1);
	g_third = open_port(2);
	set_buttons(0, FAKE_X);
	set_buttons(1, FAKE_X);
	swapped = swapped && g_third && sample_and_read(g_third) && buttons_are(0, 3, 0xff);
	set_buttons(0, FAKE_Y);
	swapped = swapped && sample_and_read(g_third) && buttons_are(0, 2, 0xff);
	TEST_CHECK("XInputGetState", "HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y for a gamepad plugged in then, and for no other",
		swapped && sample_and_read(g_first) && buttons_are(0, 2, 0xff));
}

/* unplugged and plugged in again, until all four ports are taken */
static void check_unplugged()
{
	/* unplugged while the game reads it: the read fails at once, and the
	   port shows a removal */
	g_fake[1].plugged_in = 0;
	TEST_CHECK("XInputGetState", "fails on the first sample after unplugging", !sample_and_read(g_first));
	TEST_CHECK("XGetDeviceChanges", "an unplugged gamepad is a removal on its port", changes_are(0, 1));
	XInputClose(g_first);
	/* unplugged while the game is not reading it: the thread finds out */
	g_fake[3].plugged_in = 0;
	TEST_CHECK("XGetDeviceChanges", "a gamepad the game is not reading is still taken out when unplugged", changes_are(0, 2));
	XInputClose(g_second);

	/* plugged in again: the lowest free port, motors stopped again */
	long first_sends = g_fake[1].motor_calls;
	g_fake[1].motor_left = 123;
	g_fake[1].plugged_in = 1;
	TEST_CHECK("XGetDeviceChanges", "plugged in again, it takes the lowest free port", changes_are(1, 0));
	TEST_CHECK("XInputSetState", "and its motors are stopped again",
		g_fake[1].motor_calls == first_sends + 1 && g_fake[1].motor_left == 0);

	/* all four */
	g_fake[2].plugged_in = 1;
	g_fake[3].plugged_in = 1;
	bool four = changes_are(2 | 8, 0);
	for (DWORD port = 0; port < 4; port++)
	{
		HANDLE pad = open_port(port);
		four = four && pad && sample_and_read(pad);
		if (pad)
			XInputClose(pad);
	}
	TEST_CHECK("XInputOpen", "four gamepads fill the four ports", four);
	XInputClose(g_third);
}

/* two go together and one comes back alone: the port it had, not the other's
   (the library's number 1 is in the first port) */
static void check_ports_kept()
{
	DWORD pad3_port = 4;
	g_fake[3].right_x = 21000;
	for (DWORD port = 0; port < 4; port++)
	{
		HANDLE pad = open_port(port);
		if (pad && sample_and_read(pad) && g_state.Gamepad.sThumbRX == 21000)
			pad3_port = port;
		if (pad)
			XInputClose(pad);
	}
	const DWORD pad3_mask = pad3_port < 4 ? 1u << pad3_port : 0;
	g_fake[1].plugged_in = 0;
	g_fake[3].plugged_in = 0;
	const bool both_out = pad3_port != 0 && pad3_port < 4 && changes_are(0, 1 | pad3_mask);
	g_fake[3].plugged_in = 1;
	TEST_CHECK("XGetDeviceChanges", "a gamepad that comes back while another is away gets its own port, not the other's",
		both_out && changes_are(pad3_mask, 0));
	g_fake[1].plugged_in = 1;
	TEST_CHECK("XGetDeviceChanges", "and the other its own", changes_are(1, 0));
}

/* gamepads found at the start and later, every button, trigger and stick as
   the game reads it, the motor speeds, unplugging, four gamepads */
static int run_with_gamepads(const char *, void *)
{
	test_clock_take(2);
	check_found_at_start();
	check_buttons();
	check_sticks_and_triggers();
	check_nothing_new();
	check_motors();
	check_more_gamepads();
	check_unplugged();
	check_ports_kept();
	return test_done();
}

/* ---- a pad that comes back ---- */

/* The backend looks for returning pads every 250 ms and runs a full search once a second.
   A search for returning joystick or report pads can also find new ones. */
enum { SOON_BACK_MS = 300 };

/* "returning": pads that the library does not present go and come back, one that
   the joystick calls read and one read by its reports. The clock waits for the report
   reader too while its pad is open. */
static int run_returning(const char *, void *library)
{
	DWORD in, out;
	if (!joypads_there(library) || !report_pads_there(library))
		return 1;
	take_gamepad_clock(playstation_readers);
	joypad_in(0, 0x046d, 0xc216, TWO_STICKS);
	*g_listed = FAKE_LIST_TWO_STICKS;
	XInitDevices(3, g_device_types);
	bool back = changes_are(1, 0);
	for (int i = 0; i < 4; i++)
	{
		g_joypads[0].plugged_in = 0;
		*g_listed = 0;
		back = changes_are(0, 1) && back;
		*g_listed = FAKE_LIST_TWO_STICKS;
		g_joypads[0].plugged_in = 1;
		Sleep(SOON_BACK_MS);
		back = XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out) && in == 1 && back;
	}
	TEST_CHECK("XGetDeviceChanges", "a pad read by the joystick calls is back in its port a quarter of a second after it wakes", back);
	report_pad_in(0);
	back = changes_are(2, 0);
	for (int i = 0; i < 4; i++)
	{
		report_pad_out(0);
		back = changes_are(0, 2) && back;
		const long opened = g_report_pads[0].opened;
		report_pad_in(0);
		Sleep(SOON_BACK_MS);
		back = g_report_pads[0].opened == opened + 1 && back;
		back = changes_are(2, 0) && back; /* (with its first report) */
	}
	TEST_CHECK("XGetDeviceChanges", "and so soon is one read by its reports", back);
	return test_done();
}

/* ---- the test modes ---- */

static const struct
{
	const char *mode; /* HALO2_PORT_TEST_MODE */
	bool stand_in;    /* it plays with the stand-in library's pads */
	int (*run)(const char *mode, void *library);
} ways[] = {
	{"", true, run_with_gamepads},
	{"off", false, run_without_library},
	{"missing", false, run_without_library},
	{"script", false, run_with_script},
	{"system", false, run_with_system_library},
	{"taps", true, run_taps},
	{"others", true, run_with_others},
	{"others-playing", true, run_with_others},
	{"returning", true, run_returning},
	{"crash", true, run_way_out},
	{"timed", true, run_way_out},
	{"overflow", true, run_way_out},
	{"overflow-thread", true, run_way_out},
	{"interrupt-twice", true, run_console_event},
	{"close", true, run_console_event},
	{"joypads", true, run_with_joypads},
	{"joypads-twin", true, run_with_twins},
	{"joypads-map", true, run_with_maps},
	{"joypads-search", true, run_joypad_search},
	{"joypads-form", true, run_with_forms},
	{"joypads-sticks", true, run_with_two_sticks},
	{"playstation", true, run_playstation},
	{"playstation-order", true, run_playstation_order},
	{"playstation-form", true, run_playstation_form},
	{"playstation-kept", true, run_playstation_kept},
	{"playstation-beside", true, run_playstation_beside},
	{"playstation-wireless", true, run_playstation_wireless},
	{"playstation-adapter", true, run_playstation_adapter},
	{"playstation-busy", true, run_playstation_busy},
	{"playstation-crash", true, run_playstation_crash},
	{"switch-open", true, run_switch_open},
	{"switch", true, run_switch},
	{"switch-silent", true, run_switch_silent},
	{"switch-end", true, run_switch_end},
	{"switch-crash", true, run_switch_end},
	{"halves", true, run_halves},
	{"halves-together", true, run_halves_together},
	{"halves-mute", true, run_halves_mute},
	{"halves-grip", true, run_halves_grip},
	{"halves-beside", true, run_halves_beside},
};

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	unsigned way = 0;
	while (way < sizeof(ways) / sizeof(ways[0]) && !test_same(mode ? mode : "", ways[way].mode))
		way++;
	if (way == sizeof(ways) / sizeof(ways[0]))
	{
		printf("FAIL main there is no way named %s\n", mode);
		return 1;
	}
	if (!ways[way].stand_in)
		return ways[way].run(ways[way].mode, NULL);

	/* the test's own view of the stand-in: the same loaded library the
	   backend will get */
	void *library = LoadLibraryA(FAKE_LIBRARY);
	g_fake = library ? (fake_gamepad *)GetProcAddress(library, "port_fake_gamepads") : NULL;
	if (!g_fake)
	{
		printf("FAIL XInitDevices the stand-in library %s is not beside the test\n", FAKE_LIBRARY);
		return 1;
	}
	return ways[way].run(ways[way].mode, library);
}

#endif
