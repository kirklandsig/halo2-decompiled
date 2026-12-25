/* port/runtime/input.c: the input device calls (XInitDevices,
   XGetDeviceChanges, XInputOpen, XInputClose, XInputGetCapabilities,
   XInputGetState, XInputSetState) over four gamepad slots that a host
   input backend fills (port_gamepad_* below, declared in host_input.h).
   The runtime's own backends start with XInitDevices: on Linux the one
   that reads the kernel's event devices (gamepad_evdev.c), on Windows the
   one that asks the system's gamepad library (gamepad_windows.c); with no
   gamepad found the runtime reports none, which is how the game starts
   with none plugged in. A run with no input device can replay a script
   into the first port instead (gamepad_script.c,
   HALO2_PORT_GAMEPAD_SCRIPT).

   What the callers rely on (input_gamepads.cpp):
   - XGetDeviceChanges returns nonzero when gamepads came or went since the
     last call, with one bit per port in the insertion and removal masks
     (input_update_device_changes); for memory units only the result is
     used (the game keeps no memory units on the port: always none).
   - XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL) returns a
     handle or NULL; XInputGetCapabilities returns ERROR_SUCCESS with
     SubType XINPUT_DEVSUBTYPE_GC_GAMEPAD (1) or _ALT (2).
   - input_read_gamepads tests XInputGetState with SUCCEEDED, so a failure must
     have the top bit set: the port returns E_FAIL then.
   - input_send_rumble sends rumble again only when the request's status is
     ERROR_SUCCESS and waits while it is ERROR_IO_PENDING; the port takes a
     request at once and marks it ERROR_SUCCESS. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#endif

#include "runtime.h"
#include "monotonic.h"

#ifdef __APPLE__
/* port/macos/host/gamepad_mac.c: looks at the gamepads, once a frame, with
   one plugged in or none */
void PORT_HOST_CALL port_mac_gamepads_poll(void);
#endif

/* the device types the game names (system_input.h): the port's own objects,
   told apart by address */
struct port_xdevice_type
{
	int port_kind;
};
struct port_xdevice_type port_xdevice_gamepad = {1};
struct port_xdevice_type port_xdevice_memory_unit = {2};
struct port_xdevice_type port_xdevice_voice_microphone = {3};
struct port_xdevice_type port_xdevice_voice_headphone = {4};

#define PORT_GAMEPAD_PORTS 4

/* A button's presses, as the game is to see them (port_input_look,
   port_input_taken). The eight analog buttons come first, then the sixteen
   bits of the others */
#define PORT_INPUT_BUTTONS (8 + 16)
struct port_input_button
{
	BYTE down; /* as the last look had it */
	BYTE given; /* as the game's last read had it */
	BYTE waiting; /* presses the game has not had yet, two at most */
	BYTE highest; /* an analog button's highest value in those presses */
	BYTE threshold; /* an analog button is down above this */
	BYTE held_over; /* down since the player was away: up for the game until it is let go */
};

struct port_input_presses
{
	struct port_input_button button[PORT_INPUT_BUTTONS];
	uint64_t look; /* the console's last look (port_input_console_looks) */
	uint64_t read; /* the game's last read; both in nanoseconds, 0: none yet */
};

/* the console's game reads its gamepads once a picture, and a picture lasts
   two of the television's fields: nanoseconds at 59.94 fields a second, and
   at the 50 of the 50 Hz standard (port_video_fifty) */
#define PORT_INPUT_PICTURE_60 33366667ull
#define PORT_INPUT_PICTURE_50 40000000ull
static uint64_t port_input_picture = PORT_INPUT_PICTURE_60;
/* a game that read nothing for longer than this was not in a long frame but
   away (a level's loading), as the console's game is then */
#define PORT_INPUT_AWAY 1000000000ull

/* a trigger that reads this or less, of 255, is let go. The game takes any
   value above 0 for a pull until the trigger has been pulled well down once,
   and forgets that at each map's start (input_read_gamepads, whose threshold
   begins at 0): the console's gamepads rest at 0, and a PC's may rest a
   little above it, worn or by its make, which held the trigger down from the
   start and ended each film at once. The number is the port's choice, an
   eighth of the way */
#define PORT_INPUT_TRIGGER_REST 30

struct port_gamepad
{
	int connected;
	int device; /* a real gamepad's (port_gamepad_device) */
	XINPUT_STATE state;
	WORD rumble_left;
	WORD rumble_right;
	struct port_input_presses presses;
};

static struct port_gamepad port_gamepads[PORT_GAMEPAD_PORTS];
/* a keyboard and mouse that play in a gamepad's port beside it
   (port_gamepad_beside); lock held */
static struct
{
	int there;
	struct port_input_gamepad state;
	struct port_input_presses presses;
} port_gamepad_second[PORT_GAMEPAD_PORTS];
/* the port whose keyboard lets a gamepad in when no other port is free
   (port_gamepad_lend), or -1; lock held */
