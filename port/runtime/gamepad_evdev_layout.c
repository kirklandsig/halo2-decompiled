/* port/runtime/gamepad_evdev_layout.c: turns Linux gamepad events into the
   game's button and stick values. It uses the kernel's names for buttons
   and axes. For a pad with a mapping, gamepad_evdev_binds.c reads the events.

   Start with port_evdev_init_axes to see how the pad's sticks and triggers
   are identified. port_evdev_sync reads the current controls when the pad
   opens or events are lost. port_evdev_event handles each incoming event. */

#define _GNU_SOURCE
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>

#include "gamepad_evdev.h"

/* each axis's code, and the range that a device which tells of none (a pipe in
   a test) is taken to have */
static const struct
{
	int code;
	int minimum;
	int maximum;
} port_axes[PORT_AXIS_COUNT] = {
	{ABS_X, PORT_MAP_AXIS_MIN, PORT_MAP_AXIS_MAX},
	{ABS_Y, PORT_MAP_AXIS_MIN, PORT_MAP_AXIS_MAX},
	{ABS_RX, PORT_MAP_AXIS_MIN, PORT_MAP_AXIS_MAX},
	{ABS_RY, PORT_MAP_AXIS_MIN, PORT_MAP_AXIS_MAX},
	{ABS_Z, 0, 255},
	{ABS_RZ, 0, 255},
	{ABS_BRAKE, 0, 255},
	{ABS_GAS, 0, 255},
	{ABS_HAT2Y, 0, 255},
	{ABS_HAT2X, 0, 255},
	{ABS_HAT0X, -1, 1},
	{ABS_HAT0Y, -1, 1},
};

/* an axis value as a stick value, -32768 to 32767 (up positive when
   inverted: the kernel's y is positive down, the game's up; every bit turned
   over, so that -32768 is 32767 and -1 is 0) */
static short port_stick(const struct port_evdev_pad *pad, int axis, int value, int invert)
{
	long long range = (long long)pad->maximum[axis] - pad->minimum[axis];
	long long scaled;
	if (range <= 0)
		return 0;
	scaled = ((long long)value - pad->minimum[axis]) * (PORT_MAP_AXIS_MAX - PORT_MAP_AXIS_MIN) / range + PORT_MAP_AXIS_MIN;
	if (scaled < PORT_MAP_AXIS_MIN)
		scaled = PORT_MAP_AXIS_MIN;
	if (scaled > PORT_MAP_AXIS_MAX)
		scaled = PORT_MAP_AXIS_MAX;
	if (invert)
		scaled = -1 - scaled;
	return (short)scaled;
}

/* an axis value as an analog button, 0 to 255: 256 equal parts of a range
   of 256 steps or a multiple of that, else in proportion */
static unsigned char port_trigger(const struct port_evdev_pad *pad, int axis, int value)
{
	long long range = (long long)pad->maximum[axis] - pad->minimum[axis];
	long long scaled;
	if (range <= 0)
		return 0;
	if ((range + 1) % 256 == 0)
		scaled = ((long long)value - pad->minimum[axis]) / ((range + 1) / 256);
	else
		scaled = ((long long)value - pad->minimum[axis]) * 255 / range;
	return (unsigned char)(scaled < 0 ? 0 : scaled > 255 ? 255 : scaled);
}

/* Whether a trigger has an axis, beside which its key says nothing more. It is
   USUAL (ABS_Z or ABS_RZ), OTHER (ABS_BRAKE or ABS_GAS), or one of the third
   hat's where that slides */
static int port_evdev_trigger_axis(const struct port_evdev_pad *pad, int usual, int other)
{
	return (port_bit(pad->axes, usual) && !pad->z_is_stick) || port_bit(pad->axes, other) || (pad->slides & PORT_EVDEV_HAT2_SLIDES);
}

