/* port/runtime/input_test.cpp: tests the runtime's gamepad calls through
   the game's declarations. The test supplies the input and reads it as
   input_gamepads.cpp does. It checks connections, button timing, backend
   callbacks, keyboard sharing, loss of focus, the sticks' reach and rumble.

   Start at main for the order of the tests. See walk for the random
   changes to shared ports and picture for presses timed within a frame.

   The last checks run after main returns. check_at_exit verifies that the
   motors stop and stay stopped, then writes the test's final line. */

#include "test.h"
#include "test_root.h"
/* the runtime's gamepad hooks, which a host input backend calls */
#include "host_input.h"

/* The port opened by open_gamepad, shown as gamepad 3 in the button list. */
enum { TEST_PAD_PORT = 2 };

/* Digital button bits, the mask of all ports and analog button indices (host_input.h). */
enum
{
	TEST_PAD_UP = 0x01, TEST_PAD_START = 0x10, TEST_PAD_BACK = 0x20,
	TEST_PAD_LEFT_THUMB = 0x40, TEST_PAD_RIGHT_THUMB = 0x80, ALL_PORTS = 0xf
};
enum { TEST_PAD_A = 0, TEST_PAD_B = 1, TEST_LEFT_TRIGGER = 6, TEST_RIGHT_TRIGGER = 7 };
static const BYTE g_none[8] = {};

/* a backend that reads when asked: before each read of a port it counts
   the call and gives the port a new state, or takes the gamepad out; it
   records the speeds it is told to send */
static int g_reads_asked, g_last_port_asked = -1, g_unplug_on_read, g_sends_asked;
static unsigned short g_sent_left = 0xffff, g_sent_right = 0xffff;

static void PORT_HOST_CALL backend_before_read(int port)
{
	g_reads_asked++;
	g_last_port_asked = port;
	if (g_unplug_on_read)
		port_gamepad_disconnect(port);
	else
		port_gamepad_set_state(port, (unsigned short)g_reads_asked, g_none, 0, 0, 0, 0);
}

/* a call kept for one port: it counts, and notes how many backend reads
   had been asked for when it came */
static int g_port_calls, g_port_call_port = -1, g_port_call_backend_reads = -1;

static void PORT_HOST_CALL port_before_read(int port)
{
	g_port_calls++;
	g_port_call_port = port;
	g_port_call_backend_reads = g_reads_asked;
}

static void PORT_HOST_CALL backend_send_rumble(void)
{
	g_sends_asked++;
	port_gamepad_rumble(1, &g_sent_left, &g_sent_right);
}

/* Random walks: 200 times 100 steps with six gamepads and a keyboard. Each step
   toggles a key, tries to connect a pad or disconnects one. A returning pad tries
   its previous port first. Every pad must get a port if fewer than four
   pads have one. (Many walks, as the keyboard is told only once in each that
   it shares its port.)

   At each game update, check which ports are open and which stick and key
   each reads. */
#define WALK_PADS 6

extern "C" int __cdecl port_gamepad_claim_port(int port); /* declared in runtime.h */

static struct
{
	HANDLE open[4];                       /* the game's handles */
	int port[WALK_PADS], last[WALK_PADS]; /* each pad's port, and the last one it had; -1: none */
	int pad_number[4];                    /* one-based, or 0 for an empty port */
	int keyboard_port;
	int sharing_reported;                 /* the keyboard has learned that it shares its port */
	int keyboard_present;                 /* alone or beside a pad */
	int key;                              /* its key is down */
	const char *wrong;                    /* a fault in this step, or NULL */
} g_walk;

/* Report the keyboard's state as window_player.c does. */
static void walk_keyboard(void)
{
	const WORD buttons = (WORD)(g_walk.key ? TEST_PAD_START : 0);
	if (!g_walk.sharing_reported && port_gamepad_lend(g_walk.keyboard_port, buttons, g_none, 0, 0, 0, 0))
		g_walk.sharing_reported = 1;
	if (g_walk.sharing_reported && (g_walk.key || port_gamepad_beside_there(g_walk.keyboard_port)))
		port_gamepad_beside(g_walk.keyboard_port, buttons, g_none, 0, 0, 0, 0);
	if (g_walk.sharing_reported && g_walk.key)
		g_walk.keyboard_present = 1;
}

/* Disconnect all gamepads. A keyboard connected through port_gamepad_beside
   stays connected if no gamepad shares its port. */
static void disconnect_all_ports()
{
	for (int port = 0; port < 4; port++)
		port_gamepad_disconnect(port);
}

/* Empties all four ports. It connects a gamepad before each disconnect,
   since port_gamepad_disconnect does not remove a keyboard that is alone
   on a port. */
static void reset_ports()
{
	for (int port = 0; port < 4; port++)
	{
		port_gamepad_connect(port);
		port_gamepad_disconnect(port);
	}
}

/* Start with the keyboard alone in a port the game has open. */
static void walk_begins(void)
{
	XINPUT_STATE state;
	DWORD in, out;
	int i;
	test_fill(&g_walk, 0, sizeof(g_walk));
	for (i = 0; i < WALK_PADS; i++)
		g_walk.port[i] = g_walk.last[i] = -1;
	reset_ports();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
	g_walk.keyboard_port = port_gamepad_claim();
	g_walk.keyboard_present = 1;
	/* (the first press is the keyboard's, so that everybody keeps their place: gamepad_first_test.cpp has the others) */
	g_walk.key = 1;
	walk_keyboard();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
	g_walk.open[g_walk.keyboard_port] = XInputOpen(XDEVICE_TYPE_GAMEPAD, (DWORD)g_walk.keyboard_port, XDEVICE_NO_SLOT, NULL);
	XInputGetState(g_walk.open[g_walk.keyboard_port], &state);
	g_walk.key = 0;
	walk_keyboard();
}

/* Unplug pad k or plug it in, returning 0 if it finds no port. */
static int walk_pad(int k)
{
	int *port = &g_walk.port[k];
	if (*port >= 0)
	{
		port_gamepad_disconnect(*port);
		if (*port == g_walk.keyboard_port)
			g_walk.keyboard_present = 0;
		*port = -1;
		return 1;
	}
	*port = port_gamepad_claim_port(g_walk.last[k]);
	if (*port < 0)
		*port = port_gamepad_claim();
	if (*port >= 0)
		g_walk.last[k] = *port;
	return *port >= 0;
}

/* Give each pad a distinct stick position and count the pads with a port. */
static int walk_sticks(void)
{
	int i, held = 0;
	test_fill(g_walk.pad_number, 0, sizeof(g_walk.pad_number));
	for (i = 0; i < WALK_PADS; i++)
	{
		const int port = g_walk.port[i];
		if (port < 0)
			continue;
		if (g_walk.pad_number[port])
			g_walk.wrong = "two gamepads have one port";
		g_walk.pad_number[port] = i + 1;
		held++;
		port_gamepad_set_state(port, 0, g_none, (short)(1000 * (i + 1)), 0, 0, 0);
	}
	return held;
}

/* Check the left stick position and keyboard button the game reads on this port. */
static void walk_read(int port)
{
	const bool is_keyboard_port = port == g_walk.keyboard_port;
	XINPUT_STATE state;
	/* Allow two queued taps and the releases between and after them
	   to reach the game before checking the current state. */
	for (int round = 0; round < 4; round++)
		if (!SUCCEEDED(XInputGetState(g_walk.open[port], &state)))
			g_walk.wrong = "an open port cannot be read";
	if (!g_walk.wrong && state.Gamepad.sThumbLX != 1000 * g_walk.pad_number[port])
		g_walk.wrong = "a port reads another gamepad's stick";
	if (!g_walk.wrong && (state.Gamepad.wButtons & TEST_PAD_START) != (is_keyboard_port && g_walk.key ? TEST_PAD_START : 0))
		g_walk.wrong = is_keyboard_port ? "the key is not down in the keyboard's port, or not up" : "the key is down in a gamepad's port";
}

