/* port/runtime/gamepad_evdev_binds.c translates Linux gamepad events into
   the game's buttons and sticks using an SDL mapping from gamepad_evdev_maps.c.
   For example, a:b1 binds the device's button numbered 1 to SDL's A button.

   Start with port_evdev_init_map. It builds the bindings from one mapping
   line. port_map_key, port_map_abs and port_map_hat update the mapped
   controls as events arrive. port_map_state converts those controls to
   the game's button bits, analog bytes and stick positions. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>

#include "gamepad_evdev.h"
#include "gamepad_maps.h"

#define PORT_MAP_BINDS_MAX 64

static const char *const port_map_button_names[] = {
	"a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick", "leftshoulder", "rightshoulder",
	"dpup", "dpdown", "dpleft", "dpright", "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad",
};

static const char *const port_map_axis_names[PORT_MAP_AXIS_COUNT] = {
	"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger",
};

/* the device's key code for SDL's button N, or -1 */
static int port_map_button_code(const struct port_evdev_description *description, int n)
{
	int code;
	for (code = BTN_JOYSTICK; code < KEY_MAX; code++)
		if (port_bit(description->keys, code) && n-- == 0)
			return code;
	for (code = 0; code < BTN_JOYSTICK; code++)
		if (port_bit(description->keys, code) && n-- == 0)
			return code;
	return -1;
}

/* A hat code is a direction switch unless its pair of axes slides. */
static int port_map_is_hat(int code, unsigned char slides)
{
	return code >= ABS_HAT0X && code <= ABS_HAT3Y && !(slides >> (code - ABS_HAT0X) / 2 & 1);
}

/* Returns the device code for SDL axis N, or -1 if the device has no such
   axis. SDL axis numbers skip both axes of a direction switch. They include
   hat codes that the device uses for a sliding control. */
static int port_map_axis_code(const struct port_evdev_description *description, int n)
{
	int code;
	for (code = 0; code < ABS_MAX; code++)
	{
		if (port_map_is_hat(code, description->slides))
			continue;
		if (port_bit(description->axes, code) && n-- == 0)
			return code;
	}
	return -1;
}

/* the device's hat, 0 to 3, for SDL's hat N, or -1 */
static int port_map_hat_number(const struct port_evdev_description *description, int n)
{
	int hat;
	for (hat = 0; hat < 4; hat++)
		if (!(description->slides >> hat & 1) && (port_bit(description->axes, ABS_HAT0X + 2 * hat) || port_bit(description->axes, ABS_HAT0Y + 2 * hat)) &&
			n-- == 0)
			return hat;
	return -1;
}

/* Reads a decimal integer at text and returns its value. Sets *end to the
   first unread character, or NULL if there are no digits.
   Stop at limit or once the value reaches 100000. No device has that many
   parts. Leading zeros do not bring the value closer to the cutoff. */
static int port_map_number(const char *text, const char *limit, const char **end)
{
	int number = 0;
	const char *start = text;
	while (text < limit && *text >= '0' && *text <= '9' && number < 100000)
		number = number * 10 + (*text++ - '0');
	*end = text == start ? NULL : text;
	return number;
}

/* Fills in what BIND sets, from a field's name, KEY: the button, or the axis
   and its range. Returns 1, or 0 for a field that names no control (platform,
   hint, crc and the rest). */
static int port_map_parse_output(const char *key, size_t key_length, struct port_evdev_bind *bind)
{
	char half_output = 0;
	int i;
	if (*key == '+' || *key == '-')
	{
		half_output = *key;
		key++;
		key_length--;
	}
	for (i = 0; i < PORT_MAP_BUTTON_COUNT; i++)
		if (port_same_word(key, key_length, port_map_button_names[i]))
			break;
	if (i < PORT_MAP_BUTTON_COUNT)
	{
		bind->output = PORT_BIND_BUTTON;
		bind->target = (unsigned char)i;
	}
	else
	{
		for (i = 0; i < PORT_MAP_AXIS_COUNT; i++)
			if (port_same_word(key, key_length, port_map_axis_names[i]))
				break;
		if (i == PORT_MAP_AXIS_COUNT)
			return 0;
		bind->output = PORT_BIND_AXIS;
		bind->target = (unsigned char)i;
		bind->output_start = PORT_MAP_AXIS_MIN;
		bind->output_end = PORT_MAP_AXIS_MAX;
		if (i == PORT_MAP_LEFT_TRIGGER || i == PORT_MAP_RIGHT_TRIGGER || half_output == '+')
			bind->output_start = 0;
		else if (half_output == '-')
		{
			bind->output_start = 0;
			bind->output_end = PORT_MAP_AXIS_MIN;
		}
	}
	return 1;
}

