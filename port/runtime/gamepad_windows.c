/* port/runtime/gamepad_windows.c finds and reads gamepads on Windows
   and sends motor speeds to them. It tries to find each pad a port
   among the four in input.c. It translates the library's state for
   the game's XInputGetState and sends the speeds the game requests
   with XInputSetState.

   Start at port_windows_gamepads_start. It starts port_winpad_thread,
   which searches for pads and sends motor speeds. That thread starts
   port_winpad_read_thread to poll the pads it finds.

   This file builds only on Windows. On Linux gamepad_evdev.c does
   this work through the kernel's event devices.

   The library. Windows numbers up to four gamepads from 0 to 3.
   The backend tries xinput1_4.dll, xinput1_3.dll and xinput9_1_0.dll
   in that order in the system folder. The game can run without a library.

   Both Windows and the game define XInputGetState and XInputSetState.
   Their arguments take the same space, but Windows expects a pad number
   where the game passes a handle from XInputOpen. The game's calls must
   reach input.c. To keep those names separate, the backend looks up the
   Windows calls at run time. This follows the rule in host_windows.h.

   HALO2_PORT_GAMEPAD_LIBRARY selects another library by path or name,
   including a test stand-in. XInputGetState is required. XInputSetState
   and the joystick calls are optional.
   HALO2_PORT_GAMEPADS=0 turns the backend off. On Linux it turns the
   search off. If HALO2_PORT_GAMEPAD_SCRIPT names a file, XInitDevices
   tries the script and skips the backend even if the file cannot be read.

   The mapping. The game's side comes from the game's code and is told in
   host_input.h: eight digital buttons by bit, eight analog buttons by
   index, sticks with up and right positive. The library's side is its
   documented state: a number that changes when the state does; one bit
   per button (the pad's four directions, start, back, the two stick
   presses, the two bumpers, A, B, X, Y); the two triggers from 0 to 255;
   the sticks from -32768 to 32767, up and right positive. So the pad,
   start, back and the stick presses go bit for bit, the triggers and the
   sticks go as they are, A, B, X and Y become analog buttons that are
   fully down or up, and the port's choices are the Linux backend's: the
   left bumper is the white button and the right bumper the black one;
   HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y. Library and mapped pads
   read it at a claim. Report pads read it during the search.

   Reading. The game reads the latest sample without waiting for a driver.
   A reader sleeps 8 ms between polls of library and mapped pads. This
   catches disconnects even when the game stops reading and lets input.c
   sample presses at the console's usual times during a long frame.

   Checking an empty slot or sending motor speeds can delay a read long
   enough to miss a press. A separate thread handles both jobs. It looks
   for new pads once a second. While a library pad that had a port is away,
   it checks that number four times a second. It also searches outside
   the library four times a second while a joystick that had a port is
   missing or a report pad that had a port is closed. If the reader
   thread cannot start, the search thread also polls the pads.

   Ports. A library pad tries the last port of its number. A mapped pad
   tries the last port of a matching slot (port_winpad_place). Then each
   tries the lowest free port, or the keyboard's if lent.

   Rumble. The searching thread sends a gamepad's two motor speeds when the
   game has changed them (the game's speeds and the library's are both 0 to
   65535), outside the game's thread except at exit, since the library may wait for the
   device. If the library supplies XInputSetState, the runtime asks each
   library pad to stop its motors when it is plugged in. At exit it tries
   to stop all motors before it returns.
   A busy report pad can miss the stop. Windows may leave
   a gamepad's motors running after the program that started them has ended.

   The library presents some pads only. PlayStation 4 and 5 pads, the Switch Pro
   Controller and the Joy-Con are read by their own reports
   (gamepad_reports.c), which also lets us compare their sticks with those of
   a possible copy. One that has a line in the port's own settings goes to the
   joystick reader instead. Both readers skip a pad that a launcher excludes.

   Two kinds. This file polls library pads and mapped pads. The latter
   use the older joystick calls and a map from the player, SDL or the port
   (gamepad_windows_maps.c). They have no rumble. The game ignores the
   guide button.

   A program can also present a mapped pad as a library pad. To avoid
   giving one player two ports, a new pad waits if the other kind is
   playing. After a button press, the reader waits at least 150 ms.
   It then checks for a press on any playing pad of the other kind
   from 150 ms before the new pad's press through the time of the check.
   If it finds one, the new pad waits for another press. Otherwise it
   tries to claim a port. With a port, the game gets the pad's state with
   the buttons of that press first, since it may be over by then. Without
   one, the next press asks again.
   The wait also ends when the last pad of the other kind leaves.
   A returning pad that already had a port skips the wait. */