static void port_evdev_key(struct port_evdev_pad *pad, int code, int value)
{
	int down = value != 0; /* 1 pressed, 2 repeated, 0 released */
	int analog = -1;
	unsigned short bit = 0;
	if (port_evdev_edge_button(pad, code))
		return;
	switch (code)
	{
	case BTN_A: analog = PORT_ANALOG_A; break;
	case BTN_B: analog = PORT_ANALOG_B; break;
	case BTN_X: analog = pad->swap_xy ? PORT_ANALOG_Y : PORT_ANALOG_X; break;
	case BTN_Y: analog = pad->swap_xy ? PORT_ANALOG_X : PORT_ANALOG_Y; break;
	case BTN_TR: analog = PORT_ANALOG_BLACK; break;
	case BTN_TL: analog = PORT_ANALOG_WHITE; break;
	case BTN_C:
	case BTN_Z:
		if (!pad->no_bumpers)
			return;
		analog = code == BTN_C ? PORT_ANALOG_BLACK : PORT_ANALOG_WHITE;
		break;
	case BTN_TL2:
		if (port_evdev_trigger_axis(pad, ABS_Z, ABS_BRAKE))
			return;
		analog = PORT_ANALOG_LEFT_TRIGGER;
		break;
	case BTN_TR2:
		if (port_evdev_trigger_axis(pad, ABS_RZ, ABS_GAS))
			return;
		analog = PORT_ANALOG_RIGHT_TRIGGER;
		break;
	case BTN_DPAD_UP: bit = PORT_PAD_UP; break;
	case BTN_DPAD_DOWN: bit = PORT_PAD_DOWN; break;
	case BTN_DPAD_LEFT: bit = PORT_PAD_LEFT; break;
	case BTN_DPAD_RIGHT: bit = PORT_PAD_RIGHT; break;
	case BTN_START: bit = PORT_PAD_START; break;
	case KEY_BACK:
	case BTN_SELECT: bit = PORT_PAD_BACK; break;
	case BTN_THUMBL: bit = PORT_PAD_LEFT_THUMB; break;
	case BTN_THUMBR: bit = PORT_PAD_RIGHT_THUMB; break;
	default: return;
	}
	if (analog >= 0)
		pad->analog[analog] = down ? 0xff : 0;
	else if (down)
		pad->key_bits |= bit;
	else
		pad->key_bits &= (unsigned short)~bit;
}

/* a hat's axis: -1, 0 or 1. One that slides counts from half the way to each
   side, and not at all where the pad has keys for its clicks */
static int port_evdev_hat(const struct port_evdev_pad *pad, int axis, int value)
{
	const long long range = (long long)pad->maximum[axis] - pad->minimum[axis], from = 4 * ((long long)value - pad->minimum[axis]);
	if ((pad->slides & PORT_EVDEV_HAT0_SLIDES) && pad->clicks)
		return 0;
	return from < range ? -1 : from > 3 * range ? 1 : 0;
}

static void port_evdev_abs(struct port_evdev_pad *pad, int code, int value)
{
	/* port_evdev_rest has already exchanged the ranges of these axes. */
	if (pad->turned)
	{
		switch (code)
		{
		case ABS_Z:  code = ABS_RX; break;
		case ABS_RX: code = ABS_Z;  break;
		case ABS_RZ: code = ABS_RY; break;
		case ABS_RY: code = ABS_RZ; break;
		}
	}
	switch (code)
	{
	case ABS_X: pad->sticks[0] = port_stick(pad, PORT_AXIS_LEFT_X, value, 0); break;
	case ABS_Y: pad->sticks[1] = port_stick(pad, PORT_AXIS_LEFT_Y, value, 1); break;
	case ABS_RX: pad->sticks[2] = port_stick(pad, PORT_AXIS_RIGHT_X, value, 0); break;
	case ABS_RY: pad->sticks[3] = port_stick(pad, PORT_AXIS_RIGHT_Y, value, 1); break;
	case ABS_Z:
		if (pad->z_is_stick)
			pad->sticks[2] = port_stick(pad, PORT_AXIS_LEFT_TRIGGER, value, 0);
		else
			pad->analog[PORT_ANALOG_LEFT_TRIGGER] = port_trigger(pad, PORT_AXIS_LEFT_TRIGGER, value);
		break;
	case ABS_RZ:
		if (pad->z_is_stick)
			pad->sticks[3] = port_stick(pad, PORT_AXIS_RIGHT_TRIGGER, value, 1);
		else
			pad->analog[PORT_ANALOG_RIGHT_TRIGGER] = port_trigger(pad, PORT_AXIS_RIGHT_TRIGGER, value);
		break;
	case ABS_BRAKE: pad->analog[PORT_ANALOG_LEFT_TRIGGER] = port_trigger(pad, PORT_AXIS_LEFT_TRIGGER_ALT, value); break;
	case ABS_GAS: pad->analog[PORT_ANALOG_RIGHT_TRIGGER] = port_trigger(pad, PORT_AXIS_RIGHT_TRIGGER_ALT, value); break;
	case ABS_HAT2Y:
		if (pad->slides & PORT_EVDEV_HAT2_SLIDES)
			pad->analog[PORT_ANALOG_LEFT_TRIGGER] = port_trigger(pad, PORT_AXIS_LEFT_TRIGGER_HAT, value);
		break;
	case ABS_HAT2X:
		if (pad->slides & PORT_EVDEV_HAT2_SLIDES)
			pad->analog[PORT_ANALOG_RIGHT_TRIGGER] = port_trigger(pad, PORT_AXIS_RIGHT_TRIGGER_HAT, value);
		break;
	case ABS_HAT0X:
		value = port_evdev_hat(pad, PORT_AXIS_HAT_X, value);
		pad->hat_bits &= (unsigned short)~(PORT_PAD_LEFT | PORT_PAD_RIGHT);
		pad->hat_bits |= value < 0 ? PORT_PAD_LEFT : value > 0 ? PORT_PAD_RIGHT : 0;
		break;
	case ABS_HAT0Y:
		value = port_evdev_hat(pad, PORT_AXIS_HAT_Y, value);
		pad->hat_bits &= (unsigned short)~(PORT_PAD_UP | PORT_PAD_DOWN);
		pad->hat_bits |= value < 0 ? PORT_PAD_UP : value > 0 ? PORT_PAD_DOWN : 0;
		break;
	default:
		break;
	}
}