/* Apply device changes as input_update_device_changes does and check each port. */
static void walk_game(void)
{
	DWORD in, out;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
	for (int i = 0; i < 4; i++)
	{
		if ((out >> i & 1) && g_walk.open[i])
		{
			XInputClose(g_walk.open[i]);
			g_walk.open[i] = NULL;
		}
		if (in >> i & 1)
		{
			if (g_walk.open[i])
				g_walk.wrong = "the game is told of a gamepad it has open already";
			g_walk.open[i] = XInputOpen(XDEVICE_TYPE_GAMEPAD, i, XDEVICE_NO_SLOT, NULL);
		}
		const bool expected_open = g_walk.pad_number[i] || (i == g_walk.keyboard_port && g_walk.keyboard_present);
		if ((g_walk.open[i] != NULL) != expected_open)
			g_walk.wrong = i == g_walk.keyboard_port ? "the keyboard's port is not open, or open with nobody there" :
				"a gamepad's port is not open, or open with nobody there";
		if (g_walk.open[i])
			walk_read(i);
	}
}

/* Finish the keyboard update, close the game's handles and disconnect
   the gamepads. A keyboard alone can remain on a port. The next walk
   calls reset_ports to clear it. */
static void walk_ends(void)
{
	DWORD in, out;
	walk_keyboard(); /* (it is told of a gamepad that came last, and not in the next walk) */
	for (int i = 0; i < 4; i++)
	{
		if (g_walk.open[i])
			XInputClose(g_walk.open[i]);
		port_gamepad_disconnect(i);
	}
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
}

/* Toggle a pad or the key at random, returning 0 only if a pad found no port. */
static int walk_change_input(unsigned long *seed)
{
	int found = 1;
	*seed = *seed * 1664525 + 1013904223;
	const int k = (int)(*seed >> 16 & 7);
	if (k < WALK_PADS)
		found = walk_pad(k);
	else
		g_walk.key = !g_walk.key;
	return found;
}

/* Change one input and check that a pad gets a port whenever one is free. */
static void walk_step(unsigned long *seed)
{
	const int found = walk_change_input(seed);
	/* The keyboard reports before every game update and sometimes between updates. */
	const bool game_reads_this_step = (*seed >> 24 & 3) == 0;
	if (game_reads_this_step || (*seed >> 26 & 1))
		walk_keyboard();
	if (walk_sticks() < 4 && !found)
		g_walk.wrong = "a gamepad found no port while fewer than four have one";
	if (game_reads_this_step)
		walk_game();
}

/* Run one walk and return the fault that stopped it, or NULL. */
static const char *walk(unsigned long *seed)
{
	walk_begins();
	for (int step = 0; step < 100 && !g_walk.wrong; step++)
		walk_step(seed);
	walk_ends();
	return g_walk.wrong;
}

/* the way out: the backend's sends after main has returned, and the speeds
   of port 3 they read */
static int g_main_returned, g_exit_sends;
static unsigned short g_exit_left = 0xffff, g_exit_right = 0xffff;
static HANDLE g_exit_pad;

static void PORT_HOST_CALL backend_send_at_exit(void)
{
	if (!g_main_returned)
		return;
	g_exit_sends++;
	port_gamepad_rumble(3, &g_exit_left, &g_exit_right);
}

extern "C" int __cdecl atexit(void (__cdecl *function)(void));

/* Checks that the motors stop at exit and stay stopped when the game
   requests new speeds. Then it prints the test's final line.
   The test registers this function before XInitDevices so it runs after
   the runtime stops the motors. The port likewise registers its shutdown
   function before the game's main function runs. */
static void __cdecl check_at_exit(void)
{
	XINPUT_FEEDBACK feedback;
	unsigned short left = 0xffff, right = 0xffff;
	TEST_CHECK("XInitDevices", "every motor is stopped when the program ends through exit, before the exit-time "
		"functions registered ahead of it", g_exit_sends == 1 && g_exit_left == 0 && g_exit_right == 0);
	/* the game still running on another thread while the program ends (as
	   after Ctrl+C on Windows) asks for the motors again */
	memset(&feedback, 0, sizeof(feedback));
	feedback.Header.dwStatus = 99;
	feedback.Rumble.wLeftMotorSpeed = 555;
	feedback.Rumble.wRightMotorSpeed = 666;
	XInputSetState(g_exit_pad, &feedback);
	port_gamepad_rumble(3, &left, &right);
	TEST_CHECK("XInputSetState", "after that stop the motors stay stopped, and the game is still told its speeds "
		"were taken", g_exit_pad != NULL && left == 0 && right == 0 && feedback.Header.dwStatus == ERROR_SUCCESS);
	printf("done %s\n", test_failures ? "with failures" : "ok");
}

/* Record count reads in found, followed by a null byte. For Start, A and
   the left trigger, 'D' means all three down, '.' all up and '?' a mix.
   g_trigger_highest records the largest trigger value in these reads,
   g_trigger_least_down the smallest one of the reads that are 'D'. */
static BYTE g_trigger_highest, g_trigger_least_down;

static void reads(HANDLE pad, char *found, int count)
{
	enum { TRIGGER_PULL_THRESHOLD = 100 }; /* between a partial release (90) and a pull (200) */
	int i;
	g_trigger_highest = 0;
	g_trigger_least_down = 255;
	for (i = 0; i < count; i++)
	{
		XINPUT_STATE state;
		memset(&state, 0, sizeof(state));
		XInputGetState(pad, &state);
		const BYTE trigger = state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER];
		const int down = (state.Gamepad.wButtons == TEST_PAD_START) + (state.Gamepad.bAnalogButtons[TEST_PAD_A] == 255) +
			(trigger > TRIGGER_PULL_THRESHOLD);
		found[i] = down == 3 ? 'D' : down ? '?' : '.';
		if (trigger > g_trigger_highest)
			g_trigger_highest = trigger;
		if (down == 3 && trigger < g_trigger_least_down)
			g_trigger_least_down = trigger;
	}
	found[count] = 0;
}

/* Presses (down is 1) or releases (0) Start, A and the left trigger together
   after a wait of ms milliseconds. On release it sets the trigger pressure
   to rest. */
static void press_or_release(int down, unsigned long ms, BYTE rest)
{
	BYTE analog[8] = {};
	if (ms)
		Sleep(ms);
	analog[TEST_PAD_A] = down ? 255 : 0;
	analog[TEST_LEFT_TRIGGER] = down ? 200 : rest;
	port_gamepad_set_state(TEST_PAD_PORT, down ? TEST_PAD_START : 0, analog, 0, 0, 0, 0);
}

/* Milliseconds between taps and from press to release. */
enum { TAP_GAP_MS = 60, TAP_MS = 5 };

/* Tap Start, A and the left trigger, leaving the trigger at the given pressure. */
static void tap(BYTE rest)
{
	press_or_release(1, TAP_GAP_MS, 0);
	press_or_release(0, TAP_MS, rest);
}

/* Checks that the game gets at most two taps between reads, with a
   release between them. A held button stays down at every read.
   Two pulls of a trigger count separately even if the player releases
   it only partway between them. Both pulls give the highest pressure
   recorded across the two. */