static int port_gamepad_lent = -1;
static DWORD port_gamepad_insertions;
static DWORD port_gamepad_removals;
static pthread_mutex_t port_input_lock = PTHREAD_MUTEX_INITIALIZER;
/* the ports whose gamepad the player is away from (port_gamepad_away) */
static unsigned port_gamepad_away_ports;
/* the calls of a backend that reads its devices when asked
   (port_gamepad_backend_calls), copied under the input lock */
static void (PORT_HOST_CALL *port_gamepad_before_read)(int port);
static void (PORT_HOST_CALL *port_gamepad_send_rumble)(void);
/* the call before a read kept for each port (port_gamepad_port_calls);
   lock held */
static void (PORT_HOST_CALL *port_gamepad_port_before_read[PORT_GAMEPAD_PORTS])(int port);
/* each port's changes of state (port_gamepad_set_state) since the program
   started, and the change the game's last read of the port gave it: the
   scripted gamepad's tap waits for a read of its press
   (port_gamepad_state_read). Kept apart from the slots, which a plug-in
   clears, so the numbers only grow; lock held */
static unsigned long port_gamepad_changes[PORT_GAMEPAD_PORTS];
static unsigned long port_gamepad_read_change[PORT_GAMEPAD_PORTS];
/* a film is shown (port_gamepad_film), since when (milliseconds), how often
   the presses that were over have been forgotten for one, and what the
   last two reads of each of the game's ports gave it, the newest first; lock held */
static int port_input_film;
static uint64_t port_input_film_from;
static unsigned port_input_forgets;
static struct port_input_gamepad port_input_given[PORT_GAMEPAD_PORTS][2];
/* which gamepad the game reads as its first, second, third and fourth: each
   as its own port, until the first press ("who is player one", below); and
   whether that has been. Lock held */
static int port_input_seats[PORT_GAMEPAD_PORTS] = {0, 1, 2, 3};
static int port_input_seated;

/* ---- the backend's side ---- */

void PORT_HOST_CALL port_gamepad_connect(int port)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	if (!port_gamepads[port].connected)
	{
		memset(&port_gamepads[port], 0, sizeof(port_gamepads[port]));
		port_gamepads[port].connected = 1;
		/* (a gamepad that joins the keyboard: the game has the port open) */
		if (!port_gamepad_second[port].there)
			port_gamepad_insertions |= 1u << port;
	}
	pthread_mutex_unlock(&port_input_lock);
}

void PORT_HOST_CALL port_gamepad_disconnect(int port)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	if (port_gamepad_lent == port)
		port_gamepad_lent = -1;
	if (port_gamepads[port].connected)
	{
		port_gamepads[port].connected = 0;
		/* a keyboard beside it goes too, until its next key: the player is
		   not at it, and the game pauses and asks as it would have */
		port_gamepad_second[port].there = 0;
		port_gamepad_removals |= 1u << port;
		port_gamepad_insertions &= ~(1u << port);
	}
	port_gamepad_port_before_read[port] = NULL;
	pthread_mutex_unlock(&port_input_lock);
}

/* plugs a gamepad into the lowest free one of some ports (a bit each) */
static int port_gamepad_take(unsigned ports)
{
	int port, result = -1;
	/* the scripted gamepads' ports stay theirs (host_input.h): the first,
	   and each pad the script's file names */
	unsigned script_ports = port_gamepad_script_ports();
	pthread_mutex_lock(&port_input_lock);
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
	{
		if (!port_gamepads[port].connected && (ports & ~script_ports & (1u << port)))
		{
			memset(&port_gamepads[port], 0, sizeof(port_gamepads[port]));
			port_gamepads[port].connected = 1;
			if (!port_gamepad_second[port].there)
				port_gamepad_insertions |= 1u << port;
			result = port;
			break;
		}
	}
	/* every port is taken, one of them by a keyboard that lends it: the
	   keyboard goes beside the new gamepad, with what it holds. The game has
	   the port open, so nothing is plugged in for it */
	if (result < 0 && port_gamepad_lent >= 0 && (ports & ~script_ports & (1u << port_gamepad_lent)))
	{
		result = port_gamepad_lent;
		port_gamepad_lent = -1;
		port_gamepad_second[result].there = 1;
		port_gamepad_second[result].state = port_gamepads[result].state.Gamepad;
		port_gamepad_second[result].presses = port_gamepads[result].presses;
		memset(&port_gamepads[result], 0, sizeof(port_gamepads[result]));
		port_gamepads[result].connected = 1;
		/* the keyboard's port was none the player is away from; the new
		   gamepad's is one, as long as the others' are */
		if (port_gamepad_away_ports)
			port_gamepad_away_ports |= 1u << result;
	}
	pthread_mutex_unlock(&port_input_lock);
	return result;
}

int PORT_HOST_CALL port_gamepad_claim(void)
{
	return port_gamepad_take(~0u);
}

int port_gamepad_claim_port(int port)
{
	return port >= 0 && port < PORT_GAMEPAD_PORTS ? port_gamepad_take(1u << port) : -1;
}

void PORT_HOST_CALL port_gamepad_device(int port)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	port_gamepads[port].device = 1;
	pthread_mutex_unlock(&port_input_lock);
}

