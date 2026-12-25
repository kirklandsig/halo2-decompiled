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
   calls (and the joystick calls, if it has them), as a path or as a name the system's usual search finds: a layer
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

   The library presents some pads only. PlayStation pads, the Switch Pro
   Controller and the Joy-Con are read by their own reports
   (gamepad_reports.c), which also lets us compare their sticks with those of
   a possible copy. One that has a line in the port's own settings goes to the
   joystick reader instead.

   Two kinds. Any other pad that Windows lists is read through the system's
   older joystick calls and a map of its buttons that the player gives
   (gamepad_windows_maps.c), into the same state, and plays like the others
   but for the motors. For one with no map the search says once that it cannot
   be used and what helps, as long as no other pad plays.

   Many players have a program that shows such a pad to Windows a second
   time, as one the library knows. Both would come here, and one pad would
   be two players. So a pad that comes while one of the other kind plays
   waits for its first press, and that press brings it in unless a button of
   the other kind went down within 150 ms: then it was one press seen twice.
   Two players who press at once are told apart at the next press. When the
   last one of the other kind is gone, the one that waits comes in. A pad
   that had a port and comes back does not wait.

   Left for later: the motors of a pad that is read by a map, and the guide
   button. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "host_settings.h"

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
#define PORT_WINPAD_ALL 8            /* and up to four of another kind behind them */
#define PORT_WINPAD_TICK_MS 8        /* the threads' step */
#define PORT_WINPAD_SEARCH_MS 1000   /* between two searches for new gamepads */
#define PORT_WINPAD_RETURN_MS 250    /* and for one that was pulled out */
#define PORT_WINPAD_TWIN_MS 150      /* two presses this near may be one, seen twice */

struct port_winpad
{
	int port; /* the game's port, or -1: not plugged in */
	int last_port; /* the port it had when it was last plugged in, or -1 */
	int swap_xy; /* HALO2_PORT_GAMEPAD_SWAP_XY when it was plugged in */
	struct port_winpad_state last; /* the state last passed on */
	long long pressed; /* when a button last went down, in milliseconds */
	unsigned presses;  /* and how often one has */
	/* the motor speeds last sent (changed only with the send lock held) */
	unsigned sent; /* both together for the lock-free stop */
	int waits; /* plugged in, and in no port until its first press ("Two kinds" above) */
	long long asked; /* the press that is to bring it in, or 0 */
	struct port_joypad joypad; /* one of another kind: its map */
};

static struct port_winpad port_winpads[PORT_WINPAD_ALL];
/* the table's lock: held while a gamepad is read, by the reading thread and
   by the game's thread (never while the library is asked about an empty
   number or sent motor speeds, which may both take a while) */
static pthread_mutex_t port_winpad_lock = PTHREAD_MUTEX_INITIALIZER;
/* one sender of motor speeds at a time, so the last speeds asked for are
   the last sent */
static pthread_mutex_t port_winpad_send_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t port_winpad_once = PTHREAD_ONCE_INIT;

static void *port_winpad_library;
static long long port_winpad_newest; /* when a gamepad of the library's last came */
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

/* ---- the ports ---- */

/* whether a gamepad of the other kind is in a port, and has had a button
   go down since a moment; lock held */
static int port_winpad_other_plays(int number, long long since)
{
	int other;
	for (other = 0; other < PORT_WINPAD_ALL; other++)
		if ((other < PORT_WINPAD_COUNT) != (number < PORT_WINPAD_COUNT) && port_winpads[other].port >= 0 &&
			port_winpads[other].pressed >= since)
			return 1;
	return 0;
}

/* says that a pad of another kind plays, and what the player can do where the
   port had to guess the order of its buttons */