static void check_two_taps(HANDLE pad)
{
	char found[16];
	int i;
	press_or_release(0, 0, 0);
	reads(pad, found, 2);
	TEST_CHECK("XInputGetState", "nothing is pressed before the taps", !strcmp(found, ".."));

	for (i = 0; i < 2; i++)
		tap(0);
	reads(pad, found, 5);
	TEST_CHECK("XInputGetState", "two taps between two reads are two presses, with a read between them that has the button up",
		!strcmp(found, "D.D.."));

	for (i = 0; i < 5; i++)
		tap(0);
	reads(pad, found, 6);
	TEST_CHECK("XInputGetState", "and five are two, so none comes long after the player's hand", !strcmp(found, "D.D..."));

	press_or_release(1, TAP_GAP_MS, 0);
	reads(pad, found, 1);
	press_or_release(0, TAP_MS, 0);
	tap(0);
	reads(pad, found + 1, 4);
	TEST_CHECK("XInputGetState", "a tap after a read that had the button down is a press of its own", !strcmp(found, "D.D.."));

	tap(0);
	press_or_release(1, TAP_GAP_MS, 0);
	reads(pad, found, 5);
	TEST_CHECK("XInputGetState", "a tap and a hold are a press and a hold", !strcmp(found, "D.DDD"));
	press_or_release(1, TAP_GAP_MS, 0);
	reads(pad, found, 2);
	press_or_release(1, TAP_GAP_MS, 0);
	reads(pad, found + 2, 2);
	TEST_CHECK("XInputGetState", "a button that is held is down at every read", !strcmp(found, "DDDD"));
	press_or_release(0, TAP_GAP_MS, 0);
	reads(pad, found, 1);

	tap(90);
	tap(90);
	reads(pad, found, 5);
	TEST_CHECK("XInputGetState", "a trigger let half way up between two pulls gives two, each at its highest",
		!strcmp(found, "D.D..") && g_trigger_highest == 200 && g_trigger_least_down == 200);
	press_or_release(0, 0, 0);
	reads(pad, found, 1);
}

/* presses the game has not read yet */
static void check_unread_presses(HANDLE pad)
{
	char found[16];
	press_or_release(1, TAP_GAP_MS, 0);
	TEST_CHECK("port_gamepad_state_read", "a press waits to be read", !port_gamepad_state_read(TEST_PAD_PORT));
	press_or_release(0, TAP_MS, 0);
	tap(0);
	reads(pad, found, 2);
	TEST_CHECK("port_gamepad_state_read", "and so does the second one while the button is up for it",
		!port_gamepad_state_read(TEST_PAD_PORT));
	reads(pad, found, 1);
	TEST_CHECK("port_gamepad_state_read", "until its read", port_gamepad_state_read(TEST_PAD_PORT));
	reads(pad, found, 1);

	for (int i = 0; i < 3; i++)
		tap(0);
	Sleep(1100);
	reads(pad, found, 4);
	TEST_CHECK("XInputGetState", "of the presses made while the game read nothing for over a second one is left",
		!strcmp(found, "D..."));
}

/* Check both sides of the trigger cutoff independently of input_presses.h. */
static void check_trigger_rest(HANDLE pad)
{
	enum { REST_CUTOFF = 30 };
	static const struct { BYTE input, expected; } cases[] = {
		{1, 0}, {REST_CUTOFF, 0}, {REST_CUTOFF + 1, REST_CUTOFF + 1}
	};
	for (const auto &sample : cases)
	{
		XINPUT_STATE state;
		press_or_release(0, 0, sample.input);
		XInputGetState(pad, &state);
		const BYTE first = state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER];
		XInputGetState(pad, &state);
		TEST_CHECK("XInputGetState", sample.expected == 0 ? "a trigger that rests a little above 0 reads as let go" :
			"and one pulled further reads where it is", first == sample.expected && state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == first);
	}
	press_or_release(0, TAP_GAP_MS, 0);
	char found[16];
	reads(pad, found, 2);
}

/* Starting a film clears completed taps. A held button and a new tap
   during playback both reach the game. */
static void check_film(HANDLE pad)
{
	char found[16];
	tap(0);
	const unsigned forgotten = port_gamepad_forgotten();
	port_gamepad_film(1);
	reads(pad, found, 3);
	TEST_CHECK("port_gamepad_film", "a press that was over before a film began is none, as on the console",
		!strcmp(found, "...") && port_gamepad_forgotten() == forgotten + 1);
	tap(0);
	reads(pad, found, 3);
	TEST_CHECK("port_gamepad_film", "one made while the film is shown is a press, however quick",
		!strcmp(found, "D..") && port_gamepad_forgotten() == forgotten + 1);
	press_or_release(1, TAP_GAP_MS, 0);
	port_gamepad_film(1);
	reads(pad, found, 2);
	TEST_CHECK("port_gamepad_film", "a button that is still held as the film begins is down", !strcmp(found, "DD"));
}

/* Checks the count and names of buttons reported down by port_gamepad_down.
   The report uses the last read for digital buttons and the last two for
   analog buttons. check_film leaves Start, A and the left trigger down. */
static void check_down_list(HANDLE pad)
{
	char found[16], words[100];
	int count = port_gamepad_down(words, sizeof(words));
	TEST_CHECK("port_gamepad_down", "says what the last read had down", count == 3 &&
		!strcmp(words, "gamepad 3: a (255), gamepad 3: left trigger (200), gamepad 3: start"));
	count = port_gamepad_down(words, 12);
	TEST_CHECK("port_gamepad_down", "and as much of it as there is room for", count == 3 && !strcmp(words, "gamepad 3: "));
	press_or_release(0, TAP_GAP_MS, 0);
	reads(pad, found, 2);
	count = port_gamepad_down(words, sizeof(words));
	TEST_CHECK("port_gamepad_down", "and nothing once all are up", !strcmp(found, "..") && count == 0 && !words[0]);
	press_or_release(1, TAP_GAP_MS, 0);
	reads(pad, found, 1);
	press_or_release(0, TAP_GAP_MS, 0);
	reads(pad, found, 1);
	count = port_gamepad_down(words, sizeof(words));
	TEST_CHECK("port_gamepad_down", "an analog button counts one read longer, as the game takes it from the read before", count == 2 &&
		!strcmp(words, "gamepad 3: a (255), gamepad 3: left trigger (200)"));
	reads(pad, found, 2);
}

/* Check which presses reach the game when a film hides a load and the
   game reads nothing for over a second. Film mode is still on from
   check_film. A completed tap is lost, but a held button stays down.
   Turn film mode off and check that the same pause preserves a tap. */
static void check_film_loading(HANDLE pad)
{
	char found[16];
	tap(0);
	Sleep(1100);
	reads(pad, found, 3);
	TEST_CHECK("port_gamepad_film", "a press made while the film hid a loading, in which the game read nothing, is none",
		!strcmp(found, "..."));
	press_or_release(1, TAP_GAP_MS, 0);
	Sleep(1100);
	reads(pad, found, 2);
	TEST_CHECK("port_gamepad_film", "and one that is still held then is down", !strcmp(found, "DD"));
	press_or_release(0, TAP_GAP_MS, 0);
	reads(pad, found, 1);
	port_gamepad_film(0);
	tap(0);
	Sleep(1100);
	reads(pad, found, 2);
	TEST_CHECK("port_gamepad_film", "with no film such a press is kept as before", !strcmp(found, "D."));
}

/* the runtime's own call (runtime.h): a state with the moment it began, in
   nanoseconds of the clock the performance counter gives */
extern "C" void __cdecl port_gamepad_set_state_at(int port, unsigned __int64 when, WORD buttons, const BYTE analog[8],
	short left_x, short left_y, short right_x, short right_y);

extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);

static unsigned __int64 nanoseconds(void)
{
	__int64 now = 0;
	QueryPerformanceCounter(&now);
	return (unsigned __int64)now;
}

static const BYTE g_pressed[8] = {255, 0, 0, 0, 0, 0, 200, 0};
static BYTE g_first_trigger; /* left trigger at the first recorded read */
enum { PICTURE_TRIES = 50 };

/* Read the initial state and alternate button changes at the given offsets.
   The list ends with -1. Wait until the requested delay from that first read
   has elapsed. Return true if the first read took less than 2 ms. */