/* Fills in what BIND reads, from a field's VALUE: bN a button, aN an axis
   (+aN and -aN a half of it, aN~ reversed), hN.M a hat's directions. Returns 1,
   or 0 when the device has no such part or the value fails the checks below. */
static int port_map_parse_input(const char *value, size_t value_length,
	const struct port_evdev_description *description, struct port_evdev_bind *bind)
{
	const char *after;
	char half_input = 0;
	int number, invert;
	if (*value == '+' || *value == '-')
	{
		half_input = *value;
		value++;
		value_length--;
	}
	if (value_length < 2)
		return 0;
	number = port_map_number(value + 1, value + value_length, &after);
	if (!after)
		return 0;
	if (*value == 'b' && after == value + value_length)
	{
		bind->input = PORT_BIND_BUTTON;
		bind->code = port_map_button_code(description, number);
	}
	else if (*value == 'a' && (after == value + value_length || (*after == '~' && after + 1 == value + value_length)))
	{
		invert = after < value + value_length && *after == '~';
		bind->input = PORT_BIND_AXIS;
		bind->code = port_map_axis_code(description, number);
		bind->input_start = half_input ? 0 : PORT_MAP_AXIS_MIN;
		bind->input_end = half_input == '-' ? PORT_MAP_AXIS_MIN : PORT_MAP_AXIS_MAX;
		if (invert)
		{
			int swap = bind->input_start;
			bind->input_start = bind->input_end;
			bind->input_end = swap;
		}
	}
	else if (*value == 'h' && after < value + value_length && *after == '.')
	{
		const char *mask_end;
		int mask = port_map_number(after + 1, value + value_length, &mask_end);
		if (mask_end != value + value_length || mask < 1 || mask > 15)
			return 0;
		bind->input = PORT_BIND_HAT;
		bind->code = port_map_hat_number(description, number);
		bind->hat_mask = (unsigned char)mask;
	}
	else
		return 0;
	return bind->code >= 0;
}

/* Binds a line's controls to the device's codes. Writes the bindings to BINDS
   and returns how many it kept, up to PORT_MAP_BINDS_MAX. Skip fields the
   parser cannot read and controls the device lacks. */
static int port_map_binds(const char *line, const struct port_evdev_description *description, struct port_evdev_bind *binds)
{
	const char *end = line + strlen(line), *field;
	int count = 0, skipped = 0;
	/* the GUID and the name come first */
	for (field = line; field < end && count < PORT_MAP_BINDS_MAX; field++)
	{
		const char *key, *value;
		size_t key_length, value_length;
		struct port_evdev_bind bind;
		field = port_map_field(field, end, &key, &key_length, &value, &value_length);
		if (skipped < 2)
		{
			skipped++;
			continue;
		}
		if (!key_length || !value_length)
			continue;
		memset(&bind, 0, sizeof(bind));
		if (port_map_parse_output(key, key_length, &bind) && port_map_parse_input(value, value_length, description, &bind))
			binds[count++] = bind;
	}
	return count;
}

void port_evdev_init_map(struct port_evdev_pad *pad, const struct port_evdev_description *description, const char *map)
{
	int i;
	pad->binds = calloc(PORT_MAP_BINDS_MAX, sizeof(*pad->binds));
	if (!pad->binds)
		return;
	pad->bind_count = port_map_binds(map, description, pad->binds);
	for (i = 0; i < ABS_CNT; i++)
	{
		struct input_absinfo info;
		pad->abs_minimum[i] = PORT_MAP_AXIS_MIN;
		pad->abs_maximum[i] = PORT_MAP_AXIS_MAX;
		if (port_bit(description->axes, i) && ioctl(pad->fd, EVIOCGABS(i), &info) >= 0 && info.maximum > info.minimum)
		{
			pad->abs_minimum[i] = info.minimum;
			pad->abs_maximum[i] = info.maximum;
		}
	}
}