/* whether an analog button's new value has it down, by the game's own rule
   (input_read_gamepads, input_gamepads.cpp): it is up again 0x20 below its
   highest and down 0x40 above its lowest, so a trigger that is pulled again
   from half way counts as two pulls */
static int port_input_analog_down(struct port_input_button *button, BYTE value)
{
	int down = value > button->threshold;
	if (down)
	{
		if (value > 0x20 && value - 0x20 > button->threshold)
			button->threshold = (BYTE)(value - 0x20);
	}
	else if (value + 0x40 < button->threshold)
		button->threshold = (BYTE)(value + 0x40);
	return down;
}

/* one look at a source as it is: a button that is down and was not at the
   look before is a press. Of the presses the game has not had it is owed
   the first and one more, no longer a row; lock held */
static void port_input_look(struct port_input_presses *presses, const struct port_input_gamepad *pad)
{
	int i;
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
	{
		struct port_input_button *button = &presses->button[i];
		const int down = i < 8 ? port_input_analog_down(button, pad->bAnalogButtons[i]) : pad->wButtons >> (i - 8) & 1;
		if (down && !button->down && button->waiting < (button->given ? 1 : 2))
			button->waiting++;
		if (!down)
			button->held_over = 0;
		button->down = (BYTE)down;
		if (i < 8 && down && pad->bAnalogButtons[i] > button->highest)
			button->highest = pad->bAnalogButtons[i];
	}
}

/* the looks the console's game would have had at a real gamepad up to NOW,
   one a picture since the last read; the source has been as PAD says since
   its last change. lock held.

   At the console's pace there are none between two of the game's reads:
   what a player does between them the game does not see, as there. A tap
   shorter than a picture is seen when it is down at a read and lost when it
   is not, and a button let go and pressed again between two reads stays
   down. In a longer frame the console would have read once or more in the
   middle, and these looks keep what it would have seen for the next reads
   (port_input_taken) */
static void port_input_console_looks(struct port_input_presses *presses, const struct port_input_gamepad *pad, uint64_t now)
{
	if (!presses->read || now < presses->look + port_input_picture)
		return;
	presses->look += (now - presses->look) / port_input_picture * port_input_picture;
	port_input_look(presses, pad); /* (nothing changed: one look is as good as several) */
}

/* a source's new state in place of its last one, since WHEN; lock held. A
   real gamepad is looked at as the console would have, before the change
   comes in. Any other source (a script, a program's presses, keys that hold
   a press until it is read) is looked at at every change, so each of its
   presses counts */
static void port_input_change(struct port_input_presses *presses, int device, uint64_t when, struct port_input_gamepad *pad,
	WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y)
{
	int i;
	if (device)
		port_input_console_looks(presses, pad, when);
	pad->wButtons = buttons;
	memcpy(pad->bAnalogButtons, analog, sizeof(pad->bAnalogButtons));
	for (i = 6; i < 8; i++)
		if (analog[i] <= PORT_INPUT_TRIGGER_REST)
			pad->bAnalogButtons[i] = 0;
	pad->sThumbLX = left_x;
	pad->sThumbLY = left_y;
	pad->sThumbRX = right_x;
	pad->sThumbRY = right_y;
	if (!device)
		port_input_look(presses, pad);
}

/* the game's read of a source: its state, with the presses the game has not
   had yet; lock held.

   With none waiting every button is read as it is: one that is held is down
   at every read, however long the frames. A press that waits is given as
   down once, at the highest value it had if it is over. Where the read
   before gave the button as down too, the game would take the second press
   for the first one still held, so this read gives it as up and the next one
   as down: the player did let go between the two.

   A game that was away saw nothing on the console either: what was pressed
   and let go in that time is lost. A script's presses are a test's, whose
   pictures can take seconds, so one of those is left */
static struct port_input_gamepad port_input_taken(struct port_input_presses *presses, int device, const struct port_input_gamepad *pad)
{
	struct port_input_gamepad taken = *pad;
	const uint64_t now = port_monotonic_ns();
	const int away = presses->read && now - presses->read > PORT_INPUT_AWAY;
	int i;
	if (device && !away)
		port_input_console_looks(presses, pad, now);
	if (away)
		for (i = 0; i < PORT_INPUT_BUTTONS; i++)
			if (presses->button[i].waiting > (device ? 0 : 1))
				presses->button[i].waiting = device ? 0 : 1;
	port_input_look(presses, pad); /* this read's own */
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
	{
		struct port_input_button *button = &presses->button[i];
		if (!button->waiting)
			button->given = button->down;
		else if (button->given)
		{
			button->given = 0;
			if (i < 8)
				taken.bAnalogButtons[i] = 0;
			else
				taken.wButtons &= (WORD)~(1u << (i - 8));
		}
		else
		{
			button->given = 1;
			button->waiting--;
			if (i >= 8)
				taken.wButtons |= (WORD)(1u << (i - 8));
			else if (!button->down)
				taken.bAnalogButtons[i] = button->highest;
		}
		if (i < 8 && !button->waiting)
			button->highest = button->down ? pad->bAnalogButtons[i] : 0;
	}
	presses->read = now;
	presses->look = now;
	return taken;
}