static bool begin_picture(HANDLE pad, bool down, const int *offsets_ms, int delay_ms, unsigned __int64 before)
{
	XINPUT_STATE state;
	XInputGetState(pad, &state);
	const unsigned __int64 start = nanoseconds();
	for (int i = 0; offsets_ms[i] >= 0; i++)
	{
		down = !down;
		port_gamepad_set_state_at(TEST_PAD_PORT, start + (unsigned __int64)offsets_ms[i] * 1000000,
			down ? TEST_PAD_START : 0, down ? g_pressed : g_none, 0, 0, 0, 0);
	}
	if (delay_ms)
		while (nanoseconds() - start < (unsigned __int64)delay_ms * 1000000)
			Sleep(1);
	return start - before < 2000000;
}

/* Plays button changes within one frame and records the count reads after it
   in found, as reads does. The buttons start released. begin_picture makes the
   first read, gives the changes with the times in offsets_ms and waits until
   delay_ms has passed. The function retries when that first read is slow. With
   no delay it also retries when the first recorded read misses the 30 ms limit.
   found needs count + 1 bytes and at least five for clearing queued presses
   between attempts. An empty result means no attempt fit. */
static void picture(HANDLE pad, const int *offsets_ms, int delay_ms, char *found, int count)
{
	for (int tries = 0; tries < PICTURE_TRIES; tries++)
	{
		const unsigned __int64 before = nanoseconds();
		const bool quick = begin_picture(pad, false, offsets_ms, delay_ms, before);
		reads(pad, found, 1);
		g_first_trigger = g_trigger_highest;
		const bool fit = quick && (delay_ms || nanoseconds() - before < 30000000);
		reads(pad, found + 1, count - 1);
		if (fit)
			return;
		port_gamepad_set_state_at(TEST_PAD_PORT, 0, 0, g_none, 0, 0, 0, 0);
		reads(pad, found, 4);
	}
	found[0] = 0;
}

/* a button that is held, let go and pressed again within one long picture */
static void check_let_go_between(HANDLE pad)
{
	static const int between[] = {6, 24, -1}, across[] = {24, 43, -1};
	char found[16];
	for (int longer = 0; longer < 2; longer++)
	{
		const int *changes = longer ? across : between;
		port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, g_pressed, 0, 0, 0, 0);
		/* Each attempt ends held, ready for the next. Keep the last three
		   reads even if every initial read took too long. */
		for (int tries = 0; tries < PICTURE_TRIES; tries++)
		{
			const bool fit = begin_picture(pad, true, changes, 60, nanoseconds());
			reads(pad, found, 3);
			if (fit)
				break;
		}
		if (longer)
			TEST_CHECK("port_gamepad_device", "and one that was up at a look was let go", !strcmp(found, ".DD"));
		else
			TEST_CHECK("port_gamepad_device", "one let go and pressed again between two looks was not, for the console's game", !strcmp(found, "DDD"));
	}
}

/* the console's pictures last 40 ms with the 50 Hz standard, unless it is told to show 60 */
static void check_fifty()
{
	static const int early[] = {30, 36, -1}, late[] = {37, 43, -1};
	static const char standard_60[] = "1", standard_50[] = "3", show_60[] = "0x40";
	static const struct
	{
		const char *standard, *flags;
		const char *early_reads, *late_reads;
		const char *description;
	} cases[] = {
		{standard_60, "0", "D..", "...", "the looks are 33.4 ms apart"},
		{standard_50, "0", "...", "D..", "with the 50 Hz standard the looks are 40 ms apart"},
		{standard_50, show_60, "D..", "...", "and 33.4 ms where that console shows 60"},
	};
	for (const auto &sample : cases)
	{
		char early_reads[16], late_reads[16];
		setenv("HALO2_PORT_VIDEO_STANDARD", sample.standard, 1);
		setenv("HALO2_PORT_VIDEO_FLAGS", sample.flags, 1);
		HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, TEST_PAD_PORT, XDEVICE_NO_SLOT, NULL);
		picture(pad, early, 60, early_reads, 3);
		picture(pad, late, 60, late_reads, 3);
		TEST_CHECK("port_gamepad_device", sample.description,
			!strcmp(early_reads, sample.early_reads) && !strcmp(late_reads, sample.late_reads));
		XInputClose(pad);
	}
	setenv("HALO2_PORT_VIDEO_STANDARD", standard_60, 1);
	setenv("HALO2_PORT_VIDEO_FLAGS", "0", 1);
	/* XInputOpen sets the runtime's sampling interval from the video settings. */
	XInputClose(XInputOpen(XDEVICE_TYPE_GAMEPAD, TEST_PAD_PORT, XDEVICE_NO_SLOT, NULL));
}

/* Checks that a real gamepad's presses are what the console's game would have
   seen with one look in 33.4 ms. Each list gives the times of a press, a
   release, the next press and so on, in milliseconds after the first read in
   picture. It ends with -1. The looks fall 33.4, 66.7, 100.1 ms and so on
   after that read. */
static void check_console_looks(HANDLE pad)
{
	static const int quick[] = {1, 2, -1}, between[] = {8, 26, -1}, across[] = {20, 45, -1}, two[] = {25, 42, 92, 110, -1},
		tap_and_hold[] = {24, 43, 72, -1}, hold[] = {20, -1}, five[] = {20, 45, 90, 110, 160, 180, 220, 240, 290, 310, -1},
		loading[] = {100, 300, 500, 700, -1}, loading_held[] = {100, 300, 900, -1};
	char found[16];
	port_gamepad_device(TEST_PAD_PORT);
	port_gamepad_device(4);
	port_gamepad_device(-1);
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	reads(pad, found, 2);

	picture(pad, quick, 0, found, 3);
	TEST_CHECK("port_gamepad_device", "at the console's pace a tap between two reads is lost, as there", !strcmp(found, "..."));
	picture(pad, between, 90, found, 3);
	TEST_CHECK("port_gamepad_device", "and in a long picture one between two of the console's looks", !strcmp(found, "..."));
	picture(pad, across, 90, found, 3);
	TEST_CHECK("port_gamepad_device", "one that was down at such a look is a press, at its highest", !strcmp(found, "D..") && g_first_trigger == 200);
	picture(pad, two, 130, found, 5);
	TEST_CHECK("port_gamepad_device", "two that were are two, with a read between them that has the button up", !strcmp(found, "D.D.."));
	picture(pad, five, 330, found, 6);
	TEST_CHECK("port_gamepad_device", "and five are two", !strcmp(found, "D.D..."));
	picture(pad, hold, 90, found, 4);
	TEST_CHECK("port_gamepad_device", "a button that stays down is down at every read", !strcmp(found, "DDDD"));

	check_let_go_between(pad);
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	reads(pad, found, 3);
	picture(pad, tap_and_hold, 90, found, 4);
	TEST_CHECK("port_gamepad_device", "a tap and a hold are a press and a hold", !strcmp(found, "D.DD"));
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	reads(pad, found, 3);
	picture(pad, loading, 1100, found, 3);
	TEST_CHECK("port_gamepad_device", "what is pressed and let go while the game reads nothing for over a second is lost, as in the "
		"console's loading", !strcmp(found, "..."));
	picture(pad, loading_held, 1100, found, 3);
	TEST_CHECK("port_gamepad_device", "and what is held at its end is down", !strcmp(found, "DDD"));
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	reads(pad, found, 3);
	check_fifty();
}

static DWORD g_insertions, g_removals;
static XINPUT_STATE g_state;
static XINPUT_FEEDBACK g_feedback;
static WORD g_left, g_right;