#ifdef _WIN32

#include "host_windows_calls.h"
#include "monotonic.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "host_settings.h"

/* ---- the host's calls (kernel32.dll; names the game does not use) ---- */

PORT_IMPORT void *__stdcall LoadLibraryExA(const char *name, void *file, unsigned long flags);
PORT_IMPORT int __stdcall FreeLibrary(void *library);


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
#define PORT_WINPAD_ALL 8            /* slots 4 to 7 hold up to four pads of another kind */
#define PORT_WINPAD_TICK_MS 8        /* the threads' step */
#define PORT_WINPAD_SEARCH_MS 1000   /* between two searches for new gamepads */
#define PORT_WINPAD_RETURN_MS 250    /* and for one that was pulled out */
#define PORT_WINPAD_TWIN_MS 150      /* two presses this near may be one, seen twice */

struct port_winpad
{
	int port; /* assigned port, or -1 while disconnected or waiting for a port */
	int last_port; /* last port assigned, or -1 if none */
	int swap_xy; /* HALO2_PORT_GAMEPAD_SWAP_XY when the pad claims a port */
	struct port_winpad_state last; /* latest controls, even while waiting for a port */
	long long pressed; /* when a button last went down, in milliseconds */
	unsigned presses;  /* and how often one has */
	/* the motor speeds last sent (changed only with the send lock held) */
	unsigned sent; /* both together for the lock-free stop */
	int waits; /* plugged in, waiting for a press of its own or the other kind to leave ("Two kinds" above) */
	long long asked; /* the press that is to bring it in, or 0, */
	unsigned short asked_with; /* and the buttons that were down then */
	struct port_joypad joypad; /* one of another kind: its map */
};

static struct port_winpad port_winpads[PORT_WINPAD_ALL];
/* Guards port_winpads, but for the speeds sent. The game's frames and the
   window's thread never wait for it. The motor stop at exit takes it
   (port_winpad_finish). */
static pthread_mutex_t port_winpad_lock = PTHREAD_MUTEX_INITIALIZER;
/* one sender of motor speeds at a time, so the last speeds asked for are
   the last sent */
static pthread_mutex_t port_winpad_send_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t port_winpad_once = PTHREAD_ONCE_INIT;

static void *port_winpad_library;
static long long port_winpad_last_arrival_ms; /* when a gamepad of the library's last came */
static int port_winpad_named; /* the library is HALO2_PORT_GAMEPAD_LIBRARY's */
static char port_winpad_library_name[260];
static port_winpad_get_call port_winpad_get;
static port_winpad_set_call port_winpad_set; /* NULL: a library without motors */

/* ---- the mapping ---- */

/* whether any button bit, trigger or stick differs (the packet number
   is left out: a stand-in library may not keep one) */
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
   go down since a moment if SINCE is not zero; lock held */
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

/* Tries the last port, then the lowest free one and finally the keyboard's
   if lent. The buttons that brought a waiting gamepad in go to the game
   with the current state first, then the current state alone. With no
   free port a waiting gamepad goes on waiting. Others can try again
   when the search next checks them. The caller holds the table lock. */
