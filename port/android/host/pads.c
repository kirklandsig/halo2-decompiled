/* Game threads copy the app's pad snapshots into input.c and send
   motor speeds back. A read of the first pad also picks up a tap
   during a film or a turn of the phone.
   Begin at port_android_pads, which input.c calls from XInitDevices
   unless a script takes over. With pads enabled, port_android_changes
   checks for connections and disconnections at startup and on gamepad
   polls by XGetDeviceChanges.
   The app can update the snapshots even while the game is loading,
   paused or shutting down. */
#include "app_internal.h"
#include "tilt.h"
#include "../../window/crouch.h"
#include "../../runtime/host_input.h"
#include "../../runtime/host_settings.h"

/* Indices in the analog button array defined by runtime/host_input.h. */
enum { BUTTON_A = 0, BUTTON_X = 2, BUTTON_Y = 3 };

static unsigned present; /* One bit per pad that input.c knows about. */
static int enabled, swap_xy_buttons;
static int crouching[PORT_PAD_SLOTS]; /* touch stick button at the last read, under session->input */

void port_android_film(int shown)
{
	pthread_mutex_lock(&session->input);
	session->film = shown;
	session->tap = 0;
	session->tilt = (struct port_tilt_turn){0};
	pthread_mutex_unlock(&session->input);
}

static void update_pad(int port, int reading)
{
	pthread_mutex_lock(&session->input);
	struct port_pad_slot *slot = &session->pads[port];
	unsigned bit = 1u << port;
	if (slot->connected)
	{
		struct port_pad_state pad = slot->state;
		if (!(present & bit))
		{
			port_gamepad_connect(port);
			port_gamepad_device(port);
			present |= bit;
		}
		/* A film tap presses A on slot zero for one state read.
		   Polling for connections leaves the tap pending. */
		if (reading && port == 0 && session->tap)
		{
			pad.analog[BUTTON_A] = 255;
			session->tap = 0;
		}
		/* Touch.snapshot can run several times between reads, as can a poll for
		   new devices. Spend the gentler push only when the game reads the press. */
		if (reading)
		{
			const int pressed = pad.touch && (pad.buttons & 0x40); /* left stick */
			if (pressed && !crouching[port])
				port_crouch_stick(&pad.left_x, &pad.left_y);
			crouching[port] = pressed;
		}
		if (swap_xy_buttons)
		{
			unsigned char x = pad.analog[BUTTON_X];
			pad.analog[BUTTON_X] = pad.analog[BUTTON_Y];
			pad.analog[BUTTON_Y] = x;
		}
		port_gamepad_touch(port, pad.touch);
		port_gamepad_set_state(port, pad.buttons, pad.analog,
			pad.left_x, pad.left_y, pad.right_x, pad.right_y);
	}
	else if (present & bit)
	{
		port_gamepad_disconnect(port);
		crouching[port] = 0;
		present &= ~bit;
	}
	pthread_mutex_unlock(&session->input);
}

/* Brings a pad up to date just before the game reads it. The phone's turn belongs to the first one. */
static void read_pad(int port)
{
	update_pad(port, 1);
	if (port == 0)
		port_android_tilt_read();
}

static void motors(void)
{
	pthread_mutex_lock(&session->input);
	for (int i = 0; i < PORT_PAD_SLOTS; i++)
	{
		struct port_pad_slot *slot = &session->pads[i];
		if (slot->connected && (present & (1u << i)))
			port_gamepad_rumble(i, &slot->motors.left, &slot->motors.right);
	}
	pthread_mutex_unlock(&session->input);
}

void port_android_changes(void)
{
	if (enabled)
		for (int i = 0; i < PORT_PAD_SLOTS; i++)
			update_pad(i, 0);
}

void port_android_pads(void)
{
	if (!port_setting_off("HALO2_PORT_GAMEPADS"))
	{
		swap_xy_buttons = port_setting_number("HALO2_PORT_GAMEPAD_SWAP_XY", 0) == 1;
		port_android_tilt_settings();
		port_gamepad_backend_calls(read_pad, motors);
		enabled = 1;
		port_android_changes();
	}
}