/* a gamepad's state as the game is to have it: all let go while the player
   is away from it, and after that without the buttons still held from then.
   Such a button was given as up, so its next press comes at once; lock held */
static void port_input_leave_out(struct port_input_presses *presses, struct port_input_gamepad *taken, int away)
{
	int i;
	if (away)
		memset(taken, 0, sizeof(*taken));
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		if (away || presses->button[i].held_over)
		{
			presses->button[i].given = 0;
			if (i < 8)
				taken->bAnalogButtons[i] = 0;
			else
				taken->wButtons &= (WORD)~(1u << (i - 8));
		}
}

/* whether a press waits for the game's next reads; lock held */
static int port_input_waiting(const struct port_input_presses *presses)
{
	int i;
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		if (presses->button[i].waiting)
			return 1;
	return 0;
}

/* the presses that are over and that the game has not had: none from now on
   (port_gamepad_film); a button still down stays so. Lock held */
static void port_input_forget(void)
{
	int port, i;
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
		for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		{
			port_gamepads[port].presses.button[i].waiting = 0;
			port_gamepad_second[port].presses.button[i].waiting = 0;
		}
	port_input_forgets++;
}

void PORT_HOST_CALL port_gamepad_film(int shown)
{
	pthread_mutex_lock(&port_input_lock);
	port_input_film = shown;
	port_input_film_from = port_monotonic_ns();
	if (shown)
		port_input_forget();
	pthread_mutex_unlock(&port_input_lock);
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	extern void port_android_film(int shown);
	port_android_film(shown);
#endif
}

int port_gamepad_film_shown(void)
{
	int shown;
	pthread_mutex_lock(&port_input_lock);
	shown = port_input_film;
	pthread_mutex_unlock(&port_input_lock);
	return shown;
}

unsigned PORT_HOST_CALL port_gamepad_forgotten(void)
{
	unsigned forgets;
	pthread_mutex_lock(&port_input_lock);
	forgets = port_input_forgets;
	pthread_mutex_unlock(&port_input_lock);
	return forgets;
}

/* a film hid a loading in which the game read nothing: the console's game
   had none of the presses made meanwhile. Lock held, before a port's read */
static void port_input_film_read(int port)
{
	uint64_t last = port_gamepads[port].presses.read;
	if (port_gamepad_second[port].presses.read > last)
		last = port_gamepad_second[port].presses.read;
	if (port_input_film_from > last)
		last = port_input_film_from;
	if (port_input_film && port_monotonic_ns() - last > PORT_INPUT_AWAY)
		port_input_forget();
}

int PORT_HOST_CALL port_gamepad_down(char *text, unsigned size)
{
	static const char *const names[PORT_INPUT_BUTTONS] = {"a", "b", "x", "y", "black", "white", "left trigger",
		"right trigger", "up", "down", "left", "right", "start", "back", "left stick", "right stick"};
	unsigned used = 0;
	int port, i, count = 0;
	if (size)
		text[0] = 0;
	pthread_mutex_lock(&port_input_lock);
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
		for (i = 0; i < 16; i++)
		{
			const struct port_input_gamepad *given = port_input_given[port];
			int value = i < 8 ? given[0].bAnalogButtons[i] : given[0].wButtons >> (i - 8) & 1;
			if (i < 8 && given[1].bAnalogButtons[i] > value)
				value = given[1].bAnalogButtons[i];
			if (!value)
				continue;
			if (used < size)
				used += (unsigned)snprintf(text + used, size - used, i < 8 ? "%sgamepad %d: %s (%d)" : "%sgamepad %d: %s",
					count ? ", " : "", port + 1, names[i], value);
			count++;
		}
	pthread_mutex_unlock(&port_input_lock);
	return count;
}

void PORT_HOST_CALL port_gamepad_set_state(int port, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state_at(port, 0, buttons, analog, left_x, left_y, right_x, right_y);
}

/* a gamepad's new state; lock held */
static void port_gamepad_change(int port, uint64_t when, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y)
{
	port_input_change(&port_gamepads[port].presses, port_gamepads[port].device, when ? when : port_monotonic_ns(),
		&port_gamepads[port].state.Gamepad, buttons, analog, left_x, left_y, right_x, right_y);
	/* the first word counts the changes (the port's choice; the game does
	   not read it) */
	port_gamepads[port].state.port_unknown00++;
	port_gamepad_changes[port]++;
}

void port_gamepad_set_state_at(int port, uint64_t when, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	port_gamepad_change(port, when, buttons, analog, left_x, left_y, right_x, right_y);
	pthread_mutex_unlock(&port_input_lock);
}

int PORT_HOST_CALL port_gamepad_lend(int port, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y)
{
	int beside;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return 0;
	pthread_mutex_lock(&port_input_lock);
	beside = port_gamepad_second[port].there;
	if (!beside)
	{
		port_gamepad_lent = port;
		port_gamepad_change(port, 0, buttons, analog, left_x, left_y, right_x, right_y);
	}
	pthread_mutex_unlock(&port_input_lock);
	return beside;
}