static void port_winpad_claim(int number)
{
	const char *swap = port_setting("HALO2_PORT_GAMEPAD_SWAP_XY");
	struct port_winpad *pad = &port_winpads[number];
	int port = port_gamepad_claim_port(pad->last_port);
	if (port < 0)
		port = port_gamepad_claim();
	if (port < 0)
	{
		pad->asked = 0; /* (its next press asks again) */
		return;
	}
	pad->port = port;
	pad->last_port = port;
	pad->swap_xy = swap && swap[0] == '1';
	if (pad->asked)
	{
		/* a press given before port_gamepad_device waits for the game's read */
		struct port_winpad_state press = pad->last;
		press.buttons |= pad->asked_with;
		port_winpad_publish(pad, &press);
	}
	pad->waits = 0;
	pad->asked = 0;
	port_gamepad_device(port);
	port_winpad_publish(pad, &pad->last);
	if (number >= PORT_WINPAD_COUNT)
		port_winpad_tell_joypad(pad->joypad.model, port);
}

/* Takes in a gamepad and its first state and tries to get it a port.
   One that never had a port waits instead while a gamepad of the
   other kind plays, since it may be that one, shown a second time. A press of
   its own lets it try ("Two kinds" above). The caller holds the table lock. */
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

/* Reads a plugged-in gamepad once. Its state goes to its port when it changed.
   The gamepad comes out of its port when the library or the joystick calls can
   no longer read it. A waiting gamepad tries for a port here after a press of its
   own or when no gamepad of the other kind plays any more. The caller holds the
   table lock. */
static void port_winpad_read(int number)
{
	struct port_winpad *pad = &port_winpads[number];
	struct port_winpad_state state;
	const long long now = port_monotonic_ms();
	memset(&state, 0, sizeof(state));
	if (number < PORT_WINPAD_COUNT ?
		port_winpad_get((unsigned long)number, &state) != 0 :
		port_joypad_read(&pad->joypad, &state) != 0)
	{
		if (pad->port >= 0)
			port_gamepad_disconnect(pad->port);
		pad->port = -1;
		pad->presses = 0;
		pad->waits = 0;
		return;
	}
	if (state.buttons & ~pad->last.buttons)
	{
		pad->pressed = now;
		pad->presses++;
		if (pad->waits && !pad->asked)
		{
			pad->asked = now;
			pad->asked_with = state.buttons;
		}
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
			pad->asked = 0; /* possibly one press seen twice */
		else
			port_winpad_claim(number);
	}
}

/* ---- rumble ---- */

/* Sends pending reports, including start-up and lamp commands, then sends
   changed motor speeds to library pads that have a port. */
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

/* Tries to stop the motors before returning at exit. A failed write
   or a busy report pad can prevent the stop. A change of focus can
   wait for the worker's next pass. */
static void PORT_HOST_CALL port_winpad_finish(void)
{
	if (port_gamepad_ending())
		port_winpad_send_rumble();
}

/* Requests a motor stop on a crash or timeout. Since a crashed thread may hold a lock,
   the report sender limits its wait and the library speeds are checked without locking.
   A send already in progress can still finish after this stop. */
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

/* asks the library about each number with no gamepad playing or waiting
   (or only those that had a port), and plugs in the ones it finds; only
   one of the backend's threads searches */
static void port_winpad_search(int lost_only)
{
	int number;
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
	{
		struct port_winpad *pad = &port_winpads[number];
		struct port_winpad_state state;
		int skip, playing;
		pthread_mutex_lock(&port_winpad_lock);
		skip = pad->port >= 0 || pad->waits || (lost_only && pad->last_port < 0);
		pthread_mutex_unlock(&port_winpad_lock);
		if (skip)
			continue;
		/* without the lock: the library may take a while to say no */
		memset(&state, 0, sizeof(state));
		if (port_winpad_get((unsigned long)number, &state) != 0)
			continue;
		/* Ask for a stop before the game sees the pad, if the library can. */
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
		port_winpad_last_arrival_ms = port_monotonic_ms();
		playing = pad->port >= 0;
		pthread_mutex_unlock(&port_winpad_lock);
		if (playing)
			port_report_pads_beside(1, port_winpad_last_arrival_ms);
	}
}

