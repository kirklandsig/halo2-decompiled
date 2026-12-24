/* port/runtime/gamepad_windows.c: the host input backend for gamepads on
   Windows: it asks the system's gamepad library which gamepads are plugged
   in, puts each into a free port of the runtime's four (input.c), turns
   the library's state into the state the game reads with XInputGetState,
   and sends the motor speeds the game asks for with XInputSetState. Built
   only for Windows; on Linux gamepad_evdev.c does this work on the
   kernel's event devices.

   The library. Windows has a small library for gamepads with two sticks,
   two triggers, a direction pad, ten buttons and two motors, up to four
   at a time, numbered 0 to 3. It has had three file names: xinput1_4.dll
   (part of Windows 8 and later), xinput1_3.dll (installed with older
   games) and xinput9_1_0.dll (in every Windows since Vista). The backend
   loads the first of them the system folder has, at run time, and finds
   its two calls by name. It is loaded that way, and not through an import
   library, for two reasons:
   - the library's two calls have the names of two of the game's own calls
     (XInputGetState and XInputSetState) and the same argument bytes, with
     another meaning: the library's take a gamepad's number, the game's a
     handle from XInputOpen. The game's objects must reach the runtime's
     versions (input.c), so nothing in the program may import the
     library's (host_windows.h has the rule, and the link is checked for
     it); a pointer read from the library's export table clashes with
     nothing;
   - a system without the library still runs the game, with no gamepads.
   HALO2_PORT_GAMEPAD_LIBRARY names another library with the same two
   calls, as a path or as a name the system's usual search finds: a layer
   that presents another kind of gamepad this way, or a test's stand-in.
   HALO2_PORT_GAMEPADS=0 turns the backend off (as it turns the search off
   on Linux), and a script (HALO2_PORT_GAMEPAD_SCRIPT) takes its place.

   The mapping. The game's side comes from the game's code and is told in
   gamepad_evdev.c: eight digital buttons by bit, eight analog buttons by
   index, sticks with up and right positive. The library's side is its
   documented state: a number that changes when the state does; one bit
   per button (the pad's four directions, start, back, the two stick
   presses, the two bumpers, A, B, X, Y); the two triggers from 0 to 255;
   the sticks from -32768 to 32767, up and right positive. So the pad,
   start, back and the stick presses go bit for bit, the triggers and the
   sticks go as they are, A, B, X and Y become analog buttons that are
   fully down or up, and the port's choices are the Linux backend's: the
   left bumper is the white button and the right bumper the black one;
   HALO2_PORT_GAMEPAD_SWAP_XY=1 (read when a gamepad is plugged in) swaps
   X and Y.

   Reading. The library has no events: it gives a gamepad's state when
   asked. The backend asks at two moments. Just before the game's
   XInputGetState copies a port's state (input.c calls the backend then),
   so the game reads the gamepad as it is at that moment, with nothing
   added to the time between a button and the game. And from threads of
   its own: every 8 ms for the gamepads plugged in, so that in a picture
   that takes longer than the console's a press is known at the moments the
   console would have read it (port_gamepad_device), and one that is
   unplugged is taken out of its port even when the game is not reading it;
   and once a second for the numbers with no gamepad, or four times for one
   that had a gamepad, whose player is asked to put it back (the library is
   slow to answer for those, so the game's thread never asks). The two have
   a thread each: with one thread
   for both, the plugged-in gamepads were not read while the library took
   its time over an empty number or over motor speeds, and of 20 presses of
   50 ms 6 or 7 went unseen with a library that took 100 ms.

   Ports. A gamepad found gets the port its number had when it was last
   plugged in, when that is free, and otherwise the lowest free one, so two
   that went together do not change places when they come back.

   Rumble. The searching thread sends a gamepad's two motor speeds when the
   game has changed them (the game's speeds and the library's are both 0 to
   65535), never from the game's thread, since the library may wait for the
   device. A gamepad's motors are stopped when it is plugged in, and
   port_gamepad_stop_rumble (host_input.h) stops them all before it
   returns: Windows may leave a gamepad's motors running after the program
   that started them has ended.

   Left for later: gamepads the library does not present (they speak the
   system's general game-controller interfaces only and need a map per
   model), and the guide button. The search says once of each such pad that
   it cannot be used and what helps, as long as no other pad plays: with one
   that does, it may be the same pad, shown to Windows a second time by a
   program that makes it one the library knows. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"

/* ---- the host's calls (kernel32.dll; names the game does not use) ---- */

#define PORT_IMPORT __declspec(dllimport)