void PORT_HOST_CALL port_gamepad_beside(int port, WORD buttons, const BYTE analog[8], short left_x, short left_y, short right_x, short right_y)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	if (!port_gamepad_second[port].there)
	{
		/* no key of the time before counts */
		memset(&port_gamepad_second[port], 0, sizeof(port_gamepad_second[port]));
		port_gamepad_second[port].there = 1;
		if (!port_gamepads[port].connected)
		{
			memset(&port_gamepads[port], 0, sizeof(port_gamepads[port]));
			port_gamepad_insertions |= 1u << port;
		}
	}
	port_input_change(&port_gamepad_second[port].presses, 0, 0, &port_gamepad_second[port].state, buttons, analog, left_x, left_y, right_x, right_y);
	port_gamepad_changes[port]++;
	pthread_mutex_unlock(&port_input_lock);
}

int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	int there;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return 0;
	pthread_mutex_lock(&port_input_lock);
	there = port_gamepad_second[port].there;
	pthread_mutex_unlock(&port_input_lock);
	return there;
}

/* a gamepad's state with the keyboard's: every button either holds, and of
   each stick the source that pushes it further; lock held */
static void port_gamepad_join(struct port_input_gamepad *pad, const struct port_input_gamepad *second)
{
	long one, two;
	int i;
	pad->wButtons |= second->wButtons;
	for (i = 0; i < 8; i++)
		if (second->bAnalogButtons[i] > pad->bAnalogButtons[i])
			pad->bAnalogButtons[i] = second->bAnalogButtons[i];
	one = (pad->sThumbLX < 0 ? -(long)pad->sThumbLX : pad->sThumbLX) + (pad->sThumbLY < 0 ? -(long)pad->sThumbLY : pad->sThumbLY);
	two = (second->sThumbLX < 0 ? -(long)second->sThumbLX : second->sThumbLX) + (second->sThumbLY < 0 ? -(long)second->sThumbLY : second->sThumbLY);
	if (two > one)
	{
		pad->sThumbLX = second->sThumbLX;
		pad->sThumbLY = second->sThumbLY;
	}
	one = (pad->sThumbRX < 0 ? -(long)pad->sThumbRX : pad->sThumbRX) + (pad->sThumbRY < 0 ? -(long)pad->sThumbRY : pad->sThumbRY);
	two = (second->sThumbRX < 0 ? -(long)second->sThumbRX : second->sThumbRX) + (second->sThumbRY < 0 ? -(long)second->sThumbRY : second->sThumbRY);
	if (two > one)
	{
		pad->sThumbRX = second->sThumbRX;
		pad->sThumbRY = second->sThumbRY;
	}
}

int port_gamepad_connected(int port)
{
	int connected;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return 0;
	pthread_mutex_lock(&port_input_lock);
	connected = port_gamepads[port].connected;
	pthread_mutex_unlock(&port_input_lock);
	return connected;
}

int PORT_HOST_CALL port_gamepad_state_read(int port)
{
	int read;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return 0;
	pthread_mutex_lock(&port_input_lock);
	read = port_gamepad_read_change[port] == port_gamepad_changes[port] && !port_input_waiting(&port_gamepads[port].presses) &&
		!port_input_waiting(&port_gamepad_second[port].presses);
	pthread_mutex_unlock(&port_input_lock);
	return read;
}

/* whether the player is away from a port's gamepad (port_gamepad_away). The
   scripts' ports are asked for outside the lock: before a script starts its
   file is read for them */
static int port_gamepad_is_away(int port)
{
	int away;
	pthread_mutex_lock(&port_input_lock);
	away = port_gamepad_away_ports >> port & 1;
	pthread_mutex_unlock(&port_input_lock);
	return away && !(port_gamepad_script_ports() >> port & 1);
}

void PORT_HOST_CALL port_gamepad_rumble(int port, WORD *left, WORD *right)
{
	int away;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	away = port_gamepad_is_away(port);
	pthread_mutex_lock(&port_input_lock);
	*left = away ? 0 : port_gamepads[port].rumble_left;
	*right = away ? 0 : port_gamepads[port].rumble_right;
	pthread_mutex_unlock(&port_input_lock);
}

void PORT_HOST_CALL port_gamepad_away(unsigned ports)
{
	void (PORT_HOST_CALL *send)(void);
	unsigned back;
	int port, i;
	ports &= (1u << PORT_GAMEPAD_PORTS) - 1;
	pthread_mutex_lock(&port_input_lock);
	back = port_gamepad_away_ports & ~ports;
	i = port_gamepad_away_ports != ports;
	port_gamepad_away_ports = ports;
	if (!i)
	{
		pthread_mutex_unlock(&port_input_lock);
		return;
	}
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
	{
		/* (a real gamepad was looked at last when the game read it) */
		if (back >> port & 1)
			port_input_look(&port_gamepads[port].presses, &port_gamepads[port].state.Gamepad);
		for (i = 0; i < PORT_INPUT_BUTTONS && back >> port & 1; i++)
		{
			struct port_input_button *button = &port_gamepads[port].presses.button[i];
			button->held_over = button->down;
			button->given = button->waiting = 0;
		}
	}
	send = port_gamepad_send_rumble;
	pthread_mutex_unlock(&port_input_lock);
	/* the motors, at once (outside the lock, as port_gamepad_stop_rumble) */
	if (send)
		send();
}