/* Rank a slot for this joystick, with zero for an occupied slot and higher scores for better matches. */
static int port_winpad_slot_score(const struct port_winpad *pad, const struct port_joypad *joypad)
{
	if (pad->port >= 0 || pad->waits)
		return 0;
	if (pad->last_port < 0)
		return 2;
	if (pad->joypad.model != joypad->model)
		return 1;
	if (pad->joypad.id != joypad->id)
		return 3;
	return 4;
}

/* Finds a free table slot for a mapped pad, or returns -1. Among slots that had
   a port, it prefers the same model and joystick ID, then the same model.
   Next it prefers a slot that had no port, then any free slot.
   The caller holds the table lock until it fills the slot. */
static int port_winpad_place(const struct port_joypad *joypad)
{
	int number, free_one = -1, best = 0;
	for (number = PORT_WINPAD_COUNT; number < PORT_WINPAD_ALL; number++)
	{
		const int fits = port_winpad_slot_score(&port_winpads[number], joypad);
		if (fits > best)
		{
			best = fits;
			free_one = number;
		}
	}
	return free_one;
}

/* Looks for new mapped pads while there are table slots for them.
   MODELS lists the devices left to the joystick search (port_winpad_others).
   It can include unmapped or excluded models. */
static void port_winpad_search_others(const unsigned long *models, int count)
{
	static unsigned long before[PORT_HOST_PADS];
	static int count_before;
	void *library = port_winpad_named ? port_winpad_library : NULL;
	unsigned id, occupied = 0;
	int number, i, wanted = 0;
	if (count != count_before || memcmp(models, before, (size_t)count * sizeof(models[0])) != 0)
	{
		port_joypads_changed(library);
		memcpy(before, models, (size_t)count * sizeof(models[0]));
		count_before = count;
	}
	for (i = 0; i < count; i++)
		wanted += port_joypad_mapped(models[i]);
	/* One look at the table says which pads are in use. They are both taken off
	   the count and skipped below, so one that leaves during the search is not
	   counted twice. */
	pthread_mutex_lock(&port_winpad_lock);
	for (number = PORT_WINPAD_COUNT; number < PORT_WINPAD_ALL; number++)
		if (port_winpads[number].port >= 0 || port_winpads[number].waits)
		{
			occupied |= 1u << port_winpads[number].joypad.id;
			wanted--;
		}
	pthread_mutex_unlock(&port_winpad_lock);
	for (id = 0; id < PORT_JOYPAD_IDS && wanted > 0; id++)
	{
		struct port_joypad joypad;
		struct port_winpad_state state;
		if ((occupied >> id & 1) || !port_joypad_open(library, id, models, count, &joypad, &state))
			continue;
		pthread_mutex_lock(&port_winpad_lock);
		number = port_winpad_place(&joypad);
		if (number >= 0)
		{
			if (port_winpads[number].joypad.model != joypad.model)
				port_winpads[number].last_port = -1;
			port_winpads[number].joypad = joypad;
			port_winpad_found(number, &state);
		}
		pthread_mutex_unlock(&port_winpad_lock);
		if (number < 0)
			break;
		wanted--;
	}
}

/* ---- a gamepad read by its own reports that may be one of the library's ---- */

#define PORT_WINPAD_ALIKE 8192 /* a quarter of the way: a copy may have a dead zone of its own */

/* Find the first playing library pad with similar sticks and a press at or after SINCE.
   Return -1 if none matches. The caller holds the table lock. */
static int port_winpad_find_press(const short stick[4], long long since)
{
	int number;
	for (number = 0; number < PORT_WINPAD_COUNT; number++)
	{
		const struct port_winpad *pad = &port_winpads[number];
		if (pad->port >= 0 && pad->pressed && pad->pressed >= since &&
			abs(pad->last.left_x - stick[0]) < PORT_WINPAD_ALIKE && abs(pad->last.left_y - stick[1]) < PORT_WINPAD_ALIKE &&
			abs(pad->last.right_x - stick[2]) < PORT_WINPAD_ALIKE && abs(pad->last.right_y - stick[3]) < PORT_WINPAD_ALIKE)
			return number;
	}
	return -1;
}