typedef void (__stdcall *port_library_call)(void);
PORT_IMPORT void *__stdcall LoadLibraryA(const char *name);
PORT_IMPORT void *__stdcall LoadLibraryExA(const char *name, void *file, unsigned long flags);
PORT_IMPORT port_library_call __stdcall GetProcAddress(void *library, const char *name);
PORT_IMPORT int __stdcall FreeLibrary(void *library);

/* LoadLibraryExA: look for the library in the system folder only, so a
   file of the same name beside the program is not taken for it */
#define PORT_LOAD_FROM_SYSTEM_FOLDER 0x00000800

/* ---- the gamepad library's side ---- */

/* a gamepad's state as the library documents it (16 bytes) */
struct port_winpad_state
{
	unsigned long packet; /* changes when the state does */
	unsigned short buttons;
	unsigned char left_trigger;
	unsigned char right_trigger;
	short left_x;
	short left_y;
	short right_x;
	short right_y;
};

/* the two motors' speeds, 0 to 65535 */
struct port_winpad_motors
{
	unsigned short left;
	unsigned short right;
};

/* the library's two calls: a gamepad's number 0 to 3 and a structure; 0
   when the gamepad is there */
typedef unsigned long (__stdcall *port_winpad_get_call)(unsigned long number, struct port_winpad_state *state);
typedef unsigned long (__stdcall *port_winpad_set_call)(unsigned long number, struct port_winpad_motors *motors);

/* the library's button bits */
#define PORT_WINPAD_UP 0x0001
#define PORT_WINPAD_DOWN 0x0002
#define PORT_WINPAD_LEFT 0x0004
#define PORT_WINPAD_RIGHT 0x0008
#define PORT_WINPAD_START 0x0010
#define PORT_WINPAD_BACK 0x0020
#define PORT_WINPAD_LEFT_THUMB 0x0040
#define PORT_WINPAD_RIGHT_THUMB 0x0080
#define PORT_WINPAD_LEFT_BUMPER 0x0100
#define PORT_WINPAD_RIGHT_BUMPER 0x0200
#define PORT_WINPAD_A 0x1000
#define PORT_WINPAD_B 0x2000
#define PORT_WINPAD_X 0x4000
#define PORT_WINPAD_Y 0x8000

static const struct
{
	unsigned short library_bit;
	unsigned short game_bit;
} port_winpad_digital[] = {
	{PORT_WINPAD_UP, PORT_PAD_UP},
	{PORT_WINPAD_DOWN, PORT_PAD_DOWN},
	{PORT_WINPAD_LEFT, PORT_PAD_LEFT},
	{PORT_WINPAD_RIGHT, PORT_PAD_RIGHT},
	{PORT_WINPAD_START, PORT_PAD_START},
	{PORT_WINPAD_BACK, PORT_PAD_BACK},
	{PORT_WINPAD_LEFT_THUMB, PORT_PAD_LEFT_THUMB},
	{PORT_WINPAD_RIGHT_THUMB, PORT_PAD_RIGHT_THUMB},
};

#define PORT_WINPAD_COUNT 4          /* the library's gamepads, 0 to 3 */
#define PORT_WINPAD_TICK_MS 8        /* the threads' step */
#define PORT_WINPAD_SEARCH_MS 1000   /* between two searches for new gamepads */
#define PORT_WINPAD_RETURN_MS 250    /* and for one that was pulled out */

struct port_winpad
{
	int port; /* the game's port, or -1: not plugged in */
	int last_port; /* the port it had when it was last plugged in, or -1 */
	int swap_xy; /* HALO2_PORT_GAMEPAD_SWAP_XY when it was plugged in */
	struct port_winpad_state last; /* the state last passed on */
	/* the motor speeds last sent (changed only with the send lock held) */
	unsigned sent; /* both together for the lock-free stop */
};

static struct port_winpad port_winpads[PORT_WINPAD_COUNT];
/* the table's lock: held while a gamepad is read, by the reading thread and
   by the game's thread (never while the library is asked about an empty
   number or sent motor speeds, which may both take a while) */
static pthread_mutex_t port_winpad_lock = PTHREAD_MUTEX_INITIALIZER;
/* one sender of motor speeds at a time, so the last speeds asked for are
   the last sent */
static pthread_mutex_t port_winpad_send_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t port_winpad_once = PTHREAD_ONCE_INIT;