void PORT_HOST_CALL port_gamepad_backend_calls(void (PORT_HOST_CALL *before_read)(int port),
	void (PORT_HOST_CALL *send_rumble)(void))
{
	pthread_mutex_lock(&port_input_lock);
	port_gamepad_before_read = before_read;
	port_gamepad_send_rumble = send_rumble;
	pthread_mutex_unlock(&port_input_lock);
}

void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before_read)(int port))
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	port_gamepad_port_before_read[port] = before_read;
	pthread_mutex_unlock(&port_input_lock);
}

void PORT_HOST_CALL port_gamepad_stop_rumble(void)
{
	void (PORT_HOST_CALL *send)(void);
	int port;
	pthread_mutex_lock(&port_input_lock);
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
	{
		port_gamepads[port].rumble_left = 0;
		port_gamepads[port].rumble_right = 0;
	}
	send = port_gamepad_send_rumble;
	pthread_mutex_unlock(&port_input_lock);
	/* outside the lock: the backend reads the speeds back through
	   port_gamepad_rumble */
	if (send)
		send();
}

/* the way out: every motor stopped when the program ends through exit (a
   host may leave a gamepad's motors running after the program that
   started them has ended, where the console stops them with its power).
   Registered by the first XInitDevices, so it runs before every exit-time
   function registered earlier: the port's end of a run (port/link/
   start.cpp's on_exit, registered before the game's main function runs)
   ends the process at once, and would otherwise come first.

   From here on the motors stay stopped (port_input_ending): the thread
   that runs the exit-time functions need not be the game's. After Ctrl+C
   on Windows it is one the start-up made, and the game's own thread goes
   on with its frames until the process ends; a speed it asked for after
   this stop would be sent by the backend and left running. */
static int port_input_ending;

int port_gamepad_ending(void)
{
	int ending;
	pthread_mutex_lock(&port_input_lock);
	ending = port_input_ending;
	pthread_mutex_unlock(&port_input_lock);
	return ending;
}

static void port_input_at_exit(void)
{
	pthread_mutex_lock(&port_input_lock);
	port_input_ending = 1;
	pthread_mutex_unlock(&port_input_lock);
	port_gamepad_stop_rumble();
}

static pthread_once_t port_input_exit_once = PTHREAD_ONCE_INIT;

static void port_input_register_exit(void)
{
	atexit(port_input_at_exit);
}

/* ---- who is player one ----

   The game remembers for each of its ports which profile was played there
   last, and offers that one first. The keyboard and a gamepad have ports by the
   order in which they came: a gamepad that was plugged in before the start is
   first and the keyboard second, and one that is switched on later the other
   way round. So a player alone would be offered no profile, now and then. On a
   console the player chooses the port; here the first press at the title does,
   of start or A, which open it: whoever makes it, the keyboard or a gamepad, is
   the game's first gamepad from then on, and the one that was first takes that
   one's place.

   Until then the game reads the others as still, since it must not see the
   press where it came. Any other button chooses nothing (a click into the window
   is one), nor does a press that ends a film. A gamepad script has its own order,
   and so has a program in which the keyboard has no port to itself. */

/* the two buttons, in a gamepad's record of presses */
#define PORT_INPUT_A 0
#define PORT_INPUT_START (8 + 4)

/* whether the first press is still to come; lock held */
static int port_input_is_unseated(void)
{
	return !port_input_seated && port_gamepad_lent >= 0 && !port_input_film;
}

/* the game's port that reads a gamepad; lock held */
static int port_input_seat_of(int port)
{
	int seat = 0;
	while (port_input_seats[seat] != port)
		seat++;
	return seat;
}

int PORT_HOST_CALL port_gamepad_seat(int port)
{
	int seat;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return port;
	pthread_mutex_lock(&port_input_lock);
	seat = port_input_seat_of(port);
	pthread_mutex_unlock(&port_input_lock);
	return seat;
}

/* the ports of a mask as the game knows them; lock held */
static DWORD port_input_seats_of(DWORD ports)
{
	DWORD seats = 0;
	int seat;
	for (seat = 0; seat < PORT_GAMEPAD_PORTS; seat++)
		if (ports >> port_input_seats[seat] & 1)
			seats |= 1u << seat;
	return seats;
}

/* whether a gamepad is there and the game has been told so; lock held */
static int port_input_is_known(int port)
{
	return port_gamepads[port].connected && !((port_gamepad_insertions | port_gamepad_removals) >> port & 1);
}

/* whether a gamepad has a press of start or A that the game has not had, with
   the player at the game; lock held */
static int port_input_opens(int port)
{
	struct port_input_presses *presses = &port_gamepads[port].presses;
	if (!port_input_is_known(port) || port_gamepad_away_ports >> port & 1)
		return 0;
	port_input_look(presses, &port_gamepads[port].state.Gamepad);
	return presses->button[PORT_INPUT_A].waiting || presses->button[PORT_INPUT_START].waiting;
}

