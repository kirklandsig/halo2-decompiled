/* port/runtime/gamepad_evdev_binds.c translates Linux gamepad events into
   the game's buttons and sticks using an SDL mapping from gamepad_evdev_maps.c.
   For example, a:b1 binds the device's button numbered 1 to SDL's A button.
   These comments call SDL "the library".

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

/* the device's key code for the library's button N, or -1 */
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

/* its hat, 0 to 3, for the library's hat N, or -1 */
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

/* what an element's name, KEY, says that the binding sets; 0 for a field that is
   none of a gamepad's (platform, hint, crc and the rest) */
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

/* what its VALUE says that the binding reads: bN a button, aN an axis (+aN and
   -aN a half of it, aN~ reversed), hN.M a hat's directions. 0: the device has no
   such part, or the library would not read the value */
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

/* Binds a line's elements to the device's codes: how many are in BINDS. One that
   the device lacks, or that the library would not read, is left out */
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
	memset(pad->axis_match, -1, sizeof(pad->axis_match));
}

static void port_map_button(struct port_evdev_pad *pad, int target, int down)
{
	if (down)
		pad->map_buttons |= 1u << target;
	else
		pad->map_buttons &= ~(1u << target);
}

/* Clamp before narrowing because a device can report values far outside its range. */
static int port_map_clamp(long long value)
{
	return value < PORT_MAP_AXIS_MIN ? PORT_MAP_AXIS_MIN : value > PORT_MAP_AXIS_MAX ? PORT_MAP_AXIS_MAX : (int)value;
}

static void port_map_axis(struct port_evdev_pad *pad, int target, int value)
{
	pad->map_axes[target] = (short)port_map_clamp(value);
}

/* puts a binding's output back at rest: a button up, an axis at 0 */
static void port_map_reset(struct port_evdev_pad *pad, const struct port_evdev_bind *bind)
{
	if (bind->output == PORT_BIND_AXIS)
		port_map_axis(pad, bind->target, 0);
	else
		port_map_button(pad, bind->target, 0);
}

/* a key sets what its first binding says */
void port_map_key(struct port_evdev_pad *pad, int code, int value)
{
	int i;
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *bind = &pad->binds[i];
		if (bind->input != PORT_BIND_BUTTON || bind->code != code)
			continue;
		if (bind->output == PORT_BIND_AXIS)
			port_map_axis(pad, bind->target, value ? bind->output_end : bind->output_start);
		else
			port_map_button(pad, bind->target, value != 0);
		break;
	}
}

/* a hat sets the bindings of the directions that have changed */
void port_map_hat(struct port_evdev_pad *pad, int hat, int axis, int value)
{
	unsigned char mask, changed;
	int i;
	pad->hat_axes[hat][axis] = (signed char)(value < 0 ? -1 : value > 0 ? 1 : 0);
	mask = (unsigned char)((pad->hat_axes[hat][1] < 0 ? PORT_HAT_UP : 0) | (pad->hat_axes[hat][0] > 0 ? PORT_HAT_RIGHT : 0) |
		(pad->hat_axes[hat][1] > 0 ? PORT_HAT_DOWN : 0) | (pad->hat_axes[hat][0] < 0 ? PORT_HAT_LEFT : 0));
	changed = (unsigned char)(mask ^ pad->hat_mask[hat]);
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *bind = &pad->binds[i];
		if (bind->input != PORT_BIND_HAT || bind->code != hat || !(changed & bind->hat_mask))
			continue;
		if (!(mask & bind->hat_mask))
			port_map_reset(pad, bind);
		else if (bind->output == PORT_BIND_AXIS)
			port_map_axis(pad, bind->target, bind->output_end);
		else
			port_map_button(pad, bind->target, 1);
	}
	pad->hat_mask[hat] = mask;
}

/* An axis sets what the first binding says whose range holds its value (scaled
   from the device's range). Where another output takes over, the one before is
   put back at rest */
void port_map_abs(struct port_evdev_pad *pad, int code, int raw)
{
	const struct port_evdev_bind *match = NULL, *last;
	long long range, scaled;
	int i, value, found = -1;
	if (code < 0 || code >= ABS_CNT)
		return;
	if (port_map_is_hat(code, pad->slides))
	{
		port_map_hat(pad, (code - ABS_HAT0X) / 2, (code - ABS_HAT0X) % 2, raw);
		return;
	}
	/* An invalid range leaves the last binding in effect. Unlike port_stick,
	   this step keeps SDL's Y direction until port_map_state reads the stick. */
	range = (long long)pad->abs_maximum[code] - pad->abs_minimum[code];
	if (range <= 0)
		return;
	scaled = ((long long)raw - pad->abs_minimum[code]) * (PORT_MAP_AXIS_MAX - PORT_MAP_AXIS_MIN) / range + PORT_MAP_AXIS_MIN;
	value = port_map_clamp(scaled);
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *bind = &pad->binds[i];
		int low = bind->input_start < bind->input_end ? bind->input_start : bind->input_end;
		int high = bind->input_start < bind->input_end ? bind->input_end : bind->input_start;
		if (bind->input == PORT_BIND_AXIS && bind->code == code && value >= low && value <= high)
		{
			match = bind;
			found = i;
			break;
		}
	}
	last = pad->axis_match[code] >= 0 ? &pad->binds[pad->axis_match[code]] : NULL;
	if (last && (!match || last->output != match->output || last->target != match->target))
		port_map_reset(pad, last);
	if (match && match->output == PORT_BIND_AXIS)
	{
		/* A full stick axis usually needs no second division. */
		if (match->input_start != match->output_start || match->input_end != match->output_end)
			value = (int)(match->output_start + ((long long)value - match->input_start) *
				(match->output_end - match->output_start) / (match->input_end - match->input_start));
		port_map_axis(pad, match->target, value);
	}
	else if (match)
	{
		int threshold = match->input_start + (match->input_end - match->input_start) / 2;
		port_map_button(pad, match->target,
			match->input_end < match->input_start ? value <= threshold : value >= threshold);
	}
	pad->axis_match[code] = (signed char)found;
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