static void *port_winpad_library;
static int port_winpad_named; /* the library is HALO2_PORT_GAMEPAD_LIBRARY's */
static char port_winpad_library_name[260];
static port_winpad_get_call port_winpad_get;
static port_winpad_set_call port_winpad_set; /* NULL: a library without motors */

/* ---- the mapping ---- */

/* whether two states differ in what the game sees (the packet number is
   left out: a stand-in library may not keep one) */
static int port_winpad_changed(const struct port_winpad_state *a, const struct port_winpad_state *b)
{
	return a->buttons != b->buttons || a->left_trigger != b->left_trigger || a->right_trigger != b->right_trigger ||
		a->left_x != b->left_x || a->left_y != b->left_y || a->right_x != b->right_x || a->right_y != b->right_y;
}

/* hands a gamepad's state to its port, in the game's terms */
static void port_winpad_publish(const struct port_winpad *pad, const struct port_winpad_state *state)
{
	unsigned char analog[PORT_ANALOG_COUNT];
	unsigned short buttons = 0;
	unsigned short x_bit = pad->swap_xy ? PORT_WINPAD_Y : PORT_WINPAD_X;
	unsigned short y_bit = pad->swap_xy ? PORT_WINPAD_X : PORT_WINPAD_Y;
	size_t i;
	for (i = 0; i < sizeof(port_winpad_digital) / sizeof(port_winpad_digital[0]); i++)
		if (state->buttons & port_winpad_digital[i].library_bit)
			buttons |= port_winpad_digital[i].game_bit;
	analog[PORT_ANALOG_A] = state->buttons & PORT_WINPAD_A ? 0xff : 0;
	analog[PORT_ANALOG_B] = state->buttons & PORT_WINPAD_B ? 0xff : 0;
	analog[PORT_ANALOG_X] = state->buttons & x_bit ? 0xff : 0;
	analog[PORT_ANALOG_Y] = state->buttons & y_bit ? 0xff : 0;
	analog[PORT_ANALOG_BLACK] = state->buttons & PORT_WINPAD_RIGHT_BUMPER ? 0xff : 0;
	analog[PORT_ANALOG_WHITE] = state->buttons & PORT_WINPAD_LEFT_BUMPER ? 0xff : 0;
	analog[PORT_ANALOG_LEFT_TRIGGER] = state->left_trigger;
	analog[PORT_ANALOG_RIGHT_TRIGGER] = state->right_trigger;
	port_gamepad_set_state(pad->port, buttons, analog, state->left_x, state->left_y, state->right_x, state->right_y);
}

/* ---- reading ---- */

/* reads a plugged-in gamepad: its state goes to its port when it changed,
   and the gamepad comes out of its port when the library no longer has
   it; called with the table's lock */
static void port_winpad_read(int number)
{
	struct port_winpad *pad = &port_winpads[number];
	struct port_winpad_state state;
	memset(&state, 0, sizeof(state));
	if (port_winpad_get((unsigned long)number, &state) != 0)
	{
		port_gamepad_disconnect(pad->port);
		pad->port = -1;
		return;
	}
	if (port_winpad_changed(&state, &pad->last))
	{
		pad->last = state;
		port_winpad_publish(pad, &state);
	}
}

/* input.c calls this just before the game's XInputGetState copies a
   port's state */
static void PORT_HOST_CALL port_winpad_before_read(int port)
{
	int number;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
	{
		if (port_winpads[number].port == port)
		{
			port_winpad_read(number);
			break;
		}
	}
	pthread_mutex_unlock(&port_winpad_lock);
}

/* ---- rumble ---- */

/* sends every plugged-in gamepad the motor speeds the game last asked
   for, when they are not the ones last sent; also input.c's call for
   port_gamepad_stop_rumble */
static void PORT_HOST_CALL port_winpad_send_rumble(void)
{
	int number;
	if (!port_winpad_set)
		return;
	pthread_mutex_lock(&port_winpad_send_lock);
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
	{
		struct port_winpad *pad = &port_winpads[number];
		struct port_winpad_motors motors;
		unsigned short left = 0, right = 0;
		unsigned pair;
		int port;
		pthread_mutex_lock(&port_winpad_lock);
		port = pad->port;
		pthread_mutex_unlock(&port_winpad_lock);
		if (port < 0)
			continue;
		port_gamepad_rumble(port, &left, &right);
		pair = (unsigned)left | ((unsigned)right << 16);
		if (pair == __atomic_load_n(&pad->sent, __ATOMIC_RELAXED))
			continue;
		motors.left = left;
		motors.right = right;
		if (port_winpad_set((unsigned long)number, &motors) == 0)
			__atomic_store_n(&pad->sent, pair, __ATOMIC_RELAXED);
	}
	pthread_mutex_unlock(&port_winpad_send_lock);
}