static void port_winpad_tell_joypad(unsigned long model, int port)
{
	fprintf(stderr, "port runtime: gamepads: a gamepad that Windows's gamepad library does not know (%04lx:%04lx) is in port %d "
		"all the same, by a list of its buttons. It does not rumble.\n", model >> 16, model & 0xffff, port + 1);
	if (port_joypad_guessed(model))
		fprintf(stderr, "port runtime: gamepads: the list is that of PlayStation pads, since this one has as many buttons and sticks. "
			"If its buttons are in the wrong places, give the game a line for it in HALO2_PORT_GAMEPAD_MAP, the one with "
			PORT_MAP_DIGITS " in its first word.\n", PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
}

/* a gamepad into a port: its own when that is free, so two gamepads that
   went together do not change places when they come back one by one; lock
   held */
static void port_winpad_claim(int number)
{
	const char *swap = port_setting("HALO2_PORT_GAMEPAD_SWAP_XY");
	struct port_winpad *pad = &port_winpads[number];
	int port = port_gamepad_claim_port(pad->last_port);
	if (port < 0)
		port = port_gamepad_claim();
	if (port < 0)
		return;
	pad->port = port;
	pad->last_port = port;
	pad->waits = 0;
	pad->asked = 0;
	port_gamepad_device(port);
	pad->swap_xy = swap && swap[0] == '1';
	port_winpad_publish(pad, &pad->last);
	if (number >= PORT_WINPAD_COUNT)
		port_winpad_tell_joypad(pad->joypad.model, port);
}

/* a gamepad found, with its state: into a port, or one that waits for its
   first press, when it may be one that plays already, seen a second time;
   lock held */
static void port_winpad_found(int number, const struct port_winpad_state *state)
{
	struct port_winpad *pad = &port_winpads[number];
	pad->last = *state;
	pad->pressed = pad->asked = 0;
	pad->presses = 0;
	pad->waits = pad->last_port < 0 && port_winpad_other_plays(number, 0);
	if (!pad->waits)
		port_winpad_claim(number);
	else
		fprintf(stderr, "port runtime: gamepads: one more gamepad is plugged in, and may be the one that plays, shown to Windows "
			"twice. A button pressed on it alone brings it in.\n");
}

/* ---- reading ---- */

static long long port_winpad_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* reads a plugged-in gamepad: its state goes to its port when it changed,
   and the gamepad comes out of its port when the library no longer has
   it; called with the table's lock */
static void port_winpad_read(int number)
{
	struct port_winpad *pad = &port_winpads[number];
	struct port_winpad_state state;
	const long long now = port_winpad_milliseconds();
	memset(&state, 0, sizeof(state));
	if (number < PORT_WINPAD_COUNT ? port_winpad_get((unsigned long)number, &state) != 0 : port_joypad_read(&pad->joypad, &state) != 0)
	{
		if (pad->port >= 0)
			port_gamepad_disconnect(pad->port);
		pad->port = -1;
		pad->waits = 0;
		return;
	}
	if (state.buttons & ~pad->last.buttons)
	{
		pad->pressed = now;
		pad->presses++;
		if (pad->waits && !pad->asked)
			pad->asked = now;
	}
	if (port_winpad_changed(&state, &pad->last))
	{
		pad->last = state;
		if (pad->port >= 0)
			port_winpad_publish(pad, &state);
	}
	if (!pad->waits)
		return;
	if (!port_winpad_other_plays(number, 0))
		port_winpad_claim(number); /* the one it may have been is gone */
	else if (pad->asked && now - pad->asked >= PORT_WINPAD_TWIN_MS)
	{
		if (port_winpad_other_plays(number, pad->asked - PORT_WINPAD_TWIN_MS))
			pad->asked = 0; /* one press, seen twice */
		else
			port_winpad_claim(number);
	}
}

/* input.c calls this just before the game's XInputGetState copies a
   port's state */
static void PORT_HOST_CALL port_winpad_before_read(int port)
{
	int number;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < PORT_WINPAD_ALL; number++)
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
	port_report_pads_send();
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
   windows/start.c): zero speeds sent to each pad that is read by its own
   reports and to each of the library's gamepad numbers whose speeds last sent
   were not zero. No lock is waited for long, since the thread that crashed
   may hold one; the speeds last sent are read as they are (a send that
   another thread has under way may come after this one, and the process ends
   right after either way) */
