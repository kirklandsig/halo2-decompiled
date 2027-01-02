/* port/runtime/input.c: connects the host's input devices to the game's
   four gamepad ports. Host input code plugs in gamepads, supplies their
   states and phone turns and reads the requested motor speeds through port_gamepad_*
   (host_input.h). The game uses its usual device calls.

   Start with XInitDevices. With HALO2_PORT_GAMEPAD_SCRIPT set it tries
   the script (gamepad_script.c). Otherwise it starts the host backend.
   A seat is a port number as the game knows it. port_input_take_seat
   can swap two backend ports so the first player to press Start or A
   gets the first seat. XInputGetState reads the device in a seat and
   combines its input with a keyboard sharing its port. input_presses.h
   decides which presses reach each read.

   What the callers rely on (input_gamepads.cpp):
   - XGetDeviceChanges returns nonzero for changes to the game's ports,
     with one bit per port in the insertion and removal masks
     (input_update_device_changes). For memory units only the result is
     used. The port reports no changes. The game counts its built-in drive.
   - XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL) returns a
     handle or NULL. On ERROR_SUCCESS XInputGetCapabilities gives the game
     SubType XINPUT_DEVSUBTYPE_GC_GAMEPAD (1) or _ALT (2), which the game
     only chooses pictures with (HALO2_PORT_GAMEPAD_KIND).
   - input_read_gamepads tests XInputGetState with SUCCEEDED, so a failure must
     have the top bit set: the port returns E_FAIL then.
   - input_send_rumble sends rumble again only when the request's status is
     ERROR_SUCCESS. It skips the gamepad while the status is ERROR_IO_PENDING.
     For a valid handle the port marks the request ERROR_SUCCESS at once. */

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
#include "host_settings.h"
#include "monotonic.h"
#include "input_presses.h"
#include "stick_reach.h"

#ifdef __APPLE__
/* port/macos/host/gamepad_mac.c: polls gamepads on the main thread when
   the backend starts and on each check for changes while it runs,
   with one plugged in or none */
void PORT_HOST_CALL port_mac_gamepads_poll(void);
#endif

/* the device types the game names (system_input.h): the port's own objects,
   told apart by address */
struct port_xdevice_type
{
	int unused;
};
struct port_xdevice_type port_xdevice_gamepad = {0};
struct port_xdevice_type port_xdevice_memory_unit = {0};
struct port_xdevice_type port_xdevice_voice_microphone = {0};
struct port_xdevice_type port_xdevice_voice_headphone = {0};

#define PORT_GAMEPAD_PORTS 4
#define PORT_ERROR_NO_DEVICE PORT_ERROR_HOST(19) /* ENODEV */

struct port_gamepad
{
	int connected;
	int is_real_gamepad; /* set by port_gamepad_device */
	int touch; /* a phone's touch controls play here (port_gamepad_touch) */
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
} port_gamepad_keyboard[PORT_GAMEPAD_PORTS];
/* port_gamepad_lent is the port whose keyboard lets a gamepad in when no other
   requested port is free (port_gamepad_lend), or -1. port_gamepad_let_in is the port
   where a gamepad has come in that way, or -1. It stays set until the next
   port_gamepad_lend tells the keyboard's source. By then that gamepad may be
   gone again, and another one there. Lock held. */
static int port_gamepad_lent = -1;
static int port_gamepad_let_in = -1;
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
/* each port's state updates, including the keyboard's, and the count
   at the last read that took input. The scripted gamepad's tap waits
   for a read of its press (port_gamepad_state_read). A plug-in clears
   the slots but leaves these counts alone. Lock held. */
static unsigned long port_gamepad_changes[PORT_GAMEPAD_PORTS];
static unsigned long port_gamepad_read_change[PORT_GAMEPAD_PORTS];
/* Film playback and the states the game has read. Lock held. */
static int port_input_film; /* a film is playing */
static uint64_t port_input_film_from; /* last call to port_gamepad_film, in monotonic nanoseconds */
static unsigned port_input_forgets; /* how often port_input_forget has cleared pending presses */
static int port_fire_both[PORT_GAMEPAD_PORTS]; /* Touch setting on each seat's last read. */
static struct port_input_gamepad port_input_given[PORT_GAMEPAD_PORTS][2]; /* last two reads per seat apart from port_input_read_still, newest first */