static void test_no_gamepads()
{
	XDEVICE_PREALLOC_TYPE device_types[] =
	{
		{ XDEVICE_TYPE_GAMEPAD, 4 },
		{ XDEVICE_TYPE_VOICE_MICROPHONE, 4 },
		{ XDEVICE_TYPE_VOICE_HEADPHONE, 4 }
	};
	g_insertions = g_removals = 99;
	XInitDevices(3, device_types);
	TEST_CHECK("XInitDevices", "returns", true);
	TEST_CHECK("XGetDeviceChanges", "no gamepads without a backend",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 0 && g_removals == 0);
	TEST_CHECK("XGetDeviceChanges", "no memory units", !XGetDeviceChanges(XDEVICE_TYPE_MEMORY_UNIT, &g_insertions, &g_removals));
	TEST_CHECK("XInputOpen", "fails on an empty port", XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL) == NULL);
}

static void test_first_state(HANDLE pad)
{
	const WORD buttons = TEST_PAD_UP | TEST_PAD_RIGHT_THUMB;
	BYTE analog[8] = {0, 10, 20, 30, 40, 50, 255, 128};
	port_gamepad_set_state(TEST_PAD_PORT, buttons, analog, 1000, -1000, 32767, -32768);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "succeeds (SUCCEEDED, as input_read_gamepads tests)", read);
	TEST_CHECK("XInputGetState", "gives buttons, analog buttons and sticks",
		g_state.Gamepad.wButtons == buttons &&
		g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 255 && g_state.Gamepad.bAnalogButtons[TEST_RIGHT_TRIGGER] == 128 &&
		g_state.Gamepad.sThumbLX == 1000 && g_state.Gamepad.sThumbLY == -1000 &&
		g_state.Gamepad.sThumbRX == 32767 && g_state.Gamepad.sThumbRY == -32768);
}

/* whether the game is told this kind of gamepad when the player's setting has this value */
static bool kind_is(HANDLE pad, const char *setting, BYTE kind)
{
	XINPUT_CAPABILITIES capabilities;
	capabilities.SubType = 0;
	setenv("HALO2_PORT_GAMEPAD_KIND", setting, 1);
	return XInputGetCapabilities(pad, &capabilities) == ERROR_SUCCESS && capabilities.SubType == kind;
}

static HANDLE open_gamepad()
{
	port_gamepad_connect(TEST_PAD_PORT);
	TEST_CHECK("XGetDeviceChanges", "a plugged-in gamepad is an insertion on its port",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == (1u << TEST_PAD_PORT) && g_removals == 0);
	TEST_CHECK("XGetDeviceChanges", "reported once", !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, TEST_PAD_PORT, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens a plugged-in gamepad", pad != NULL);
	TEST_CHECK("XInputGetCapabilities", "a gamepad (sub-type 1)", kind_is(pad, "", XINPUT_DEVSUBTYPE_GC_GAMEPAD));
	TEST_CHECK("XInputGetCapabilities", "the slim one (sub-type 2) for a player who asks for it",
		kind_is(pad, "slim", XINPUT_DEVSUBTYPE_GC_GAMEPAD_ALT));
	TEST_CHECK("XInputGetCapabilities", "and the big one for a player who asks for that",
		kind_is(pad, "big", XINPUT_DEVSUBTYPE_GC_GAMEPAD));
	setenv("HALO2_PORT_GAMEPAD_KIND", "", 1);
	return pad;
}

/* a press let go before the next read by the game: the game reads once a frame, and a quick tap is shorter than a
   slow frame */
static void test_presses_between_reads(HANDLE pad)
{
	BYTE pressed_buttons[8] = {255, 0, 0, 0, 0, 0, 90, 0}, half[8] = {0, 0, 0, 0, 0, 0, 40, 0};
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "a button let go after a read saw it is up at the next", read && g_state.Gamepad.wButtons == 0 &&
		g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 0 && g_state.Gamepad.bAnalogButtons[TEST_RIGHT_TRIGGER] == 0);
	port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, pressed_buttons, 500, 0, 0, 0);
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "buttons pressed and let go between two reads are down at the next one, each analog one at its "
		"highest", read && g_state.Gamepad.wButtons == TEST_PAD_START && g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 255 &&
		g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 90 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 0);
	TEST_CHECK("XInputGetState", "a stick is read where it is", g_state.Gamepad.sThumbLX == 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "and they are up at the one after", read && g_state.Gamepad.wButtons == 0 &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 0 && g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 0);
	port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, pressed_buttons, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, half, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	TEST_CHECK("XInputGetState", "a trigger let half way up is read where it is", g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 40 &&
		g_state.Gamepad.wButtons == TEST_PAD_START);
	port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, pressed_buttons, 0, 0, 0, 0);
	port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, half, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	TEST_CHECK("XInputGetState", "one pulled and let half way up between two reads has its pull at the next one",
		g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 90);
	XInputGetState(pad, &g_state);
	TEST_CHECK("XInputGetState", "and is read where it is at the one after", g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 40);
	port_gamepad_set_state(TEST_PAD_PORT, 0, g_none, 0, 0, 0, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "a button held over many reads is up at the first after it is let go", read &&
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.bAnalogButtons[TEST_LEFT_TRIGGER] == 0);
	port_gamepad_set_state(TEST_PAD_PORT, TEST_PAD_START, pressed_buttons, 0, 0, 0, 0);
	port_gamepad_disconnect(TEST_PAD_PORT);
	port_gamepad_connect(TEST_PAD_PORT);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "a gamepad put in again has no press of before", read && g_state.Gamepad.wButtons == 0 &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 0);
}

static void test_motors_and_removal(HANDLE pad)
{
	XINPUT_CAPABILITIES capabilities;
	g_feedback.Rumble.wLeftMotorSpeed = 0x1234;
	g_feedback.Rumble.wRightMotorSpeed = 0x5678;
	XInputSetState(pad, &g_feedback);
	port_gamepad_rumble(TEST_PAD_PORT, &g_left, &g_right);
	TEST_CHECK("XInputSetState", "passes the motor speeds on", g_left == 0x1234 && g_right == 0x5678);
	TEST_CHECK("XInputSetState", "the request is done at once (ERROR_SUCCESS, input_send_rumble)", g_feedback.Header.dwStatus == ERROR_SUCCESS);

	port_gamepad_disconnect(TEST_PAD_PORT);
	TEST_CHECK("XGetDeviceChanges", "a gamepad taken out is a removal",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 0 && g_removals == (1u << TEST_PAD_PORT));
	TEST_CHECK("XInputGetState", "fails once the gamepad is gone (not SUCCEEDED)", !SUCCEEDED(XInputGetState(pad, &g_state)));
	XInputClose(pad);
	TEST_CHECK("XInputClose", "closes the handle", XInputGetCapabilities(pad, &capabilities) != ERROR_SUCCESS);
}

/* a call kept for one port, beside the backend's */
static void test_port_call(HANDLE pad)
{
	int reads_before = g_reads_asked;
	port_gamepad_port_calls(1, port_before_read);
	port_gamepad_port_calls(4, port_before_read);
	port_gamepad_port_calls(-1, port_before_read);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_port_calls", "the port's call is made once at the game's read of its port, before the "
		"backend's", read && g_port_calls == 1 && g_port_call_port == 1 && g_port_call_backend_reads == reads_before &&
		g_reads_asked == reads_before + 1);
	port_gamepad_connect(2);
	HANDLE other = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	read = other != NULL && SUCCEEDED(XInputGetState(other, &g_state));
	TEST_CHECK("port_gamepad_port_calls", "a read of another port does not make it (ports out of range are left "
		"alone)", read && g_port_calls == 1);
	port_gamepad_disconnect(2);
	XInputClose(other);
	port_gamepad_disconnect(1);
	port_gamepad_connect(1);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_port_calls", "port_gamepad_disconnect takes the port's call away",
		read && g_port_calls == 1);
	port_gamepad_port_calls(1, port_before_read);
	port_gamepad_port_calls(1, NULL);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_port_calls", "and so does NULL", read && g_port_calls == 1);
}