void PORT_HOST_CALL port_windows_gamepads_motors_off(void)
{
	struct port_winpad_motors motors;
	int number;
	port_winpad_set_call send = __atomic_load_n(&port_winpad_set, __ATOMIC_ACQUIRE);
	port_report_pads_off();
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
	int number;
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
	{
		struct port_winpad *pad = &port_winpads[number];
		struct port_winpad_state state;
		int plugged_in;
		pthread_mutex_lock(&port_winpad_lock);
		plugged_in = pad->port >= 0 || pad->waits;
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
		port_winpad_found(number, &state);
		port_winpad_newest = port_winpad_milliseconds();
		plugged_in = pad->port >= 0;
		pthread_mutex_unlock(&port_winpad_lock);
		if (plugged_in)
			port_report_pads_beside(1, port_winpad_newest);
	}
}

/* the same for the pads of another kind: MODELS are those Windows has and
   the library does not present */
static void port_winpad_search_others(const unsigned long *models, int count)
{
	static unsigned long before[PORT_HOST_PADS];
	static int count_before;
	void *library = port_winpad_named ? port_winpad_library : NULL;
	unsigned id;
	int number, i, wanted = 0;
	if (count != count_before || memcmp(models, before, (size_t)count * sizeof(models[0])) != 0)
	{
		port_joypads_changed(library);
		memcpy(before, models, (size_t)count * sizeof(models[0]));
		count_before = count;
	}
	for (i = 0; i < count; i++)
		wanted += port_joypad_mapped(models[i]);
	for (number = PORT_WINPAD_COUNT; number < PORT_WINPAD_ALL; number++)
		wanted -= port_winpads[number].port >= 0 || port_winpads[number].waits;
	/* (the numbers are asked about only while a pad is still to be found) */
	for (id = 0; id < PORT_JOYPAD_IDS && wanted > 0; id++)
	{
		struct port_joypad joypad;
		struct port_winpad_state state;
		int free_one = -1, best = 0;
		for (number = PORT_WINPAD_COUNT; number < PORT_WINPAD_ALL; number++)
			if ((port_winpads[number].port >= 0 || port_winpads[number].waits) && port_winpads[number].joypad.id == id)
				break;
		if (number < PORT_WINPAD_ALL || !port_joypad_open(library, id, models, count, &joypad, &state))
			continue;
		/* the place it had (its number may be another one now), else one that
		   nobody had, else any */
		for (number = PORT_WINPAD_COUNT; number < PORT_WINPAD_ALL; number++)
		{
			const struct port_winpad *pad = &port_winpads[number];
			const int fits = pad->port >= 0 || pad->waits ? 0 : pad->last_port < 0 ? 2 :
				pad->joypad.model != joypad.model ? 1 : pad->joypad.id != id ? 3 : 4;
			if (fits > best)
			{
				best = fits;
				free_one = number;
			}
		}
		if (free_one < 0)
			break;
		pthread_mutex_lock(&port_winpad_lock);
		if (port_winpads[free_one].joypad.model != joypad.model)
			port_winpads[free_one].last_port = -1;
		port_winpads[free_one].joypad = joypad;
		port_winpad_found(free_one, &state);
		pthread_mutex_unlock(&port_winpad_lock);
		wanted--;
	}
}

/* ---- a gamepad read by its own reports that may be one of the library's ---- */

#define PORT_WINPAD_ALIKE 8192 /* a quarter of the way: a copy may have a dead zone of its own */

int port_windows_gamepad_like(const short stick[4], long long since, long long *when, unsigned *presses)
{
	int number, found = -1;
	pthread_mutex_lock(&port_winpad_lock);
	if (!stick)
		found = (int)since;
	for (number = 0; number < PORT_WINPAD_COUNT && found < 0; number++)
	{
		const struct port_winpad *pad = &port_winpads[number];
		if (pad->port >= 0 && pad->pressed && pad->pressed >= since &&
			abs(pad->last.left_x - stick[0]) < PORT_WINPAD_ALIKE && abs(pad->last.left_y - stick[1]) < PORT_WINPAD_ALIKE &&
			abs(pad->last.right_x - stick[2]) < PORT_WINPAD_ALIKE && abs(pad->last.right_y - stick[3]) < PORT_WINPAD_ALIKE)
			found = number;
	}
	if (found >= 0)
	{
		*when = port_winpads[found].pressed;
		*presses = port_winpads[found].presses;
	}
	pthread_mutex_unlock(&port_winpad_lock);
	return found;
}