/* a gamepad as the game reads it before the first press: still. A press of
   start or A waits for its place, and any other is over; lock held */
static void port_input_read_still(int port, XINPUT_STATE *state)
{
	struct port_input_presses *presses = &port_gamepads[port].presses;
	int i;
	memset(state, 0, sizeof(*state));
	port_input_look(presses, &port_gamepads[port].state.Gamepad);
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		if (i != PORT_INPUT_A && i != PORT_INPUT_START)
			presses->button[i].waiting = 0;
	presses->read = presses->look = port_monotonic_ns();
}

/* brings a gamepad up to date, just before it is read: its port's own call
   first (port_gamepad_port_calls), then the backend's, which may also find it
   gone and take it out. Outside the lock, since they set the state through it */
static void port_input_bring_up_to_date(int port)
{
	void (PORT_HOST_CALL *port_call)(int port);
	void (PORT_HOST_CALL *backend)(int port);
	pthread_mutex_lock(&port_input_lock);
	port_call = port_gamepad_port_before_read[port];
	backend = port_gamepad_before_read;
	pthread_mutex_unlock(&port_input_lock);
	if (port_call)
		port_call(port);
	if (backend)
		backend(port);
}

/* before the game reads its gamepads: the first press gives whoever made it
   the first place. (One that comes in between is given to the game in its next
   picture; and a press of the first one's own needs no change, as with nobody
   else there.) */
static void port_input_take_seat(void)
{
	int seat, unseated, others = 0;
	pthread_mutex_lock(&port_input_lock);
	unseated = port_input_is_unseated();
	for (seat = 1; seat < PORT_GAMEPAD_PORTS; seat++)
		others += port_gamepads[port_input_seats[seat]].connected;
	pthread_mutex_unlock(&port_input_lock);
	if (!unseated || !others)
		return;
	for (seat = 0; seat < PORT_GAMEPAD_PORTS; seat++)
		port_input_bring_up_to_date(seat);
	pthread_mutex_lock(&port_input_lock);
	if (port_input_is_known(port_input_seats[0]) && !port_input_opens(port_input_seats[0]))
	{
		for (seat = 1; seat < PORT_GAMEPAD_PORTS && !port_input_opens(port_input_seats[seat]); seat++)
			;
		if (seat < PORT_GAMEPAD_PORTS)
		{
			const int port = port_input_seats[seat];
			port_input_seats[seat] = port_input_seats[0];
			port_input_seats[0] = port;
			port_input_seated = 1;
		}
	}
	pthread_mutex_unlock(&port_input_lock);
}

/* ---- the game's side ---- */

/* the game asks for four gamepads and voice devices at startup
   (input_open_devices); the slots are fixed, so nothing is set aside. The
   event-device backend starts here, so gamepads already plugged in show as
   insertions at the game's first XGetDeviceChanges after it finds them;
   with HALO2_PORT_GAMEPAD_SCRIPT set, the scripted gamepad starts instead
   (gamepad_script.c), in the first port. A Windows build has no event
   devices: its backend asks the system's gamepad library
   (gamepad_windows.c), and the script takes its place the same way. The
   first call also registers the stop of every motor at exit (above). */
PORT_EXPORT(XInitDevices, "_XInitDevices@8");
void WINAPI port_XInitDevices(DWORD count, XDEVICE_PREALLOC_TYPE *types)
{
	(void)count;
	(void)types;
	pthread_once(&port_input_exit_once, port_input_register_exit);
	if (port_gamepad_script_start())
	{
		pthread_mutex_lock(&port_input_lock);
		port_input_seated = 1; /* (its pads have the ports its file gives them) */
		pthread_mutex_unlock(&port_input_lock);
		return;
	}
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	extern void port_android_pads(void);
	port_android_pads();
#elif defined(_WIN32)
	port_windows_gamepads_start();
#else
	port_evdev_start();
#endif
}

PORT_EXPORT(XGetDeviceChanges, "_XGetDeviceChanges@12");
BOOL WINAPI port_XGetDeviceChanges(struct port_xdevice_type *type, DWORD *insertions, DWORD *removals)
{
	BOOL changed = FALSE;
	*insertions = 0;
	*removals = 0;
	if (type != &port_xdevice_gamepad)
		return FALSE;
#ifdef __APPLE__
	port_mac_gamepads_poll();
#endif
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	extern void port_android_changes(void);
	port_android_changes();
#endif
	pthread_mutex_lock(&port_input_lock);
	*insertions = port_input_seats_of(port_gamepad_insertions);
	*removals = port_input_seats_of(port_gamepad_removals);
	port_gamepad_insertions = 0;
	port_gamepad_removals = 0;
	changed = *insertions != 0 || *removals != 0;
	pthread_mutex_unlock(&port_input_lock);
	port_input_take_seat(); /* (the game asks once a picture, before its reads) */
	return changed;
}

/* a device handle's object is the game's port plus one; -1 for no such handle */
static int port_device_seat(HANDLE device)
{
	void *object = port_handle_object(device, PORT_HANDLE_DEVICE);
	return object ? (int)(uintptr_t)object - 1 : -1;
}