/* A seat is the game's port number. port_input_seats[seat] is the port
   the backend supplies. Start or A can choose player one while the
   keyboard offers its port. port_input_seated fixes the order. Lock held. */
static int port_input_seats[PORT_GAMEPAD_PORTS] = {0, 1, 2, 3};
static int port_input_seated;
static int port_input_seat_of(int port);

/* ---- the backend's side ---- */

/* Reset and connect a slot under the input lock. A keyboard already there keeps the port open. */
static void port_gamepad_connect_locked(int port)
{
	memset(&port_gamepads[port], 0, sizeof(port_gamepads[port]));
	port_gamepads[port].connected = 1;
	if (!port_gamepad_keyboard[port].there)
		port_gamepad_insertions |= 1u << port;
}

void PORT_HOST_CALL port_gamepad_connect(int port)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	if (!port_gamepads[port].connected)
		port_gamepad_connect_locked(port);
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
		const int seat = port_input_seat_of(port);
		memset(port_input_given[seat], 0, sizeof(port_input_given[seat]));
		port_gamepads[port].connected = 0;
		/* A keyboard beside it goes too. A held key or mouse button can
		   bring it back when the window next supplies its state. */
		port_gamepad_keyboard[port].there = 0;
		port_gamepad_removals |= 1u << port;
		port_gamepad_insertions &= ~(1u << port);
	}
	port_gamepad_port_before_read[port] = NULL;
	pthread_mutex_unlock(&port_input_lock);
}

/* Connects a gamepad and returns its port number, or -1 if no port is available.
   Each bit in ports allows one port. Skip ports reserved for a script.
   Take the lowest free port, then try the keyboard's lent port if allowed. */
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
			port_gamepad_connect_locked(port);
			result = port;
			break;
		}
	}
	/* If no requested port is free, try the keyboard's port if the mask
	   allows it. Keep the keyboard's state and pending presses alongside
	   the new gamepad. The keyboard's insertion already covers this port. */
	if (result < 0 && port_gamepad_lent >= 0 && (ports & ~script_ports & (1u << port_gamepad_lent)))
	{
		result = port_gamepad_lent;
		port_gamepad_lent = -1;
		port_gamepad_let_in = result;
		port_gamepad_keyboard[result].there = 1;
		port_gamepad_keyboard[result].state = port_gamepads[result].state.Gamepad;
		port_gamepad_keyboard[result].presses = port_gamepads[result].presses;
		port_gamepad_connect_locked(result);
		/* The window leaves the keyboard's own port out of the ports the
		   player is away from. While the player is away from any other
		   port, the new gamepad's port is away too. */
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
	struct port_input_presses *presses = &port_gamepads[port].presses;
	if (!presses->last_read_ns)
		presses->last_read_ns = presses->last_look_ns = port_monotonic_ns();
	port_gamepads[port].is_real_gamepad = 1;
	pthread_mutex_unlock(&port_input_lock);
}

void PORT_HOST_CALL port_gamepad_touch(int port, int touch)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	port_gamepads[port].touch = touch;
	pthread_mutex_unlock(&port_input_lock);
}

/* Clears all queued presses on both sources of every port for film playback.
   A held button still counts because its current state stays unchanged.
   The caller holds the input lock. */