void port_windows_gamepad_moves(int number, int port)
{
	struct port_winpad *pad = &port_winpads[number];
	pthread_mutex_lock(&port_winpad_lock);
	if (pad->port >= 0 && port_gamepad_claim_port(port) == port)
	{
		port_gamepad_disconnect(pad->port);
		pad->port = pad->last_port = port;
		port_gamepad_device(port);
		port_winpad_publish(pad, &pad->last);
	}
	pthread_mutex_unlock(&port_winpad_lock);
}

/* says once of each pad that Windows has and the library does not present
   that the game cannot use it; called after a whole search */
static void port_winpad_tell_others(const unsigned long *models, int count)
{
	static unsigned long told[8];
	static int told_count;
	const int most = (int)(sizeof(told) / sizeof(told[0]));
	int number, i, k, playing = 0;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < PORT_WINPAD_ALL; number++)
		playing |= port_winpads[number].port >= 0;
	pthread_mutex_unlock(&port_winpad_lock);
	for (i = 0; i < count && !playing; i++)
	{
		const unsigned long model = models[i];
		for (k = 0; k < told_count && told[k] != model; k++)
			;
		if (k < told_count || told_count == most || port_joypad_mapped(model) || port_host_report_pad(model))
			continue;
		told[told_count++] = model;
		fprintf(stderr, "port runtime: gamepads: Windows has a gamepad or joystick (%04lx:%04lx) that its gamepad library does not "
			"know and the port has no list of buttons for, so the game cannot use it as it is. The keyboard and the mouse play, "
			"and so does an Xbox pad; or a program that shows this pad to Windows as an Xbox pad; or give the game a line for it "
			"in HALO2_PORT_GAMEPAD_MAP, the one with " PORT_MAP_DIGITS " in its first word.\n", model >> 16, model & 0xffff,
			PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
	}
}

/* A pad must go to just one reader. One that the port reads by its own
   reports goes to the joystick reader where a line in the port's own settings
   says how to read it, since that one alone knows such lines. What a launcher
   sets is no reason: the joystick calls have no motors, and say nothing of a
   pad without a cable once the launcher has it report in the maker's own
   form. */
static void port_winpad_others(void)
{
	void *library = port_winpad_named ? port_winpad_library : NULL;
	struct port_host_pad pads[PORT_HOST_PADS];
	unsigned long models[PORT_HOST_PADS];
	int listed = port_host_other_gamepads(library, pads, PORT_HOST_PADS);
	int i, count = 0, playing = 0, reports = 0;
	for (i = 0; i < listed && i < PORT_HOST_PADS; i++)
	{
		if (port_host_report_pad(pads[i].model) && !port_joypad_chosen(pads[i].model))
			reports = 1;
		else
			models[count++] = pads[i].model;
	}
	pthread_mutex_lock(&port_winpad_lock);
	for (i = 0; i < PORT_WINPAD_COUNT; i++)
		playing |= port_winpads[i].port >= 0;
	pthread_mutex_unlock(&port_winpad_lock);
	port_report_pads_beside(playing, port_winpad_newest);
	if (reports)
		port_report_pads_search(library);
	port_winpad_search_others(models, count);
	port_winpad_tell_others(models, count);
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
	for (number = 0; number < PORT_WINPAD_ALL; number++)
		if (port_winpads[number].port >= 0 || port_winpads[number].waits)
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
				port_winpad_others();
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
	const char *enabled = port_setting("HALO2_PORT_GAMEPADS");
	const char *named = port_setting("HALO2_PORT_GAMEPAD_LIBRARY");
	pthread_t thread;
	pthread_attr_t attributes;
	size_t i;
	for (i = 0; i < PORT_WINPAD_ALL; i++)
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