void port_evdev_init_axes(struct port_evdev_pad *pad, int fd,
	const struct port_evdev_description *description, const char *swap)
{
	int i;
	if (description)
	{
		const unsigned char *axes = description->axes, *keys = description->keys;
		int steady = CLOCK_MONOTONIC;
		pad->who = description->who;
		pad->timed = ioctl(fd, EVIOCSCLOCKID, &steady) == 0;
		pad->no_bumpers = !port_bit(keys, BTN_TL) && !port_bit(keys, BTN_TR);
		memcpy(pad->axes, axes, sizeof(pad->axes));
		/* no ABS_RX and ABS_RY, and the triggers are on two other axes or on keys */
		pad->z_is_stick = port_bit(axes, ABS_Z) && port_bit(axes, ABS_RZ) && !port_bit(axes, ABS_RX) && !port_bit(axes, ABS_RY) &&
			((port_bit(axes, ABS_BRAKE) && port_bit(axes, ABS_GAS)) || (port_bit(keys, BTN_TL2) && port_bit(keys, BTN_TR2)));
		pad->slides = description->slides;
		pad->clicks = port_bit(keys, BTN_DPAD_UP);
	}
	/* the drivers for these makers' pads name the buttons by their place */
	pad->swap_xy = description && (description->who.id.vendor == PORT_EVDEV_SONY || description->who.id.vendor == PORT_EVDEV_NINTENDO);
	if (swap && (swap[0] == '0' || swap[0] == '1'))
		pad->swap_xy = swap[0] == '1';
	for (i = 0; i < PORT_AXIS_COUNT; i++)
	{
		struct input_absinfo info;
		pad->minimum[i] = port_axes[i].minimum;
		pad->maximum[i] = port_axes[i].maximum;
		if (description && ioctl(fd, EVIOCGABS(port_axes[i].code), &info) >= 0 && info.maximum > info.minimum)
		{
			pad->minimum[i] = info.minimum;
			pad->maximum[i] = info.maximum;
		}
	}
}

/* Gives the game's button and stick values for a pad read by a mapping or by the kernel's names. */
void port_evdev_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4])
{
	if (pad->binds)
	{
		port_map_state(pad, buttons, analog, sticks);
		return;
	}
	*buttons = (unsigned short)(pad->key_bits | pad->hat_bits);
	memcpy(analog, pad->analog, sizeof(pad->analog));
	memcpy(sticks, pad->sticks, sizeof(pad->sticks));
}

/* whether an axis is a stick's; on a mapped pad, whether it is bound to
   anything but a trigger */
static int port_evdev_stick(const struct port_evdev_pad *pad, int code)
{
	int i;
	if (!pad->binds)
		return code == ABS_X || code == ABS_Y || (pad->z_is_stick ? code == ABS_Z || code == ABS_RZ : code == ABS_RX || code == ABS_RY);
	for (i = 0; i < pad->bind_count; i++)
		if (pad->binds[i].input == PORT_BIND_AXIS && pad->binds[i].code == code &&
			(pad->binds[i].output == PORT_BIND_BUTTON || pad->binds[i].target < PORT_MAP_LEFT_TRIGGER))
			return 1;
	return 0;
}