/* Find a playing library pad with similar sticks and a press at or after since,
   in milliseconds on the steady clock. Return its number and put its last press
   time in *when. Return -1 without changing *when if no pad matches.
   Read the press time before releasing the lock so it belongs to the match. */
int port_windows_gamepad_like(const short stick[4], long long since, long long *when)
{
	int found;
	pthread_mutex_lock(&port_winpad_lock);
	found = port_winpad_find_press(stick, since);
	if (found >= 0)
		*when = port_winpads[found].pressed;
	pthread_mutex_unlock(&port_winpad_lock);
	return found;
}

unsigned port_windows_gamepad_presses(int number)
{
	unsigned presses;
	pthread_mutex_lock(&port_winpad_lock);
	presses = port_winpads[number].presses;
	pthread_mutex_unlock(&port_winpad_lock);
	return presses;
}

unsigned port_windows_gamepad_held(int port)
{
	unsigned buttons = 0;
	pthread_mutex_lock(&port_winpad_lock);
	for (int i = 0; i < PORT_WINPAD_COUNT; i++)
		if (port_winpads[i].port == port)
			buttons = port_winpads[i].last.buttons;
	pthread_mutex_unlock(&port_winpad_lock);
	return buttons;
}

int port_windows_gamepad_moves(int number, int port)
{
	struct port_winpad *pad = &port_winpads[number];
	pthread_mutex_lock(&port_winpad_lock);
	if (pad->port >= 0 && port >= 0)
	{
		port_gamepad_disconnect(port);
		if (port_gamepad_claim_port(port) == port)
		{
			port_gamepad_disconnect(pad->port);
			pad->port = pad->last_port = port;
			port_gamepad_device(port);
			port_winpad_publish(pad, &pad->last);
		}
	}
	port = pad->port;
	pthread_mutex_unlock(&port_winpad_lock);
	return port;
}

/* Return true if any of the first COUNT slots has a game port. */
static int port_winpad_any_playing(int count)
{
	int number, playing = 0;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < count; number++)
		playing |= port_winpads[number].port >= 0;
	pthread_mutex_unlock(&port_winpad_lock);
	return playing;
}

/* Warns once per unmapped model, up to eight, if no library or mapped pad
   has a port. Skip models the report reader handles or a launcher excludes. */
static void port_winpad_tell_others(const unsigned long *models, int count)
{
	static unsigned long told[8];
	static int told_count;
	const int most = (int)(sizeof(told) / sizeof(told[0]));
	int i, k;
	if (port_winpad_any_playing(PORT_WINPAD_ALL))
		return;
	for (i = 0; i < count; i++)
	{
		const unsigned long model = models[i];
		for (k = 0; k < told_count && told[k] != model; k++)
			;
		if (k < told_count || told_count == most || !port_joypad_needs_map(model))
			continue;
		told[told_count++] = model;
		fprintf(stderr, "port runtime: gamepads: Windows has a gamepad or joystick (%04lx:%04lx) that its gamepad library does not "
			"know and the port has no list of buttons for, so the game cannot use it as it is. The keyboard and the mouse play, "
			"and so does an Xbox pad; or a program that shows this pad to Windows as an Xbox pad; or give the game a line for it "
			"in HALO2_PORT_GAMEPAD_MAP, the one with " PORT_MAP_DIGITS " in its first word.\n", model >> 16, model & 0xffff,
			PORT_MAP_DIGITS_OF(model >> 16, model & 0xffff));
	}
}

/* Searches for pads outside the gamepad library and directs each to one reader's search.
   A pad the port can read by its reports goes to the joystick reader if the port's settings
   supply a map for it. Only that reader understands those maps. A launcher's map alone leaves
   the report reader in charge. Joystick calls lack rumble and can lose a wireless pad when
   the launcher switches it to the maker's native report format. */