/* every motor off at once, for the start-up's ways out that run no
   exit-time function (its crash report and its time limit,
   windows/start.c): zero speeds sent to each of the library's gamepad
   numbers whose speeds last sent were not zero. No lock is taken, since
   the thread that crashed may hold one; the speeds last sent are read as
   they are (a send that another thread has under way may come after this
   one, and the process ends right after either way) */
void PORT_HOST_CALL port_windows_gamepads_motors_off(void)
{
	struct port_winpad_motors motors;
	int number;
	port_winpad_set_call send = __atomic_load_n(&port_winpad_set, __ATOMIC_ACQUIRE);
	if (!send)
		return;
	motors.left = 0;
	motors.right = 0;
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
		if (__atomic_load_n(&port_winpads[number].sent, __ATOMIC_RELAXED))
			send((unsigned long)number, &motors);
}

/* ---- the search ---- */

/* asks the library about each number with no gamepad in a port (or only
   those that had one), and plugs in the ones it finds; only one of the
   backend's threads searches */
static void port_winpad_search(int lost_only)
{
	const char *swap = getenv("HALO2_PORT_GAMEPAD_SWAP_XY");
	int number;
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
	{
		struct port_winpad *pad = &port_winpads[number];
		struct port_winpad_state state;
		int plugged_in, port;
		pthread_mutex_lock(&port_winpad_lock);
		plugged_in = pad->port >= 0;
		pthread_mutex_unlock(&port_winpad_lock);
		if (plugged_in || (lost_only && pad->last_port < 0))
			continue;
		/* without the lock: the library may take a while to say no */
		memset(&state, 0, sizeof(state));
		if (port_winpad_get((unsigned long)number, &state) != 0)
			continue;
		/* its motors off before the game sees it, whatever an earlier
		   program left them at */
		if (port_winpad_set)
		{
			struct port_winpad_motors still = {0, 0};
			pthread_mutex_lock(&port_winpad_send_lock);
			port_winpad_set((unsigned long)number, &still);
			__atomic_store_n(&pad->sent, 0, __ATOMIC_RELAXED);
			pthread_mutex_unlock(&port_winpad_send_lock);
		}
		pthread_mutex_lock(&port_winpad_lock);
		/* its own port when that is free, so two gamepads that went together
		   do not change places when they come back one by one */
		port = port_gamepad_claim_port(pad->last_port);
		if (port < 0)
			port = port_gamepad_claim();
		if (port >= 0)
		{
			pad->port = port;
			pad->last_port = port;
			port_gamepad_device(port);
			pad->swap_xy = swap && swap[0] == '1';
			pad->last = state;
			port_winpad_publish(pad, &state);
		}
		pthread_mutex_unlock(&port_winpad_lock);
	}
}

/* says once of each pad that Windows has and the library does not present
   that the game cannot use it; called after a whole search */
static void port_winpad_tell_others(void)
{
	static unsigned long told[8];
	static int told_count;
	unsigned long models[8];
	const int most = (int)(sizeof(models) / sizeof(models[0]));
	int number, count, i, k, playing = 0;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
		playing |= port_winpads[number].port >= 0;
	pthread_mutex_unlock(&port_winpad_lock);
	if (playing || told_count == most)
		return;
	count = port_host_other_gamepads(port_winpad_named ? port_winpad_library : NULL, models, most);
	for (i = 0; i < count && i < most; i++)
	{
		for (k = 0; k < told_count && told[k] != models[i]; k++)
			;
		if (k < told_count || told_count == most)
			continue;
		told[told_count++] = models[i];
		fprintf(stderr, "port runtime: gamepads: Windows has a gamepad or joystick (%04lx:%04lx) that its gamepad library does not "
			"know, so the game cannot use it as it is. The keyboard and the mouse play, and so does an Xbox pad; or a program "
			"that shows this pad to Windows as an Xbox pad.\n", models[i] >> 16, models[i] & 0xffff);
	}
}

static long long port_winpad_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void port_winpad_step(void)
{
	struct timespec step = {0, PORT_WINPAD_TICK_MS * 1000000L};
	nanosleep(&step, NULL);
}

static void port_winpad_read_all(void)
{
	int number;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
		if (port_winpads[number].port >= 0)
			port_winpad_read(number);
	pthread_mutex_unlock(&port_winpad_lock);
}