/* Clamp before narrowing because a device can report values far outside its range. */
static int port_map_clamp(long long value)
{
	return value < PORT_MAP_AXIS_MIN ? PORT_MAP_AXIS_MIN : value > PORT_MAP_AXIS_MAX ? PORT_MAP_AXIS_MAX : (int)value;
}

/* Notes what a binding gives its control now: 1 for a button that is down, an
   axis's value, or 0 at rest. Several bindings can have one control. A button is
   down while one of them holds it, and an axis has the value furthest from rest,
   so letting one go leaves the control to another that is still held. */
static void port_map_give(struct port_evdev_pad *pad, struct port_evdev_bind *bind, int value)
{
	int i, furthest = 0;
	if (bind->gives == value)
		return;
	bind->gives = value;
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *other = &pad->binds[i];
		if (other->output == bind->output && other->target == bind->target && abs(other->gives) > abs(furthest))
			furthest = other->gives;
	}
	if (bind->output == PORT_BIND_AXIS)
		pad->map_axes[bind->target] = (short)furthest;
	else if (furthest)
		pad->map_buttons |= 1u << bind->target;
	else
		pad->map_buttons &= ~(1u << bind->target);
}

/* what a pressed key or direction gives */
static int port_map_pressed(const struct port_evdev_bind *bind)
{
	return bind->output == PORT_BIND_AXIS ? bind->output_end : 1;
}

/* a key gives what its first binding says */
void port_map_key(struct port_evdev_pad *pad, int code, int value)
{
	int i;
	for (i = 0; i < pad->bind_count; i++)
	{
		struct port_evdev_bind *bind = &pad->binds[i];
		if (bind->input != PORT_BIND_BUTTON || bind->code != code)
			continue;
		port_map_give(pad, bind, value ? port_map_pressed(bind) : 0);
		break;
	}
}

/* Update every binding for this hat. A binding is active if the hat
   points in any of the directions in its mask. */
void port_map_hat(struct port_evdev_pad *pad, int hat, int axis, int value)
{
	const signed char *axes = pad->hat_axes[hat];
	int i, mask;
	pad->hat_axes[hat][axis] = (signed char)(value < 0 ? -1 : value > 0 ? 1 : 0);
	mask = (axes[1] < 0 ? PORT_HAT_UP : 0) | (axes[0] > 0 ? PORT_HAT_RIGHT : 0) |
		(axes[1] > 0 ? PORT_HAT_DOWN : 0) | (axes[0] < 0 ? PORT_HAT_LEFT : 0);
	for (i = 0; i < pad->bind_count; i++)
	{
		struct port_evdev_bind *bind = &pad->binds[i];
		if (bind->input == PORT_BIND_HAT && bind->code == hat)
			port_map_give(pad, bind, mask & bind->hat_mask ? port_map_pressed(bind) : 0);
	}
}

/* what a binding gives for an axis's VALUE, which is in its range: a stick's or a
   trigger's place, or a button that is down from the middle of the range on */
static int port_map_axis_gives(const struct port_evdev_bind *bind, int value)
{
	const int input_length = bind->input_end - bind->input_start;
	if (bind->output == PORT_BIND_AXIS)
		return port_map_clamp(bind->output_start + ((long long)value - bind->input_start) *
			(bind->output_end - bind->output_start) / input_length);
	return input_length < 0 ? value <= bind->input_start + input_length / 2 : value >= bind->input_start + input_length / 2;
}

/* Takes an axis's new value, RAW, and scales it from the device's range. The
   first binding whose range holds the scaled value gives what it says. The
   axis's other bindings give nothing. */