static void port_input_forget(void)
{
	int port, i;
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
		for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		{
			port_gamepads[port].presses.button[i].waiting = 0;
			port_gamepad_keyboard[port].presses.button[i].waiting = 0;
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

/* Clears queued presses on all ports after a long gap in this port's reads
   during a film. On the console the game missed presses made while a film
   hid a loading. Lock held, before a port's read. */
static void port_input_forget_after_gap(int port)
{
	uint64_t last = port_gamepads[port].presses.last_read_ns;
	if (port_gamepad_keyboard[port].presses.last_read_ns > last)
		last = port_gamepad_keyboard[port].presses.last_read_ns;
	if (port_input_film_from > last)
		last = port_input_film_from;
	if (port_input_film && port_monotonic_ns() - last > PORT_INPUT_LONG_GAP_NS)
		port_input_forget();
}

int PORT_HOST_CALL port_gamepad_down(char *text, unsigned size)
{
	static const char *const names[] = {"a", "b", "x", "y", "black", "white", "left trigger",
		"right trigger", "up", "down", "left", "right", "start", "back", "left stick", "right stick"};
	unsigned used = 0;
	int seat, i, count = 0;
	if (size)
		text[0] = 0;
	pthread_mutex_lock(&port_input_lock);
	for (seat = 0; seat < PORT_GAMEPAD_PORTS; seat++)
		for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
		{
			const struct port_input_gamepad *given = port_input_given[seat];
			int value = i < PORT_ANALOG_COUNT ? given[0].bAnalogButtons[i] :
				given[0].wButtons >> (i - PORT_ANALOG_COUNT) & 1;
			if (i < PORT_ANALOG_COUNT && given[1].bAnalogButtons[i] > value)
				value = given[1].bAnalogButtons[i];
			if (!value)
				continue;
			if (used < size)
				used += (unsigned)snprintf(text + used, size - used,
					i < PORT_ANALOG_COUNT ? "%sgamepad %d: %s (%d)" : "%sgamepad %d: %s",
					count ? ", " : "", seat + 1, names[i], value);
			count++;
		}
	pthread_mutex_unlock(&port_input_lock);
	return count;
}

void PORT_HOST_CALL port_gamepad_set_state(int port, WORD buttons, const BYTE analog[PORT_ANALOG_COUNT],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state_at(port, 0, buttons, analog, left_x, left_y, right_x, right_y);
}

/* Replaces a port's state (port_input_change) and counts the change. A real
   gamepad's sticks first get the console's reach, but touch controls do not.
   when is the time of the change in monotonic nanoseconds, or 0 for now.
   Lock held. */
static void port_gamepad_change(int port, uint64_t when, WORD buttons, const BYTE analog[PORT_ANALOG_COUNT],
	short left_x, short left_y, short right_x, short right_y)
{
	if (port_gamepads[port].is_real_gamepad && !port_gamepads[port].touch)
	{
		port_stick_reach(&left_x, &left_y);
		port_stick_reach(&right_x, &right_y);
	}
	port_input_change(&port_gamepads[port].presses, port_gamepads[port].is_real_gamepad, when ? when : port_monotonic_ns(),
		&port_gamepads[port].state.Gamepad, buttons, analog, left_x, left_y, right_x, right_y);
	/* A release ends the hold from before focus returned, even if
	   the player presses again before the next console sample. */
	for (int i = 0; i < PORT_INPUT_BUTTONS; i++)
	{
		struct port_input_button *button = &port_gamepads[port].presses.button[i];
		if (button->held_over && (i < PORT_ANALOG_COUNT ?
			!port_input_analog_down(button, port_gamepads[port].state.Gamepad.bAnalogButtons[i]) :
			!(buttons & (1u << (i - PORT_ANALOG_COUNT)))))
			button->held_over = button->down = 0;
	}
	/* the first word counts the changes (the port's choice; the game does
	   not read it) */
	port_gamepads[port].state.port_change_count++;
	port_gamepad_changes[port]++;
}

void port_gamepad_set_state_at(int port, uint64_t when, WORD buttons, const BYTE analog[PORT_ANALOG_COUNT],
	short left_x, short left_y, short right_x, short right_y)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	port_gamepad_change(port, when, buttons, analog, left_x, left_y, right_x, right_y);
	pthread_mutex_unlock(&port_input_lock);
}

int PORT_HOST_CALL port_gamepad_lend(int port, WORD buttons, const BYTE analog[PORT_ANALOG_COUNT],
	short left_x, short left_y, short right_x, short right_y)
{
	int beside;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return 0;
	pthread_mutex_lock(&port_input_lock);
	beside = port_gamepad_keyboard[port].there || port_gamepad_let_in == port;
	port_gamepad_let_in = -1;
	if (!beside)
	{
		port_gamepad_lent = port;
		port_gamepad_change(port, 0, buttons, analog, left_x, left_y, right_x, right_y);
	}
	pthread_mutex_unlock(&port_input_lock);
	return beside;
}

void PORT_HOST_CALL port_gamepad_beside(int port, WORD buttons, const BYTE analog[PORT_ANALOG_COUNT],
	short left_x, short left_y, short right_x, short right_y)
{
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return;
	pthread_mutex_lock(&port_input_lock);
	if (!port_gamepad_keyboard[port].there)
	{
		/* no key of the time before counts */
		memset(&port_gamepad_keyboard[port], 0, sizeof(port_gamepad_keyboard[port]));
		port_gamepad_keyboard[port].there = 1;
		if (!port_gamepads[port].connected)
		{
			memset(&port_gamepads[port], 0, sizeof(port_gamepads[port]));
			port_gamepad_keyboard[port].presses.last_read_ns = port_monotonic_ns();
			port_gamepad_insertions |= 1u << port;
		}
	}
	/* With a window callback, the window itself queues taps until the read. */
	int at_read = port_gamepad_port_before_read[port] != NULL;
	port_input_change(&port_gamepad_keyboard[port].presses, at_read, 0, &port_gamepad_keyboard[port].state,
		buttons, analog, left_x, left_y, right_x, right_y);
	port_gamepad_changes[port]++;
	pthread_mutex_unlock(&port_input_lock);
}

int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	int there;
	if (port < 0 || port >= PORT_GAMEPAD_PORTS)
		return 0;
	pthread_mutex_lock(&port_input_lock);
	there = port_gamepad_keyboard[port].there;
	pthread_mutex_unlock(&port_input_lock);
	return there;
}