/* the thread that reads the plugged-in gamepads, and does nothing the
   library may take its time over */
static void *port_winpad_read_thread(void *unused)
{
	(void)unused;
	for (;;)
	{
		port_winpad_read_all();
		port_winpad_step();
	}
	return NULL;
}

/* the thread for the rest: the search and the motors */
static void *port_winpad_thread(void *unused)
{
	long long searched = -PORT_WINPAD_SEARCH_MS, returned = 0;
	int reads_apart = 0;
	pthread_t reader;
	pthread_attr_t attributes;
	(void)unused;
	__atomic_store_n(&port_winpad_set, (port_winpad_set_call)GetProcAddress(port_winpad_library,
		"XInputSetState"), __ATOMIC_RELEASE);
	port_gamepad_backend_calls(port_winpad_before_read, port_winpad_send_rumble);
	/* Start the optional reader only once its search thread exists. */
	if (pthread_attr_init(&attributes) == 0)
	{
		if (pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0)
			reads_apart = pthread_create(&reader, &attributes, port_winpad_read_thread, NULL) == 0;
		pthread_attr_destroy(&attributes);
	}
	for (;;)
	{
		long long now = port_winpad_milliseconds();
		if (now - searched >= PORT_WINPAD_SEARCH_MS || now - returned >= PORT_WINPAD_RETURN_MS)
		{
			const int all = now - searched >= PORT_WINPAD_SEARCH_MS;
			port_winpad_search(!all);
			returned = now;
			if (all)
			{
				port_winpad_tell_others();
				searched = now;
			}
		}
		if (!reads_apart)
			port_winpad_read_all();
		port_winpad_send_rumble();
		port_winpad_step();
	}
	return NULL;
}

/* ---- the start ---- */

/* loads a library and finds its calls; 0 when it is not there or has no
   state call */
static int port_winpad_load(const char *name, int system_folder_only)
{
	void *library = system_folder_only ? LoadLibraryExA(name, NULL, PORT_LOAD_FROM_SYSTEM_FOLDER) : LoadLibraryA(name);
	port_winpad_get_call get;
	if (!library)
		return 0;
	get = (port_winpad_get_call)GetProcAddress(library, "XInputGetState");
	if (!get)
	{
		FreeLibrary(library);
		return 0;
	}
	port_winpad_library = library;
	port_winpad_get = get;
	snprintf(port_winpad_library_name, sizeof(port_winpad_library_name), "%s", name);
	return 1;
}

static void port_winpad_start_once(void)
{
	static const char *const system_names[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
	const char *enabled = getenv("HALO2_PORT_GAMEPADS");
	const char *named = getenv("HALO2_PORT_GAMEPAD_LIBRARY");
	pthread_t thread;
	pthread_attr_t attributes;
	size_t i;
	for (i = 0; i < PORT_WINPAD_COUNT; i++)
		port_winpads[i].port = port_winpads[i].last_port = -1;
	if (enabled && enabled[0] == '0')
		return;
	if (named && *named)
	{
		if (!port_winpad_load(named, 0))
		{
			fprintf(stderr, "port runtime: gamepads: %s (HALO2_PORT_GAMEPAD_LIBRARY) is not a gamepad library "
				"that loads; no gamepads\n", named);
			return;
		}
		port_winpad_named = 1;
	}
	else
	{
		for (i = 0; i < sizeof(system_names) / sizeof(system_names[0]) && !port_winpad_library; i++)
			port_winpad_load(system_names[i], 1);
		if (!port_winpad_library)
		{
			fprintf(stderr, "port runtime: gamepads: the system has no gamepad library (xinput1_4.dll, "
				"xinput1_3.dll, xinput9_1_0.dll); no gamepads\n");
			return;
		}
	}
	if (pthread_attr_init(&attributes) == 0)
	{
		int started = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
			pthread_create(&thread, &attributes, port_winpad_thread, NULL) == 0;
		pthread_attr_destroy(&attributes);
		if (started)
			return;
	}
	fprintf(stderr, "port runtime: gamepads: no thread for %s; no gamepads\n", port_winpad_library_name);
	FreeLibrary(port_winpad_library);
	port_winpad_library = NULL;
	port_winpad_get = NULL;
	port_winpad_library_name[0] = 0;
}

void port_windows_gamepads_start(void)
{
	pthread_once(&port_winpad_once, port_winpad_start_once);
}

const char *PORT_HOST_CALL port_windows_gamepad_library(void)
{
	return port_winpad_library_name[0] ? port_winpad_library_name : NULL;
}

#endif