/* Plug in a gamepad, collect the pending device changes and return the game's handle. */
static HANDLE plug_in_and_open(int port)
{
	port_gamepad_connect(port);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	return XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
}

/* a backend that reads when asked */
static void test_backend_that_reads()
{
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns without a backend", true);
	port_gamepad_backend_calls(backend_before_read, backend_send_rumble);
	HANDLE pad = plug_in_and_open(1);
	TEST_CHECK("port_gamepad_backend_calls", "the backend is not asked before the game reads", pad != NULL && g_reads_asked == 0);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_backend_calls", "the backend is asked once, for the port read, before each XInputGetState",
		read && g_reads_asked == 1 && g_last_port_asked == 1);
	TEST_CHECK("XInputGetState", "gives the state the backend set when asked", g_state.Gamepad.wButtons == 1);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("XInputGetState", "and the next one at the next read", read && g_reads_asked == 2 && g_state.Gamepad.wButtons == 2);
	g_feedback.Rumble.wLeftMotorSpeed = 111;
	g_feedback.Rumble.wRightMotorSpeed = 222;
	XInputSetState(pad, &g_feedback);
	TEST_CHECK("port_gamepad_backend_calls", "the game's XInputSetState does not call the backend (it sends from its own thread)",
		g_sends_asked == 0);
	port_gamepad_stop_rumble();
	port_gamepad_rumble(1, &g_left, &g_right);
	TEST_CHECK("port_gamepad_stop_rumble", "zeroes the speeds and has the backend send them before it returns",
		g_sends_asked == 1 && g_sent_left == 0 && g_sent_right == 0 && g_left == 0 && g_right == 0);
	test_port_call(pad);
	g_unplug_on_read = 1;
	TEST_CHECK("XInputGetState", "fails when the backend finds the gamepad gone at the read", !SUCCEEDED(XInputGetState(pad, &g_state)));
	TEST_CHECK("XGetDeviceChanges", "and the port shows a removal",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_removals == (1u << 1));
	XInputClose(pad);
}

/* The keyboard presses A and the right trigger.
   The gamepad presses B and the same trigger harder. */
static const BYTE g_key[8] = {200, 0, 0, 0, 0, 0, 0, 90};
static const BYTE g_pad_buttons[8] = {0, 150, 0, 0, 0, 0, 0, 120};

/* Checks that a tap between reads on a shared port reaches the game
   while the player holds a button on the gamepad or a key on the keyboard. */
static void test_taps_beside(HANDLE pad)
{
	port_gamepad_beside(0, 0, g_none, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	port_gamepad_set_state(0, TEST_PAD_BACK, g_pad_buttons, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	port_gamepad_beside(0, TEST_PAD_START, g_key, 0, 0, 0, 0);
	TEST_CHECK("port_gamepad_state_read", "a key the game has not read yet is told as such", !port_gamepad_state_read(0));
	port_gamepad_beside(0, 0, g_none, 0, 0, 0, 0);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_beside", "a key let go before the next read is down at it, beside a gamepad's held button",
		read && g_state.Gamepad.wButtons == (TEST_PAD_START | TEST_PAD_BACK) &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 200 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 150 &&
		g_state.Gamepad.bAnalogButtons[TEST_RIGHT_TRIGGER] == 120);
	TEST_CHECK("port_gamepad_state_read", "and then the game has read it", port_gamepad_state_read(0));
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_beside", "and up at the one after, the gamepad's button still held", read &&
		g_state.Gamepad.wButtons == TEST_PAD_BACK &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 0 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 150);
	port_gamepad_beside(0, TEST_PAD_START, g_key, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	port_gamepad_set_state(0, 0, g_none, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	port_gamepad_set_state(0, TEST_PAD_LEFT_THUMB, g_pad_buttons, 0, 0, 0, 0);
	port_gamepad_set_state(0, 0, g_none, 0, 0, 0, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_beside", "a gamepad's button tapped between two reads is down at the next one, beside a held "
		"key", read && g_state.Gamepad.wButtons == (TEST_PAD_START | TEST_PAD_LEFT_THUMB) &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 200 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 150);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_beside", "and up at the one after, the key still held",
		read && g_state.Gamepad.wButtons == TEST_PAD_START &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 200 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 0);
}

/* a keyboard and mouse that play in a gamepad's port beside it */
static void test_keyboard_beside()
{
	port_gamepad_backend_calls(NULL, NULL);
	TEST_CHECK("port_gamepad_beside", "nothing is beside a port at first, or beside one out of range",
		!port_gamepad_beside_there(0) && !port_gamepad_beside_there(4) && !port_gamepad_beside_there(-1));
	port_gamepad_beside(0, 0, g_none, 0, 0, 0, 0);
	TEST_CHECK("port_gamepad_beside", "the keyboard alone plugs its port in", port_gamepad_beside_there(0) &&
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 1 && g_removals == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	port_gamepad_beside(0, TEST_PAD_START, g_key, 0, 32767, 0, 0);
	bool read = pad != NULL && SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_beside", "and the game reads its keys", read && g_state.Gamepad.wButtons == TEST_PAD_START &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 200 && g_state.Gamepad.sThumbLY == 32767);
	TEST_CHECK("port_gamepad_beside", "a gamepad that comes gets the keyboard's port, and the game, which has it open, is "
		"told of no change", port_gamepad_claim() == 0 && !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
	test_taps_beside(pad);
	port_gamepad_beside(0, TEST_PAD_START, g_key, 0, 32767, 0, 0);
	port_gamepad_set_state(0, TEST_PAD_BACK, g_pad_buttons, 9000, 0, -8000, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_beside", "the game reads both: every button, the further push of each",
		read && g_state.Gamepad.wButtons == (TEST_PAD_START | TEST_PAD_BACK) &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 200 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 150 &&
		g_state.Gamepad.bAnalogButtons[TEST_RIGHT_TRIGGER] == 120 && g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 32767 &&
		g_state.Gamepad.sThumbRX == -8000);
	port_gamepad_set_state(0, TEST_PAD_BACK, g_pad_buttons, -32768, 0, 0, 30000);
	port_gamepad_beside(0, TEST_PAD_START, g_key, 16384, -16384, -16000, 16000);
	TEST_CHECK("port_gamepad_beside", "stick pushes add both axis magnitudes and a tie keeps the gamepad",
		SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.Gamepad.sThumbLX == -32768 && g_state.Gamepad.sThumbLY == 0 &&
		g_state.Gamepad.sThumbRX == -16000 && g_state.Gamepad.sThumbRY == 16000);
	port_gamepad_disconnect(0);
	TEST_CHECK("port_gamepad_beside", "the gamepad pulled out takes the keyboard along: a removal, and no state",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) && g_insertions == 0 && g_removals == 1 &&
		!SUCCEEDED(XInputGetState(pad, &g_state)) && !port_gamepad_beside_there(0));
	XInputClose(pad);
	port_gamepad_beside(0, TEST_PAD_START, g_none, 0, 0, 0, 0);
	const bool keyboard_inserted = XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals) &&
		g_insertions == 1 && g_removals == 0;
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_gamepad_beside", "its next key plugs it in again, and the game reads that key and nothing the "
		"gamepad held", keyboard_inserted && pad != NULL && SUCCEEDED(XInputGetState(pad, &g_state)) &&
		g_state.Gamepad.wButtons == TEST_PAD_START && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 0 && g_state.Gamepad.sThumbRX == 0);
	XInputClose(pad);
}