void port_map_abs(struct port_evdev_pad *pad, int code, int raw)
{
	long long range;
	int i, value, found = 0;
	if (code < 0 || code >= ABS_CNT)
		return;
	if (port_map_is_hat(code, pad->slides))
	{
		port_map_hat(pad, (code - ABS_HAT0X) / 2, (code - ABS_HAT0X) % 2, raw);
		return;
	}
	/* An invalid range leaves the last value in effect. Unlike port_stick,
	   this step keeps SDL's Y direction until port_map_state reads the stick. */
	range = (long long)pad->abs_maximum[code] - pad->abs_minimum[code];
	if (range <= 0)
		return;
	value = port_map_clamp(((long long)raw - pad->abs_minimum[code]) * (PORT_MAP_AXIS_MAX - PORT_MAP_AXIS_MIN) / range +
		PORT_MAP_AXIS_MIN);
	for (i = 0; i < pad->bind_count; i++)
	{
		struct port_evdev_bind *bind = &pad->binds[i];
		const int low = bind->input_start < bind->input_end ? bind->input_start : bind->input_end;
		const int high = bind->input_start < bind->input_end ? bind->input_end : bind->input_start;
		const int holds = value >= low && value <= high;
		if (bind->input != PORT_BIND_AXIS || bind->code != code)
			continue;
		port_map_give(pad, bind, holds && !found ? port_map_axis_gives(bind, value) : 0);
		found |= holds;
	}
}

/* Round to the nearest trigger byte. Earlier scaling may already have
   truncated twice, so truncating again can lose a step. */
static unsigned char port_map_trigger(short value)
{
	return (unsigned char)(value <= 0 ? 0 : (value * 255 + PORT_MAP_AXIS_MAX / 2) / PORT_MAP_AXIS_MAX);
}

/* Reverse SDL's positive-down Y axis for the game. Keep zero at rest
   because a stick can be bound to buttons. */
static short port_map_stick_y(short value)
{
	return (short)(value ? -1 - value : 0);
}

/* The elements as the game's state, at the same places as by the kernel's names:
   leftshoulder is white, rightshoulder black */
void port_map_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT],
	short sticks[4])
{
	static const struct
	{
		unsigned char element;
		unsigned char analog;
	} faces[] = {
		{PORT_MAP_A, PORT_ANALOG_A}, {PORT_MAP_B, PORT_ANALOG_B}, {PORT_MAP_X, PORT_ANALOG_X}, {PORT_MAP_Y, PORT_ANALOG_Y},
		{PORT_MAP_RIGHT_SHOULDER, PORT_ANALOG_BLACK}, {PORT_MAP_LEFT_SHOULDER, PORT_ANALOG_WHITE},
	};
	static const struct
	{
		unsigned char element;
		unsigned short bit;
	} bits[] = {
		{PORT_MAP_DPAD_UP, PORT_PAD_UP}, {PORT_MAP_DPAD_DOWN, PORT_PAD_DOWN}, {PORT_MAP_DPAD_LEFT, PORT_PAD_LEFT},
		{PORT_MAP_DPAD_RIGHT, PORT_PAD_RIGHT}, {PORT_MAP_START, PORT_PAD_START}, {PORT_MAP_BACK, PORT_PAD_BACK},
		{PORT_MAP_LEFT_STICK, PORT_PAD_LEFT_THUMB}, {PORT_MAP_RIGHT_STICK, PORT_PAD_RIGHT_THUMB},
	};
	size_t i;
	*buttons = 0;
	for (i = 0; i < sizeof(bits) / sizeof(bits[0]); i++)
		if (pad->map_buttons & (1u << bits[i].element))
			*buttons |= bits[i].bit;
	for (i = 0; i < sizeof(faces) / sizeof(faces[0]); i++)
		analog[faces[i].analog] = pad->map_buttons & (1u << faces[i].element) ? 0xff : 0;
	if (pad->swap_mapped)
	{
		const unsigned char x = analog[PORT_ANALOG_X];
		analog[PORT_ANALOG_X] = analog[PORT_ANALOG_Y];
		analog[PORT_ANALOG_Y] = x;
	}
	analog[PORT_ANALOG_LEFT_TRIGGER] = port_map_trigger(pad->map_axes[PORT_MAP_LEFT_TRIGGER]);
	analog[PORT_ANALOG_RIGHT_TRIGGER] = port_map_trigger(pad->map_axes[PORT_MAP_RIGHT_TRIGGER]);
	sticks[0] = pad->map_axes[PORT_MAP_LEFT_X];
	sticks[1] = port_map_stick_y(pad->map_axes[PORT_MAP_LEFT_Y]);
	sticks[2] = pad->map_axes[PORT_MAP_RIGHT_X];
	sticks[3] = port_map_stick_y(pad->map_axes[PORT_MAP_RIGHT_Y]);
}