/* the gamepad the game reads there, or -1 */
static int port_device_port(HANDLE device)
{
	int port = port_device_seat(device);
	pthread_mutex_lock(&port_input_lock);
	if (port >= 0)
		port = port_input_seats[port];
	pthread_mutex_unlock(&port_input_lock);
	return port;
}

PORT_EXPORT(XInputOpen, "_XInputOpen@16");
HANDLE WINAPI port_XInputOpen(struct port_xdevice_type *type, DWORD port, DWORD slot, void *parameters)
{
	const int fifty = port_video_fifty();
	int connected;
	(void)slot;
	(void)parameters;
	if (type != &port_xdevice_gamepad || port >= PORT_GAMEPAD_PORTS)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	pthread_mutex_lock(&port_input_lock);
	port_input_picture = fifty ? PORT_INPUT_PICTURE_50 : PORT_INPUT_PICTURE_60;
	connected = port_gamepads[port_input_seats[port]].connected || port_gamepad_second[port_input_seats[port]].there;
	pthread_mutex_unlock(&port_input_lock);
	if (!connected)
	{
		port_set_error(PORT_ERROR_HOST(19)); /* ENODEV */
		return NULL;
	}
	return port_handle_new(PORT_HANDLE_DEVICE, (void *)(uintptr_t)(port + 1), NULL);
}

PORT_EXPORT(XInputClose, "_XInputClose@4");
void WINAPI port_XInputClose(HANDLE device)
{
	port_handle_close_kind(device, PORT_HANDLE_DEVICE);
}

PORT_EXPORT(XInputGetCapabilities, "_XInputGetCapabilities@8");
DWORD WINAPI port_XInputGetCapabilities(HANDLE device, XINPUT_CAPABILITIES *capabilities)
{
	int port = port_device_port(device);
	int connected;
	if (port < 0)
		return PORT_ERROR_INVALID_HANDLE;
	pthread_mutex_lock(&port_input_lock);
	connected = port_gamepads[port].connected || port_gamepad_second[port].there;
	pthread_mutex_unlock(&port_input_lock);
	if (!connected)
		return PORT_ERROR_HOST(19);
	capabilities->SubType = XINPUT_DEVSUBTYPE_GC_GAMEPAD;
	return ERROR_SUCCESS;
}

PORT_EXPORT(XInputGetState, "_XInputGetState@8");
DWORD WINAPI port_XInputGetState(HANDLE device, XINPUT_STATE *state)
{
	const int seat = port_device_seat(device), port = port_device_port(device);
	int away, unseated;
	DWORD result = (DWORD)E_FAIL;
	if (port < 0)
		return result;
	pthread_mutex_lock(&port_input_lock);
	port_input_film_read(port);
	pthread_mutex_unlock(&port_input_lock);
	port_input_bring_up_to_date(port);
	away = port_gamepad_is_away(port);
	pthread_mutex_lock(&port_input_lock);
	unseated = port_input_is_unseated();
	if (unseated && seat && port_gamepads[port].connected && port_gamepads[port_input_seats[0]].connected)
	{
		port_input_read_still(port, state);
		result = ERROR_SUCCESS;
	}
	else if (port_gamepads[port].connected || port_gamepad_second[port].there)
	{
		port_input_seated |= unseated && port_input_opens(port);
		*state = port_gamepads[port].state;
		state->Gamepad = port_input_taken(&port_gamepads[port].presses, port_gamepads[port].device, &port_gamepads[port].state.Gamepad);
		port_input_leave_out(&port_gamepads[port].presses, &state->Gamepad, away);
		if (port_gamepad_second[port].there)
		{
			const struct port_input_gamepad second = port_input_taken(&port_gamepad_second[port].presses, 0, &port_gamepad_second[port].state);
			port_gamepad_join(&state->Gamepad, &second);
		}
		port_input_given[seat][1] = port_input_given[seat][0];
		port_input_given[seat][0] = state->Gamepad;
		port_gamepad_read_change[port] = port_gamepad_changes[port];
		result = ERROR_SUCCESS;
	}
	pthread_mutex_unlock(&port_input_lock);
	return result;
}

PORT_EXPORT(XInputSetState, "_XInputSetState@8");
void WINAPI port_XInputSetState(HANDLE device, XINPUT_FEEDBACK *feedback)
{
	int port = port_device_port(device);
	if (port < 0)
		return;
	pthread_mutex_lock(&port_input_lock);
	/* once the program is on its way out the motors stay stopped (see
	   port_input_at_exit); the game is still told the speeds were taken */
	if (!port_input_ending)
	{
		port_gamepads[port].rumble_left = feedback->Rumble.wLeftMotorSpeed;
		port_gamepads[port].rumble_right = feedback->Rumble.wRightMotorSpeed;
	}
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	void (PORT_HOST_CALL *send)(void) = port_gamepad_send_rumble;
	pthread_mutex_unlock(&port_input_lock);
	if (send)
		send();
#else
	pthread_mutex_unlock(&port_input_lock);
#endif
	feedback->Header.dwStatus = ERROR_SUCCESS;
}