/* Return 1 if the pad appears to be waiting for its first stick readings.
   The kernel reports 0 for each axis until then. On some pads that means
   the center. On others it means far left and up, so an untouched pad
   could move the player and scroll
   the menus. Treat the pad as silent if every readable stick axis reads 0
   and at least one has a nonnegative minimum and a positive maximum. */
static int port_evdev_is_silent(const struct port_evdev_pad *pad)
{
	int code, ends = 0;
	for (code = 0; code < ABS_MAX; code++)
	{
		struct input_absinfo info;
		if (!port_bit(pad->axes, code) || !port_evdev_stick(pad, code) || ioctl(pad->fd, EVIOCGABS(code), &info) < 0)
			continue;
		if (info.value)
			return 0;
		ends |= info.minimum >= 0 && info.maximum > 0;
	}
	return ends;
}

/* Detects whether the right stick and trigger axes are exchanged and
   returns 1 only when it first corrects their ranges. On such a pad the
   right stick uses ABS_Z and ABS_RZ, and the triggers use ABS_RX and ABS_RY.
   At rest a stick is near the middle and a trigger near its minimum.
   A negative minimum on ABS_RX means the driver identifies it as a stick.
   Skip this check for a mapped pad, a stream without a device description
   or a pad already known to use ABS_Z and ABS_RZ for its right stick.
   Stop checking if any of the four axes is missing, cannot be read, has
   a negative minimum or has no usable range. Otherwise, if the readings
   fit neither layout, try again on a later report. */
static int port_evdev_rest(struct port_evdev_pad *pad)
{
	enum { RX_AND_RY = 1 | 2, Z_AND_RZ = 4 | 8 }; /* a bit for each of the places below */
	static const int places[4] = {PORT_AXIS_RIGHT_X, PORT_AXIS_RIGHT_Y, PORT_AXIS_LEFT_TRIGGER, PORT_AXIS_RIGHT_TRIGGER};
	int i, low = 0, middle = 0;
	if (pad->settled)
		return 0;
	for (i = 0; i < 4; i++)
	{
		struct input_absinfo info;
		const int code = port_axes[places[i]].code;
		long long range, eighths;
		if (pad->binds || !pad->described || pad->z_is_stick || !port_bit(pad->axes, code) ||
			ioctl(pad->fd, EVIOCGABS(code), &info) < 0 || info.minimum < 0 || info.maximum <= info.minimum)
		{
			pad->settled = 1;
			return 0;
		}
		range = (long long)info.maximum - info.minimum;
		eighths = 8 * ((long long)info.value - info.minimum);
		low |= (eighths < range) << i;
		middle |= (eighths > 3 * range && eighths < 5 * range) << i;
	}
	pad->turned = low == RX_AND_RY && middle == Z_AND_RZ;
	pad->settled = pad->turned || (low == Z_AND_RZ && middle == RX_AND_RY);
	/* the ranges go with the axes: port_evdev_abs exchanges the codes from now on */
	for (i = 0; i < 2 && pad->turned; i++)
	{
		const int least = pad->minimum[places[i]], most = pad->maximum[places[i]];
		pad->minimum[places[i]] = pad->minimum[places[i + 2]];
		pad->maximum[places[i]] = pad->maximum[places[i + 2]];
		pad->minimum[places[i + 2]] = least;
		pad->maximum[places[i + 2]] = most;
	}
	return pad->turned;
}

/* Read HAT2 in X, Y order. The table lists the left trigger (Y) first. */
static int port_evdev_sync_code(int axis)
{
	if (axis == PORT_AXIS_LEFT_TRIGGER_HAT)
		return port_axes[PORT_AXIS_RIGHT_TRIGGER_HAT].code;
	if (axis == PORT_AXIS_RIGHT_TRIGGER_HAT)
		return port_axes[PORT_AXIS_LEFT_TRIGGER_HAT].code;
	return port_axes[axis].code;
}

/* reads the device's axes as they are; the hats are read even while the
   device has not told of its sticks yet */