static void test_many_gamepads()
{
	unsigned long seed = 5;
	const char *wrong = NULL;
	int walks;
	for (walks = 0; walks < 200 && !wrong; walks++)
		wrong = walk(&seed);
	if (wrong)
		printf("(walk %d: %s)\n", walks, wrong);
	TEST_CHECK("port_gamepad_lend", "six gamepads come and go 20,000 times beside the keyboard: each reaches its own port", !wrong);
}

static const BYTE g_held[8] = {255, 0, 0, 0, 0, 0, 0, 200};
static const XINPUT_STATE g_empty = {0};

/* another program in front: the gamepad plugged in, nothing of it the game's */
static void test_going_away(HANDLE pad)
{
	g_feedback.Rumble.wLeftMotorSpeed = 111;
	g_feedback.Rumble.wRightMotorSpeed = 222;
	XInputSetState(pad, &g_feedback);
	port_gamepad_set_state(1, TEST_PAD_START, g_held, 0, 32767, 0, -9000);
	bool read = pad != NULL && SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "(the game reads the gamepad)", read && g_state.Gamepad.wButtons == TEST_PAD_START);
	int sends = g_sends_asked;
	port_gamepad_away(ALL_PORTS);
	TEST_CHECK("port_gamepad_away", "the player away from every gamepad: the motors are sent a stop before the call "
		"returns", g_sends_asked == sends + 1 && g_sent_left == 0 && g_sent_right == 0);
	port_gamepad_away(ALL_PORTS);
	TEST_CHECK("port_gamepad_away", "told again: nothing is sent", g_sends_asked == sends + 1);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "the gamepad is there with every button and stick let go", read &&
		memcmp(&g_state.Gamepad, &g_empty.Gamepad, sizeof(g_state.Gamepad)) == 0);
	TEST_CHECK("port_gamepad_away", "and the game is told of no change of its devices",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
}

static HANDLE test_while_away(HANDLE pad)
{
	port_gamepad_set_state(1, 0, g_none, 0, 0, 0, 0);
	port_gamepad_set_state(1, TEST_PAD_BACK, g_held, 0, 32767, 0, 0);
	port_gamepad_set_state(1, TEST_PAD_START, g_none, 0, 32767, 0, 0);
	XInputSetState(pad, &g_feedback);
	port_gamepad_rumble(1, &g_left, &g_right);
	TEST_CHECK("port_gamepad_away", "a speed the game asks for meanwhile stays off", g_left == 0 && g_right == 0);
	port_gamepad_connect(2);
	port_gamepad_set_state(2, TEST_PAD_START, g_held, 0, 32767, 0, 0);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	HANDLE other = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	bool read = g_insertions == (1u << 2) && other != NULL && SUCCEEDED(XInputGetState(other, &g_state));
	TEST_CHECK("port_gamepad_away", "a gamepad that comes meanwhile is plugged in, and away too", read &&
		memcmp(&g_state.Gamepad, &g_empty.Gamepad, sizeof(g_state.Gamepad)) == 0);
	return other;
}

static void test_coming_back(HANDLE pad, HANDLE other)
{
	int sends = g_sends_asked;
	port_gamepad_away(1u << 2);
	port_gamepad_rumble(1, &g_left, &g_right);
	TEST_CHECK("port_gamepad_away", "back at the first gamepad: its motors run as the game asks", g_left == 111 &&
		g_right == 222 && g_sends_asked == sends + 1 && g_sent_left == 111);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "a stick held is the game's at once, a button held since is not, and no press made "
		"meanwhile comes", read && g_state.Gamepad.wButtons == 0 && g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 0 &&
		g_state.Gamepad.sThumbLY == 32767);
	read = SUCCEEDED(XInputGetState(other, &g_state));
	TEST_CHECK("port_gamepad_away", "the other one is still away", read && g_state.Gamepad.sThumbLY == 0);
	port_gamepad_set_state(1, 0, g_none, 0, 0, 0, 0);
	port_gamepad_set_state(1, TEST_PAD_START, g_none, 0, 0, 0, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "the button let go and pressed again is", read && g_state.Gamepad.wButtons == TEST_PAD_START);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "and stays down while it is held", read && g_state.Gamepad.wButtons == TEST_PAD_START);
}

/* Checks what the game reads from a real gamepad when it regains focus.
   The game gets the stick position at once. A button pressed while the
   game is away must be released and pressed again, even if the game
   has not read the gamepad since the button went down. */
static void test_device_away(HANDLE pad)
{
	port_gamepad_set_state(1, 0, g_none, 0, 0, 0, 0);
	port_gamepad_device(1);
	XInputGetState(pad, &g_state);
	port_gamepad_away((1u << 1) | (1u << 2));
	port_gamepad_set_state(1, TEST_PAD_START, g_none, 0, 32767, 0, 0);
	port_gamepad_away(1u << 2);
	bool read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "a real gamepad whose button went down since the last read: it is not the game's, the "
		"stick is", read && g_state.Gamepad.wButtons == 0 && g_state.Gamepad.sThumbLY == 32767);
	port_gamepad_set_state(1, 0, g_none, 0, 0, 0, 0);
	XInputGetState(pad, &g_state);
	port_gamepad_set_state(1, TEST_PAD_START, g_none, 0, 0, 0, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_away", "let go and pressed again it is", read && g_state.Gamepad.wButtons == TEST_PAD_START);
}

static void test_away()
{
	port_gamepad_backend_calls(NULL, backend_send_rumble);
	HANDLE pad = plug_in_and_open(1);
	test_going_away(pad);
	HANDLE other = test_while_away(pad);
	test_coming_back(pad, other);
	test_device_away(pad);
	port_gamepad_away(0);
	XInputClose(other);
	port_gamepad_disconnect(2);
	XInputClose(pad);
	port_gamepad_disconnect(1);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
}

/* Sets the left stick to (x, y). Returns true if the read succeeds
   and the game gets (read_x, read_y). */
static bool stick_reads(HANDLE pad, short x, short y, short read_x, short read_y)
{
	port_gamepad_set_state(1, 0, g_none, x, y, 0, 0);
	return SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.Gamepad.sThumbLX == read_x && g_state.Gamepad.sThumbLY == read_y;
}

/* the console's reach for a real gamepad's sticks (stick_reach.h), and for no other source's */
static void test_stick_reach()
{
	HANDLE pad = plug_in_and_open(1);
	/* 25 degrees off straight, all the way on a round stick */
	TEST_CHECK("port_gamepad_set_state", "a script's or a key's push is read as it was given", stick_reads(pad, 29697, 13848, 29697, 13848));
	port_gamepad_device(1);
	TEST_CHECK("port_gamepad_device", "a round stick at its edge reaches a tenth further, the same way",
		stick_reads(pad, 29697, 13848, 32667, 15233) && stick_reads(pad, -13848, -29697, -15233, -32667));
	TEST_CHECK("port_gamepad_device", "and up to four fifths of the way it is read as the pad gives it",
		stick_reads(pad, 23700, 11000, 23700, 11000) && stick_reads(pad, -26213, 0, -26213, 0) && stick_reads(pad, 0, -1, 0, -1));
	TEST_CHECK("port_gamepad_device", "between the two it reaches further by a part of that", stick_reads(pad, 29490, 0, 30882, 0));
	TEST_CHECK("port_gamepad_device", "no axis goes past its end",
		stick_reads(pad, 32767, -32768, 32767, -32768) && stick_reads(pad, -32768, 32767, -32768, 32767));
	port_gamepad_set_state(1, 0, g_none, 0, 0, 29697, -13848);
	TEST_CHECK("port_gamepad_device", "the right stick has the same reach", SUCCEEDED(XInputGetState(pad, &g_state)) &&
		g_state.Gamepad.sThumbRX == 32667 && g_state.Gamepad.sThumbRY == -15233 && g_state.Gamepad.sThumbLX == 0);
	port_gamepad_touch(1, 1);
	const bool touch = stick_reads(pad, 29697, 13848, 29697, 13848);
	port_gamepad_touch(1, 0);
	TEST_CHECK("port_gamepad_touch", "a drag on a phone's touch controls is read as it was given, and a gamepad after it reaches again",
		touch && stick_reads(pad, 29697, 13848, 32667, 15233));
	port_gamepad_touch(-1, 1);
	port_gamepad_touch(4, 1);
	XInputClose(pad);
	port_gamepad_disconnect(1);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
}