static void port_winpad_others(void)
{
	void *library = port_winpad_named ? port_winpad_library : NULL;
	struct port_host_pad pads[PORT_HOST_PADS];
	unsigned long models[PORT_HOST_PADS];
	int listed = port_host_other_gamepads(library, pads, PORT_HOST_PADS);
	int i, count = 0, reports = 0;
	for (i = 0; i < listed && i < PORT_HOST_PADS; i++)
	{
		if (port_host_report_pad(pads[i].model) && !port_joypad_skip_reports(pads[i].model))
			reports = 1;
		else
			models[count++] = pads[i].model;
	}
	port_report_pads_beside(port_winpad_any_playing(PORT_WINPAD_COUNT), port_winpad_last_arrival_ms);
	if (reports)
		port_report_pads_search(library);
	port_winpad_search_others(models, count);
	port_winpad_tell_others(models, count);
}

/* whether a pad that the library does not present had a port and is away */
static int port_winpad_other_is_away(void)
{
	int number, away = port_report_pads_away();
	pthread_mutex_lock(&port_winpad_lock);
	for (number = PORT_WINPAD_COUNT; number < PORT_WINPAD_ALL; number++)
	{
		const struct port_winpad *pad = &port_winpads[number];
		away |= pad->last_port >= 0 && pad->port < 0 && !pad->waits;
	}
	pthread_mutex_unlock(&port_winpad_lock);
	return away;
}

static void port_winpad_step(void)
{
	struct timespec step = {0, PORT_WINPAD_TICK_MS * 1000000L};
	nanosleep(&step, NULL);
}

/* Reads each library or mapped pad that has a port or waits for one, once.
   It is not static because gamepad_windows_test.cpp calls it to step the reader. */
void port_winpad_read_all(void)
{
	int number;
	pthread_mutex_lock(&port_winpad_lock);
	for (number = 0; number < PORT_WINPAD_ALL; number++)
		if (port_winpads[number].port >= 0 || port_winpads[number].waits)
			port_winpad_read(number);
	pthread_mutex_unlock(&port_winpad_lock);
}

/* the thread that reads the plugged-in gamepads */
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

/* Return 1 if the worker started and will release its own thread resources on exit. */
static int port_winpad_start_detached(void *(*routine)(void *))
{
	pthread_t thread;
	pthread_attr_t attributes;
	int started;
	if (pthread_attr_init(&attributes) != 0)
		return 0;
	started = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
		pthread_create(&thread, &attributes, routine, NULL) == 0;
	pthread_attr_destroy(&attributes);
	return started;
}

/* the thread that searches for gamepads and sends the motor speeds. It also
   reads the gamepads if the reader thread could not start */
static void *port_winpad_thread(void *unused)
{
	long long searched = -PORT_WINPAD_SEARCH_MS, returned = 0;
	int reader_started;
	(void)unused;
	__atomic_store_n(&port_winpad_set, (port_winpad_set_call)GetProcAddress(port_winpad_library,
		"XInputSetState"), __ATOMIC_RELEASE);
	port_gamepad_backend_calls(NULL, port_winpad_finish);
	/* Start the optional reader only once its search thread exists. */
	reader_started = port_winpad_start_detached(port_winpad_read_thread);
	for (;;)
	{
		long long now = port_monotonic_ms();
		if (now - searched >= PORT_WINPAD_SEARCH_MS || now - returned >= PORT_WINPAD_RETURN_MS)
		{
			const int all = now - searched >= PORT_WINPAD_SEARCH_MS;
			port_winpad_search(!all);
			if (all || port_winpad_other_is_away())
				port_winpad_others();
			returned = now;
			if (all)
				searched = now;
		}
		if (!reader_started)
			port_winpad_read_all();
		port_winpad_send_rumble();
		port_winpad_step();
	}
	return NULL;
}

/* ---- the start ---- */

/* loads a library and finds its XInputGetState; 0 when it is not there or
   has no such call */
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
	if (port_winpad_start_detached(port_winpad_thread))
		return;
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