static void port_evdev_sync_axes(struct port_evdev_pad *pad)
{
	struct input_absinfo info;
	int i, j;
	pad->silent = pad->silent && port_evdev_is_silent(pad);
	if (!pad->silent)
		port_evdev_rest(pad);
	for (j = 0; pad->binds && j < pad->bind_count; j++)
	{
		const int code = pad->binds[j].code;
		int hat_axis;

		if (pad->binds[j].input == PORT_BIND_AXIS && !pad->silent && ioctl(pad->fd, EVIOCGABS(code), &info) >= 0)
			port_map_abs(pad, code, info.value);
		for (hat_axis = 0; hat_axis < 2 && pad->binds[j].input == PORT_BIND_HAT; hat_axis++)
			if (ioctl(pad->fd, EVIOCGABS(ABS_HAT0X + 2 * code + hat_axis), &info) >= 0)
				port_map_hat(pad, code, hat_axis, info.value);
	}
	for (i = 0; !pad->binds && pad->described && i < PORT_AXIS_COUNT; i++)
	{
		const int code = port_evdev_sync_code(i);
		/* The kernel answers with zeros even for absent axes. Reading a missing
		   ABS_BRAKE would release a trigger held on ABS_Z. */
		if (port_bit(pad->axes, code) && !(pad->silent && code < ABS_HAT0X) && ioctl(pad->fd, EVIOCGABS(code), &info) >= 0)
			port_evdev_abs(pad, code, info.value);
	}
}

/* reads the device's current keys and axes (after it is opened, and after
   the kernel dropped events); a stream that is not a device keeps what it
   has */
void port_evdev_sync(struct port_evdev_pad *pad)
{
	unsigned char keys[KEY_MAX / 8 + 1];
	/* BTN_C and BTN_Z come after the bumpers: on a pad without bumpers they are black and white, and a bumper that the pad
	   lacks reads as up, which would let them go */
	static const int codes[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_C, BTN_Z, BTN_TL2, BTN_TR2,
		BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT, BTN_START, BTN_THUMBL, BTN_THUMBR};
	size_t i;
	int j;
	memset(keys, 0, sizeof(keys));
	if ((pad->binds || pad->described) && ioctl(pad->fd, EVIOCGKEY(sizeof(keys)), keys) >= 0)
	{
		/* a mapped pad: the codes its bindings read */
		for (j = 0; pad->binds && j < pad->bind_count; j++)
			if (pad->binds[j].input == PORT_BIND_BUTTON)
				port_map_key(pad, pad->binds[j].code, port_bit(keys, pad->binds[j].code));
		for (i = 0; !pad->binds && i < sizeof(codes) / sizeof(codes[0]); i++)
			port_evdev_key(pad, codes[i], port_bit(keys, codes[i]));
		if (!pad->binds) /* (two keys for one button) */
			port_evdev_key(pad, BTN_SELECT, port_bit(keys, BTN_SELECT) || port_bit(keys, KEY_BACK));
	}
	port_evdev_sync_axes(pad);
}

/* Builds the state up; a report hands what there is to the game. Returns 1 if the event was the report after lost ones
   (SYN_DROPPED), at which the device was asked for its keys and axes, else 0. */
int port_evdev_event(struct port_evdev_pad *pad, const struct input_event *event)
{
	int asked = 0;
	pad->when = pad->timed ? (uint64_t)event->input_event_sec * 1000000000u + (uint64_t)event->input_event_usec * 1000u : 0;
	if (event->type == EV_SYN)
	{
		if (event->code == SYN_DROPPED)
			pad->dropping = 1;
		else if (event->code == SYN_REPORT)
		{
			if (pad->dropping)
			{
				pad->dropping = 0;
				asked = 1;
				port_evdev_sync(pad);
			}
			else if (pad->silent ? !port_evdev_is_silent(pad) : port_evdev_rest(pad))
				port_evdev_sync_axes(pad); /* (no event tells of an axis whose number is the one the kernel gave before) */
			port_evdev_look(pad);
			port_evdev_publish(pad);
		}
		return asked;
	}
	if (pad->dropping)
		return 0;
	if (!pad->is_virtual && pad->port >= 0 && pad->port < PORT_EVDEV_PORTS)
		port_evdev_last[pad->port].spoke = 1;
	if (event->type == EV_KEY)
	{
		if (pad->binds)
			port_map_key(pad, event->code, event->value);
		else
			port_evdev_key(pad, event->code, event->value);
	}
	else if (event->type == EV_ABS)
	{
		if (pad->binds)
			port_map_abs(pad, event->code, event->value);
		else
			port_evdev_abs(pad, event->code, event->value);
	}
	return 0;
}