/* Checks that a fourth gamepad joining the keyboard's port while another
   program has focus also stays silent until the game regains focus.
   The window marks every port except the keyboard's as away.
   Returns the open handle for the shared port. */
static HANDLE test_fourth_while_away(int own)
{
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	port_gamepad_connect(own);
	port_gamepad_lend(own, 0, g_none, 0, 0, 0, 0);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, own, XDEVICE_NO_SLOT, NULL);
	port_gamepad_away(ALL_PORTS & ~(1u << own));
	const bool claimed_keyboard_port = port_gamepad_claim() == own;
	port_gamepad_set_state(own, TEST_PAD_BACK, g_pad_buttons, 0, 0, -8000, 0);
	bool read = claimed_keyboard_port && pad != NULL && SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_lend", "one that comes while the player is in another program is away too", read &&
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 0 && g_state.Gamepad.sThumbRX == 0);
	port_gamepad_away(0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_lend", "back in the game its stick counts, and its button when it is next pressed", read &&
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.sThumbRX == -8000);
	port_gamepad_lend(own, 0, g_none, 0, 0, 0, 0); /* (the keyboard's next state, which is told of the gamepad) */
	return pad;
}

/* a keyboard that lends its port: three gamepads get ports of their own, and a fourth comes in beside the keyboard */
static void test_lent_port()
{
	int own, i, ports = 1;
	reset_ports();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	own = port_gamepad_claim();
	TEST_CHECK("port_gamepad_lend", "a keyboard has its port to itself while none needs it", own == 0 &&
		!port_gamepad_lend(own, 0, g_none, 0, 0, 0, 0));
	for (i = 1; i < 4; i++)
		ports = ports && port_gamepad_claim() == i;
	TEST_CHECK("port_gamepad_lend", "three gamepads get the other ports, and it is still alone in its own", ports &&
		!port_gamepad_lend(own, TEST_PAD_START, g_key, 0, 32767, 0, 0) && !port_gamepad_beside_there(own));
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, own, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_gamepad_lend", "a fourth gamepad comes in there, and the game, which has it open, is told of no change",
		port_gamepad_claim() == own && port_gamepad_beside_there(own) && !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals));
	port_gamepad_set_state(own, TEST_PAD_BACK, g_pad_buttons, 0, 0, -8000, 0);
	bool read = pad != NULL && SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_lend", "the key held as it came is still held, beside the gamepad's button", read &&
		g_state.Gamepad.wButtons == (TEST_PAD_START | TEST_PAD_BACK) &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 200 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 150 &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.sThumbRX == -8000);
	TEST_CHECK("port_gamepad_lend", "the keyboard is told so, and nothing it says as the owner reaches the gamepad's state",
		port_gamepad_lend(own, 0, g_none, 0, 0, 0, 0) && SUCCEEDED(XInputGetState(pad, &g_state)) &&
		g_state.Gamepad.wButtons == (TEST_PAD_START | TEST_PAD_BACK));
	port_gamepad_beside(own, 0, g_none, 0, 0, 0, 0);
	read = SUCCEEDED(XInputGetState(pad, &g_state));
	TEST_CHECK("port_gamepad_lend", "its keys go up beside it", read && g_state.Gamepad.wButtons == TEST_PAD_BACK &&
		g_state.Gamepad.bAnalogButtons[TEST_PAD_A] == 0 && g_state.Gamepad.bAnalogButtons[TEST_PAD_B] == 150);
	TEST_CHECK("port_gamepad_lend", "a fifth gamepad gets none", port_gamepad_claim() == -1);
	port_gamepad_disconnect(own);
	XInputClose(pad);
	pad = test_fourth_while_away(own);
	port_gamepad_disconnect(2);
	TEST_CHECK("port_gamepad_lend", "one pulled out and put back gets its own port again", port_gamepad_claim() == 2);
	port_gamepad_disconnect(own);
	TEST_CHECK("port_gamepad_lend", "and so does the one beside the keyboard", port_gamepad_claim() == own);
	XInputClose(pad);
	disconnect_all_ports();
	TEST_CHECK("port_gamepad_lend", "a port that its keyboard has left is lent no more", port_gamepad_claim() == 0 &&
		port_gamepad_claim() == 1 && port_gamepad_claim() == 2 && port_gamepad_claim() == 3 && port_gamepad_claim() == -1);
	disconnect_all_ports();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
}

/* The keyboard and three gamepads have the four ports. A fourth gamepad comes into the keyboard's and is gone again, all
   between two of the keyboard's states (window_player.c can give several in one picture). That port, or -1 */
static int fourth_passes()
{
	reset_ports();
	const int own = port_gamepad_claim();
	port_gamepad_lend(own, 0, g_none, 0, 0, 0, 0);
	for (int i = 0; i < 3; i++)
		port_gamepad_claim();
	const bool came = port_gamepad_claim() == own;
	port_gamepad_disconnect(own);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
	return came ? own : -1;
}

static void test_fourth_passes()
{
	int own = fourth_passes();
	TEST_CHECK("port_gamepad_lend", "a fourth gamepad comes and goes between two of the keyboard's states: the next one is told",
		own >= 0 && port_gamepad_lend(own, TEST_PAD_START, g_key, 0, 0, 0, 0));
	port_gamepad_beside(own, TEST_PAD_START, g_key, 0, 0, 0, 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, own, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_gamepad_lend", "and the player's key plugs the keyboard in again", pad != NULL &&
		SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.Gamepad.wButtons == TEST_PAD_START);
	XInputClose(pad);

	own = fourth_passes();
	const bool fifth = own >= 0 && port_gamepad_claim() == own;
	port_gamepad_set_state(own, 0, g_none, 0, 32767, 0, 0);
	port_gamepad_lend(own, 0, g_none, 0, 0, 0, 0);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, own, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_gamepad_lend", "one that comes into the port after it is read as its player holds it", fifth && pad != NULL &&
		SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.Gamepad.sThumbLY == 32767);
	XInputClose(pad);
	disconnect_all_ports();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_insertions, &g_removals);
}

/* the way out: a gamepad's motors left running when main returns */
static void leave_motors_running()
{
	HANDLE pad = plug_in_and_open(3);
	g_feedback.Rumble.wLeftMotorSpeed = 333;
	g_feedback.Rumble.wRightMotorSpeed = 444;
	XInputSetState(pad, &g_feedback);
	port_gamepad_rumble(3, &g_left, &g_right);
	TEST_CHECK("XInputSetState", "the motors run until the program ends", pad != NULL && g_left == 333 && g_right == 444);
	g_exit_pad = pad;
}

int main()
{
	test_own_root();
	atexit(check_at_exit);
	test_no_gamepads();
	HANDLE pad = open_gamepad();
	test_first_state(pad);
	test_presses_between_reads(pad);
	check_two_taps(pad);
	check_unread_presses(pad);
	check_trigger_rest(pad);
	check_film(pad);
	check_down_list(pad);
	check_film_loading(pad);
	check_console_looks(pad);
	test_motors_and_removal(pad);
	test_backend_that_reads();
	test_keyboard_beside();
	test_many_gamepads();
	test_away();
	test_stick_reach();
	test_lent_port();
	test_fourth_passes();
	leave_motors_running();
	port_gamepad_backend_calls(NULL, backend_send_at_exit);
	g_main_returned = 1;
	/* "done" is written by check_at_exit */
	return test_failures != 0;
}