/* Measure the push as the sum of the two axis magnitudes. A short can reach -32768. */
static int port_stick_distance(short x, short y)
{
	return abs(x) + abs(y);
}

/* a gamepad's state with the keyboard's: every button either holds, and of
   each stick the source that pushes it further; lock held */
static void port_gamepad_join(struct port_input_gamepad *pad, const struct port_input_gamepad *keyboard)
{
	int i;
	pad->wButtons |= keyboard->wButtons;
	for (i = 0; i < PORT_ANALOG_COUNT; i++)
		if (keyboard->bAnalogButtons[i] > pad->bAnalogButtons[i])
			pad->bAnalogButtons[i] = keyboard->bAnalogButtons[i];
	if (port_stick_distance(keyboard->sThumbLX, keyboard->sThumbLY) > port_stick_distance(pad->sThumbLX, pad->sThumbLY))
	{
		pad->sThumbLX = keyboard->sThumbLX;
		pad->sThumbLY = keyboard->sThumbLY;
	}
	if (port_stick_distance(keyboard->sThumbRX, keyboard->sThumbRY) > port_stick_distance(pad->sThumbRX, pad->sThumbRY))
	{
		pad->sThumbRX = keyboard->sThumbRX;
		pad->sThumbRY = keyboard->sThumbRY;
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
		!port_input_waiting(&port_gamepad_keyboard[port].presses);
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
	away |= !port_gamepads[port].connected;
	*left = away ? 0 : port_gamepads[port].rumble_left;
	*right = away ? 0 : port_gamepads[port].rumble_right;
	pthread_mutex_unlock(&port_input_lock);
}

/* Drop the keyboard state a quiet frame handed over before focus was lost. */
void PORT_HOST_CALL port_gamepad_release_keys(int port)
{
	pthread_mutex_lock(&port_input_lock);
	if (port >= 0 && port == port_gamepad_lent)
	{
		memset(port_gamepads[port].presses.button, 0, sizeof(port_gamepads[port].presses.button));
		memset(&port_gamepads[port].state.Gamepad, 0, sizeof(port_gamepads[port].state.Gamepad));
	}
	else if (port >= 0 && port < PORT_GAMEPAD_PORTS && port_gamepad_keyboard[port].there)
	{
		memset(port_gamepad_keyboard[port].presses.button, 0, sizeof(port_gamepad_keyboard[port].presses.button));
		memset(&port_gamepad_keyboard[port].state, 0, sizeof(port_gamepad_keyboard[port].state));
	}
	pthread_mutex_unlock(&port_input_lock);
}

void PORT_HOST_CALL port_gamepad_away(unsigned ports)
{
	void (PORT_HOST_CALL *send)(void);
	unsigned back;
	int port, i;
	/* Nobody is away from a script's gamepad. Its ports are asked for outside the lock, as in port_gamepad_is_away.
	   That function leaves them out once more, since a followed script can take another port after this call. */
	ports &= ((1u << PORT_GAMEPAD_PORTS) - 1) & ~port_gamepad_script_ports();
	pthread_mutex_lock(&port_input_lock);
	if (port_gamepad_away_ports == ports)
	{
		pthread_mutex_unlock(&port_input_lock);
		return;
	}
	back = port_gamepad_away_ports & ~ports;
	port_gamepad_away_ports = ports;
	for (port = 0; port < PORT_GAMEPAD_PORTS; port++)
	{
		if (!(back & (1u << port)))
			continue;
		/* A real gamepad may have changed since its last look. */
		port_input_look(&port_gamepads[port].presses, &port_gamepads[port].state.Gamepad);
		for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		{
			struct port_input_button *button = &port_gamepads[port].presses.button[i];
			button->held_over = button->down;
			button->given = button->waiting = 0;
		}
	}
	send = port_gamepad_send_rumble;
	pthread_mutex_unlock(&port_input_lock);
	/* tell the backend at once (outside the lock, as port_gamepad_stop_rumble) */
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

/* port_input_at_exit requests a stop for every motor at exit. A
   host may leave a gamepad's motors running after the program that
   started them has ended, where the console stops them with its power.
   The first XInitDevices registers it, so it runs before every exit-time
   function registered earlier: the port's end of a run (port/link/
   start.cpp's on_exit, registered in port_link_main before program_run)
   ends the process at once, and would otherwise come first.

   From here on the requested speeds stay zero (port_input_ending).
   The thread that runs the exit-time functions need not be the game's.
   After Ctrl+C on Windows the startup normally starts one for this.
   If that fails, the event thread calls exit. The game may still be
   asking for new speeds on its own thread. */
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

   The game offers the last profile used on each port if it can find it.
   Either the keyboard or a gamepad can get the first port. A player who
   switches between them could lose the offer of that profile.

   On the console the player chooses the port. While the keyboard offers
   its port, Start or A outside a film can choose player one. Among
   known gamepads with the player present, the lowest seat with a
   waiting press wins. If that seat is not the first
   and the game knows the first gamepad, the two trade places.
   If the first gamepad is gone, the player keeps the current seat.
   The new order stays in effect.

   Until then, while a choice is possible and the first gamepad is
   connected, the game reads the other connected gamepads as still.
   It must not see the press where it came. Any other button chooses
   nothing (a click into the window is one), nor does a press read
   during a film. A gamepad script has its own order. */

/* Digital buttons follow the analog buttons in the record of presses. */
#define PORT_INPUT_START_BIT 4 /* PORT_PAD_START is 1 << 4 */
#define PORT_INPUT_START (PORT_ANALOG_COUNT + PORT_INPUT_START_BIT)

/* whether a first press can choose player one now; lock held */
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

/* Report the source of the sample being mapped. A newer pad update can already be waiting. */
int PORT_HOST_CALL port_gamepad_fire_both(int seat)
{
	return (unsigned)seat < PORT_GAMEPAD_PORTS && __atomic_load_n(&port_fire_both[seat], __ATOMIC_RELAXED);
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

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
int PORT_HOST_CALL port_gamepad_tilt(int seat, int may_turn, int zoomed, float *right, float *down)
{
	*right = *down = 0;
	extern int port_android_tilt(int may_turn, int zoomed, float *right, float *down);
	return seat == port_gamepad_seat(0) && port_android_tilt(may_turn, zoomed, right, down);
}
#else
int PORT_HOST_CALL port_gamepad_drag(int seat, float *right, float *down)
{
	(void)seat, (void)right, (void)down;
	return 0;
}

int PORT_HOST_CALL port_gamepad_tilt(int seat, int may_turn, int zoomed, float *right, float *down)
{
	*right = *down = 0;
	(void)seat, (void)may_turn, (void)zoomed;
	return 0;
}
#endif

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
	/* A tap lost during a load must not choose player one. A hold still can. */
	if (port_gamepads[port].is_real_gamepad && port_input_long_gap(presses, port_monotonic_ns()))
	{
		if (!presses->button[PORT_ANALOG_A].down)
			presses->button[PORT_ANALOG_A].waiting = 0;
		if (!presses->button[PORT_INPUT_START].down)
			presses->button[PORT_INPUT_START].waiting = 0;
	}
	return presses->button[PORT_ANALOG_A].waiting || presses->button[PORT_INPUT_START].waiting;
}

/* a gamepad as the game reads it before the first press: still. A press of
   start or A waits for its place. Other queued presses are lost, but a
   button still held can count on a later read. Lock held. */
static void port_input_read_still(int port, XINPUT_STATE *state)
{
	struct port_input_presses *presses = &port_gamepads[port].presses;
	int i;
	memset(state, 0, sizeof(*state));
	port_input_look(presses, &port_gamepads[port].state.Gamepad);
	for (i = 0; i < PORT_INPUT_BUTTONS; i++)
		if (i != PORT_ANALOG_A && i != PORT_INPUT_START)
			presses->button[i].waiting = 0;
	presses->last_read_ns = presses->last_look_ns = port_monotonic_ns();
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

/* Swaps the first seat with the first other seat that has a pending
   Start or A press. The game must already know the first gamepad.
   Its own Start or A press takes priority and needs no swap.
   With no other gamepad there is nothing to swap. A later press on
   another seat waits for the next check if the order is still undecided
   and the first gamepad is still connected. */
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
	for (int port = 0; port < PORT_GAMEPAD_PORTS; port++)
		port_input_bring_up_to_date(port);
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

/* Android and the Mac poll for changes here. The PC backends report
   changes without a poll from the game. */
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
extern void port_android_pads(void);
extern void port_android_changes(void);
static void port_input_start(void) { port_android_pads(); }
static void port_input_poll(void) { port_android_changes(); }
#elif defined(_WIN32)
static void port_input_start(void) { port_windows_gamepads_start(); }
static void port_input_poll(void) {}
#elif defined(__APPLE__)
static void port_input_start(void) { port_evdev_start(); }
static void port_input_poll(void) { port_mac_gamepads_poll(); }
#else
static void port_input_start(void) { port_evdev_start(); }
static void port_input_poll(void) {}
#endif

/* With a gamepad script setting, try the script alone. A script
   chooses its own ports. Otherwise the Android, Windows, Linux
   or Mac backend finds the gamepads. The Mac supplies its own
   port_evdev_start (port/macos/host/gamepad_mac.c).
   XGetDeviceChanges reports a new gamepad if it is still connected
   and did not join a port already occupied by the keyboard.

   input_open_devices asks for four gamepads and voice devices. The slots
   are fixed, so the allocation requests need no work. The first call
   registers the motor stop at exit. */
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
	port_input_start();
}

PORT_EXPORT(XGetDeviceChanges, "_XGetDeviceChanges@12");
BOOL WINAPI port_XGetDeviceChanges(struct port_xdevice_type *type, DWORD *insertions, DWORD *removals)
{
	BOOL changed = FALSE;
	*insertions = 0;
	*removals = 0;
	if (type != &port_xdevice_gamepad)
		return FALSE;
	port_input_poll();
	pthread_mutex_lock(&port_input_lock);
	*insertions = port_input_seats_of(port_gamepad_insertions);
	*removals = port_input_seats_of(port_gamepad_removals);
	port_gamepad_insertions = 0;
	port_gamepad_removals = 0;
	changed = *insertions != 0 || *removals != 0;
	pthread_mutex_unlock(&port_input_lock);
	port_input_take_seat(); /* (the game asks before its reads and separately before the intro) */
	return changed;
}

/* Returns the game's port number, or -1 for an invalid device handle.
   The handle table stores the port number plus one in the device's
   object field. */
static int port_device_seat(HANDLE device)
{
	void *object = port_handle_object(device, PORT_HANDLE_DEVICE);
	return object ? (int)(uintptr_t)object - 1 : -1;
}

/* Returns the backend port that supplies the seat of a device handle, or -1
   for an invalid handle. */
static int port_device_port(HANDLE device)
{
	const int seat = port_device_seat(device);
	int port;
	pthread_mutex_lock(&port_input_lock);
	port = seat >= 0 ? port_input_seats[seat] : seat; /* preserve the invalid handle result */
	pthread_mutex_unlock(&port_input_lock);
	return port;
}

/* With the input lock held, return true if either source supplies this backend port. */
static int port_input_has_source(int port)
{
	return port_gamepads[port].connected || port_gamepad_keyboard[port].there;
}

PORT_EXPORT(XInputOpen, "_XInputOpen@16");
HANDLE WINAPI port_XInputOpen(struct port_xdevice_type *type, DWORD seat, DWORD slot, void *parameters)
{
	const int fifty = port_video_fifty();
	int connected;
	(void)slot;
	(void)parameters;
	if (type != &port_xdevice_gamepad || seat >= PORT_GAMEPAD_PORTS)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	pthread_mutex_lock(&port_input_lock);
	port_input_picture_ns = fifty ? PORT_INPUT_PICTURE_50 : PORT_INPUT_PICTURE_60;
	connected = port_input_has_source(port_input_seats[seat]);
	pthread_mutex_unlock(&port_input_lock);
	if (!connected)
	{
		port_set_error(PORT_ERROR_NO_DEVICE);
		return NULL;
	}
	return port_handle_new(PORT_HANDLE_DEVICE, (void *)(uintptr_t)(seat + 1), NULL);
}

PORT_EXPORT(XInputClose, "_XInputClose@4");
void WINAPI port_XInputClose(HANDLE device)
{
	port_handle_close_kind(device, PORT_HANDLE_DEVICE);
}

/* Which of the console's two gamepads the game's screens are to show: the big one, or the slim one if the player asks
   for it. */
static BYTE port_gamepad_kind(void)
{
	const char *kind = port_setting("HALO2_PORT_GAMEPAD_KIND");
	return kind && !strcmp(kind, "slim") ? XINPUT_DEVSUBTYPE_GC_GAMEPAD_ALT : XINPUT_DEVSUBTYPE_GC_GAMEPAD;
}

PORT_EXPORT(XInputGetCapabilities, "_XInputGetCapabilities@8");
DWORD WINAPI port_XInputGetCapabilities(HANDLE device, XINPUT_CAPABILITIES *capabilities)
{
	int port = port_device_port(device);
	int connected;
	if (port < 0)
		return PORT_ERROR_INVALID_HANDLE;
	pthread_mutex_lock(&port_input_lock);
	connected = port_input_has_source(port);
	pthread_mutex_unlock(&port_input_lock);
	if (!connected)
		return PORT_ERROR_NO_DEVICE;
	capabilities->SubType = port_gamepad_kind();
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
	port_input_forget_after_gap(port);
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
	else if (port_input_has_source(port))
	{
		port_input_seated |= unseated && port_input_opens(port);
		*state = port_gamepads[port].state;
		state->Gamepad = port_input_taken(&port_gamepads[port].presses, port_gamepads[port].is_real_gamepad,
			&port_gamepads[port].state.Gamepad);
		port_input_leave_out(&port_gamepads[port].presses, &state->Gamepad, away);
		if (port_gamepad_keyboard[port].there)
		{
			const struct port_input_gamepad keyboard = port_input_taken(&port_gamepad_keyboard[port].presses,
				0, &port_gamepad_keyboard[port].state);
			port_gamepad_join(&state->Gamepad, &keyboard);
		}
		__atomic_store_n(&port_fire_both[seat], port == 0 && port_gamepads[port].touch == 2, __ATOMIC_RELAXED);
		port_input_given[seat][1] = port_input_given[seat][0];
		port_input_given[seat][0] = state->Gamepad;
		port_gamepad_read_change[port] = port_gamepad_changes[port];
		result = ERROR_SUCCESS;
	}
	pthread_mutex_unlock(&port_input_lock);
	return result;
}

/* Android needs the new speeds at once. Call the backend outside the lock. */
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
static void port_input_unlock_rumble(void)
{
	void (PORT_HOST_CALL *send)(void) = port_gamepad_send_rumble;
	pthread_mutex_unlock(&port_input_lock);
	if (send)
		send();
}
#else
static void port_input_unlock_rumble(void) { pthread_mutex_unlock(&port_input_lock); }
#endif

PORT_EXPORT(XInputSetState, "_XInputSetState@8");
void WINAPI port_XInputSetState(HANDLE device, XINPUT_FEEDBACK *feedback)
{
	int port = port_device_port(device);
	if (port < 0)
		return;
	pthread_mutex_lock(&port_input_lock);
	/* Once the program is on its way out the requested speeds stay zero
	   (port_input_at_exit). The game is still told the speeds were taken. */
	if (!port_input_ending)
	{
		port_gamepads[port].rumble_left = feedback->Rumble.wLeftMotorSpeed;
		port_gamepads[port].rumble_right = feedback->Rumble.wRightMotorSpeed;
	}
	port_input_unlock_rumble();
	feedback->Header.dwStatus = ERROR_SUCCESS;
}
