/* Linux gamepads. Scan event devices and bind their controls using a
   controller map or the kernel layout. The reader thread publishes state
   to input.c and sends rumble back to the device. A virtual pad can mirror
   a physical one, so it waits for independent input before taking a port.
   Keep short presses until the game has had a chance to read them. */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "runtime.h"
#include "monotonic.h"
#include "gamepad_maps.h"
#include "host_settings.h"
#include "host_faults.h" /* port_host_fault_stack */

/* the game's digital button bits and analog button bytes are in
   runtime.h: PORT_PAD_ and PORT_ANALOG_ */

/* the axes the backend reads, with the range a device without range
   information (a pipe in a test) is taken to have */
enum
{
	PORT_AXIS_LEFT_X,
	PORT_AXIS_LEFT_Y,
	PORT_AXIS_RIGHT_X,
	PORT_AXIS_RIGHT_Y,
	PORT_AXIS_LEFT_TRIGGER,
	PORT_AXIS_RIGHT_TRIGGER,
	PORT_AXIS_LEFT_TRIGGER_ALT,
	PORT_AXIS_RIGHT_TRIGGER_ALT,
	PORT_AXIS_LEFT_TRIGGER_HAT,
	PORT_AXIS_RIGHT_TRIGGER_HAT,
	PORT_AXIS_HAT_X,
	PORT_AXIS_HAT_Y,
	PORT_AXIS_COUNT
};

static const struct
{
	int code;
	int minimum;
	int maximum;
} port_axes[PORT_AXIS_COUNT] = {
	{ABS_X, -32768, 32767},
	{ABS_Y, -32768, 32767},
	{ABS_RX, -32768, 32767},
	{ABS_RY, -32768, 32767},
	{ABS_Z, 0, 255},
	{ABS_RZ, 0, 255},
	{ABS_BRAKE, 0, 255},
	{ABS_GAS, 0, 255},
	{ABS_HAT2Y, 0, 255},
	{ABS_HAT2X, 0, 255},
	{ABS_HAT0X, -1, 1},
	{ABS_HAT0Y, -1, 1},
};

#define PORT_EVDEV_MAX 12 /* four that play and as many copies, and some to spare */
#define PORT_EVDEV_STEAM_PAD 0x28de11ffu /* the pad Steam makes, by its maker's and model's numbers */
#define PORT_EVDEV_WAITS (-2) /* port_evdev_add: taken, with no port yet */
/* a copy's press comes so long after the pad's at most, and so long before
   it, in nanoseconds; and the thread's step while one is looked at */
#define PORT_EVDEV_COPY_AFTER 150000000ull
#define PORT_EVDEV_COPY_BEFORE 40000000ull
#define PORT_EVDEV_COPY_TICK_MS 20
#define PORT_EVDEV_STIRS 32 /* a real pad's last presses, for a copy that is read after several */
#define PORT_EVDEV_COPY_SHARES 12 /* so many presses shared in a row, */
#define PORT_EVDEV_COPY_SPREAD 40000000ll /* whose distances differ by no more: a copy */

/* a map's elements: the library's button and axis names, in its
   order */
enum
{
	PORT_MAP_A,
	PORT_MAP_B,
	PORT_MAP_X,
	PORT_MAP_Y,
	PORT_MAP_BACK,
	PORT_MAP_GUIDE,
	PORT_MAP_START,
	PORT_MAP_LEFT_STICK,
	PORT_MAP_RIGHT_STICK,
	PORT_MAP_LEFT_SHOULDER,
	PORT_MAP_RIGHT_SHOULDER,
	PORT_MAP_DPAD_UP,
	PORT_MAP_DPAD_DOWN,
	PORT_MAP_DPAD_LEFT,
	PORT_MAP_DPAD_RIGHT,
	PORT_MAP_BUTTON_COUNT = 21 /* misc1, the four paddles and the touchpad follow */
};

enum
{
	PORT_MAP_LEFT_X,
	PORT_MAP_LEFT_Y,
	PORT_MAP_RIGHT_X,
	PORT_MAP_RIGHT_Y,
	PORT_MAP_LEFT_TRIGGER,
	PORT_MAP_RIGHT_TRIGGER,
	PORT_MAP_AXIS_COUNT
};

/* what a binding reads and what it sets */
enum
{
	PORT_BIND_BUTTON = 1,
	PORT_BIND_AXIS,
	PORT_BIND_HAT
};

/* one element of a map's line, with the device's code it reads */
struct port_evdev_bind
{
	unsigned char input;    /* PORT_BIND_BUTTON, _AXIS or _HAT */
	unsigned char output;   /* PORT_BIND_BUTTON or _AXIS */
	unsigned char target;   /* the element: a PORT_MAP_ button or axis */
	unsigned char hat_mask; /* a hat input's direction: 1 up, 2 right, 4 down, 8 left */
	int code;               /* the device's key or axis code, or a hat's number (0-3) */
	int input_minimum;      /* an axis input's range, -32768 to 32767; reversed by ~ */
	int input_maximum;
	int output_minimum;     /* an axis output's range */
	int output_maximum;
};

#define PORT_MAP_BINDS_MAX 64
#define PORT_MAP_AXIS_MIN (-32768)
#define PORT_MAP_AXIS_MAX 32767

/* who a gamepad is: its bus, vendor, product and version, its own
   number (empty: it has none) and where it is plugged in */
struct port_evdev_identity
{
	struct input_id id;
	char number[128];
	char where[128];
};

struct port_evdev_pad
{
	int fd; /* -1: the entry is free */
	int port; /* -1: it has none yet */
	dev_t device; /* 0 for a stream that is not a device */
	struct port_evdev_identity who;
	int is_virtual;   /* a program's device, possibly a copy */
	int apart;        /* no copy: it had a press that no real pad shared */
	unsigned down;    /* what was down at its last report (port_evdev_down) */
	uint64_t stirred[PORT_EVDEV_STIRS]; /* when something of it went down (nanoseconds), and how often it has */
	unsigned stirs;
	uint64_t pressed; /* the press of a program's pad that is looked at, or 0 */
	int used;         /* a program's pad that has been pressed */
	int shares;       /* its presses in a row that a real pad shared */
	long long least, most; /* and how long after that one's they came */
	int described; /* it answers an event device's calls (a pipe in a test does not) */
	unsigned char axes[ABS_MAX / 8 + 1]; /* the axes it reports, then */
	int z_is_stick; /* ABS_Z and ABS_RZ are the right stick */
	int turned;     /* and ABS_RX and ABS_RY the triggers, */
	int settled;    /* which is known, or needs no look any more (port_evdev_rest) */
	int silent;     /* the device has not told of its sticks yet (port_evdev_is_silent) */
	unsigned char slides; /* a bit for each hat that slides, */
	int clicks;     /* and it has keys for the direction pad */
	int swap_xy; /* the two are named by position, or HALO2_PORT_GAMEPAD_SWAP_XY when the pad was attached */
	int no_bumpers; /* it has neither BTN_TL nor BTN_TR */
	int timed; /* its events carry the steady clock's time */
	uint64_t when; /* the last event's (nanoseconds; 0: not known) */
	int minimum[PORT_AXIS_COUNT];
	int maximum[PORT_AXIS_COUNT];
	int swap_mapped; /* the port's own map, with HALO2_PORT_GAMEPAD_SWAP_XY at 1 */
	/* the state being built from the events since the last report */
	unsigned short key_bits;
	unsigned short hat_bits;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	int dropping; /* after SYN_DROPPED: events are skipped until a report */
	/* a part of an event a pipe gave without the rest */
	unsigned char partial[sizeof(struct input_event)];
	size_t partial_length;
	/* rumble: whether the device takes it, the number the kernel
	   gave the gamepad's effect (-1 before the first upload), the sends it
	   refused in a row, the speeds last sent and when */
	int rumble;
	int effect;
	int refused;
	unsigned short sent_left;
	unsigned short sent_right;
	long long sent_at;
	/* a mapped pad (binds NULL for the kernel's layout): its
	   bindings, each axis's range, the binding each axis last matched
	   (-1 none), each hat's two axes and directions, and the elements'
	   state, the library's buttons as bits and its axes */
	struct port_evdev_bind *binds;
	int bind_count;
	int abs_minimum[ABS_CNT];
	int abs_maximum[ABS_CNT];
	signed char axis_match[ABS_CNT];
	signed char hat_axes[4][2];
	unsigned char hat_mask[4];
	unsigned int map_buttons;
	short map_axes[PORT_MAP_AXIS_COUNT];
};

/* the thread's step while a gamepad that takes rumble is plugged in, and
   otherwise (only new devices and the stream's events to wait for) */
#define PORT_EVDEV_RUMBLE_TICK_MS 8
#define PORT_EVDEV_IDLE_TICK_MS 250
/* an effect's length on the device (its field's largest value), how
   often a speed held that long is sent again, and the refusals in a row
   after which a gamepad is left without rumble */
#define PORT_EVDEV_EFFECT_LENGTH_MS 0xffff
#define PORT_EVDEV_RUMBLE_REFRESH_MS 30000
#define PORT_EVDEV_RUMBLE_REFUSALS 3

static struct port_evdev_pad port_evdev_pads[PORT_EVDEV_MAX];
static pthread_mutex_t port_evdev_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t port_evdev_once = PTHREAD_ONCE_INIT;
static int port_evdev_running;
static int port_evdev_wake[2] = {-1, -1};

/* devices found not to be gamepads, so the search does not open them
   again each second: by device number and the node's inode, since the
   kernel gives a number freed by an unplugged device to the next one and
   the node is made anew for it. A search drops those it no longer met, so
   the list is never longer than the folder. The backend's thread alone
   uses it. */
struct port_evdev_reject
{
	dev_t device;
	ino_t node;
	int met; /* by the search now running */
};
static struct port_evdev_reject *port_evdev_rejected;
static int port_evdev_rejected_count;
static int port_evdev_rejected_capacity;

/* the gamepad each of the game's ports last held (known 0: none yet, or a
   stream that is not a device); under port_evdev_lock */
#define PORT_EVDEV_PORTS 4
static struct
{
	int known;
	struct port_evdev_identity who;
	int spoke; /* a real pad has sent something in it */
} port_evdev_last[PORT_EVDEV_PORTS];

/* ---- the mapping ---- */

/* an axis value as a stick value, -32768 to 32767 (up positive when
   inverted: the kernel's y is positive down, the game's up; every bit turned
   over, so that -32768 is 32767 and -1 is 0) */
static short port_stick(const struct port_evdev_pad *pad, int axis, int value, int invert)
{
	long long range = (long long)pad->maximum[axis] - pad->minimum[axis];
	long long scaled;
	if (range <= 0)
		return 0;
	scaled = ((long long)value - pad->minimum[axis]) * 65535 / range - 32768;
	if (scaled < -32768)
		scaled = -32768;
	if (scaled > 32767)
		scaled = 32767;
	if (invert)
		scaled = -1 - scaled;
	return (short)scaled;
}

/* an axis value as an analog button, 0 to 255: the highest 8 bits of a range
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

static int port_bit(const unsigned char *bits, int n)
{
	return (bits[n / 8] >> (n % 8)) & 1;
}

/* whether a trigger has an axis (usual, one of ABS_Z and ABS_RZ, or other,
   one of ABS_BRAKE and ABS_GAS, or one of the third hat, where that slides):
   its key then says nothing more */
static int port_evdev_trigger_axis(const struct port_evdev_pad *pad, int usual, int other)
{
	return (port_bit(pad->axes, usual) && !pad->z_is_stick) || port_bit(pad->axes, other) || (pad->slides & 4);
}

static void port_evdev_key(struct port_evdev_pad *pad, int code, int value)
{
	int down = value != 0; /* 1 pressed, 2 repeated, 0 released */
	int analog = -1;
	unsigned short bit = 0;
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
	if ((pad->slides & 1) && pad->clicks)
		return 0;
	return from < range ? -1 : from > 3 * range ? 1 : 0;
}

static void port_evdev_abs(struct port_evdev_pad *pad, int code, int value)
{
	if (pad->turned && !pad->z_is_stick)
		code = code == ABS_Z ? ABS_RX : code == ABS_RZ ? ABS_RY : code == ABS_RX ? ABS_Z : code == ABS_RY ? ABS_RZ : code;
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
		if (pad->slides & 4)
			pad->analog[PORT_ANALOG_LEFT_TRIGGER] = port_trigger(pad, PORT_AXIS_LEFT_TRIGGER_HAT, value);
		break;
	case ABS_HAT2X:
		if (pad->slides & 4)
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

/* ---- maps ---- */

static const char *const port_map_button_names[] = {
	"a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick", "leftshoulder", "rightshoulder",
	"dpup", "dpdown", "dpleft", "dpright", "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad",
};

static const char *const port_map_axis_names[PORT_MAP_AXIS_COUNT] = {
	"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger",
};

/* the lines read (their GUIDs, parsed), in the order read */
struct port_evdev_map
{
	unsigned char guid[16];
	char *line;
};

static struct port_evdev_map *port_evdev_maps;
static int port_evdev_map_count;
static int port_evdev_map_capacity;

/* SDL_GAMECONTROLLER_IGNORE_DEVICES and _EXCEPT: vendor << 16 | product */
#define PORT_EVDEV_IGNORE_MAX PORT_MAP_IDS_MAX
static unsigned int port_evdev_ignored[PORT_EVDEV_IGNORE_MAX];
static int port_evdev_ignored_count;
static unsigned int port_evdev_excepted[PORT_EVDEV_IGNORE_MAX];
static int port_evdev_excepted_count = -1; /* -1: the variable is not set */

/* what the backend reads of a device to find its line and bind it */
struct port_evdev_description
{
	unsigned char guid[16];
	int by_ids; /* the GUID holds the vendor and product (else the name) */
	unsigned int ids; /* vendor << 16 | product */
	struct port_evdev_identity who;
	char name[128];
	unsigned char keys[KEY_MAX / 8 + 1];
	unsigned char axes[ABS_MAX / 8 + 1];
	unsigned char slides; /* a bit for each hat that does (port_evdev_slides) */
};

/* the CRC-16 the library checks a device's name with (the reflected
   polynomial 0xa001 from 0, as in CRC-16/ARC) */
static unsigned short port_crc16(const char *text)
{
	unsigned short crc = 0;
	for (; *text; text++)
	{
		int bit;
		crc ^= (unsigned char)*text;
		for (bit = 0; bit < 8; bit++)
			crc = (unsigned short)(crc & 1 ? (crc >> 1) ^ 0xa001 : crc >> 1);
	}
	return crc;
}

/* keeps one line if it is for this host: a GUID of 32 hex digits, then
   the name and the elements, with no platform other than Linux and every
   condition holding */
static void port_evdev_maps_add_line(const char *line, const char *end)
{
	unsigned char guid[16];
	if (port_map_line(&line, end, "Linux", guid) != PORT_MAP_GOOD)
		return;
	if (port_evdev_map_count == port_evdev_map_capacity)
	{
		int capacity = port_evdev_map_capacity ? port_evdev_map_capacity * 2 : 16;
		struct port_evdev_map *grown = realloc(port_evdev_maps, (size_t)capacity * sizeof(*grown));
		if (!grown)
			return;
		port_evdev_maps = grown;
		port_evdev_map_capacity = capacity;
	}
	port_evdev_maps[port_evdev_map_count].line = strndup(line, (size_t)(end - line));
	if (!port_evdev_maps[port_evdev_map_count].line)
		return;
	memcpy(port_evdev_maps[port_evdev_map_count].guid, guid, sizeof(guid));
	port_evdev_map_count++;
}

/* every line of a text (a variable's value or a file's) */
static void port_evdev_maps_add_text(const char *text, size_t length)
{
	const char *end = text + length;
	while (text < end)
	{
		const char *line_end = text;
		while (line_end < end && *line_end != '\n' && *line_end != '\r')
			line_end++;
		port_evdev_maps_add_line(text, line_end);
		text = line_end + 1;
	}
}

/* whether a setting is the port's own, whose text the player hears about */
static int port_evdev_own_setting(const char *name)
{
	return strncmp(name, "HALO2_", 6) == 0;
}

static void port_evdev_maps_add_variable(const char *name)
{
	const char *text = port_setting(name);
	if (!text)
		return;
	port_evdev_maps_add_text(text, strlen(text));
	if (port_evdev_own_setting(name))
		port_map_tell(name, text, strlen(text), "Linux");
}

/* the lines of the file a variable names (a file of up to 16 MB) */
static void port_evdev_maps_add_file(const char *name)
{
	const char *path = port_setting(name);
	FILE *file;
	char *text;
	long length;
	if (!path)
		return;
	file = fopen(path, "rb");
	if (!file)
	{
		fprintf(stderr, "port runtime: gamepads: %s names a file that does not open (%s)\n", name, path);
		return;
	}
	if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && length <= 16 * 1024 * 1024 &&
		fseek(file, 0, SEEK_SET) == 0 && (text = malloc((size_t)length)) != NULL)
	{
		if (fread(text, 1, (size_t)length, file) == (size_t)length)
		{
			const size_t plain = port_map_plain(text, (size_t)length);
			port_evdev_maps_add_text(text, plain);
			if (port_evdev_own_setting(name))
				port_map_tell(name, text, plain, "Linux");
		}
		free(text);
	}
	fclose(file);
}

/* the lines and the device lists, once, when the backend starts */
static void port_evdev_load_maps(void)
{
	port_evdev_maps_add_file("SDL_GAMECONTROLLERCONFIG_FILE");
	port_evdev_maps_add_variable("SDL_GAMECONTROLLERCONFIG");
	port_evdev_maps_add_file("HALO2_PORT_GAMEPAD_MAP_FILE");
	port_evdev_maps_add_variable("HALO2_PORT_GAMEPAD_MAP");
	port_evdev_ignored_count = port_map_ids("SDL_GAMECONTROLLER_IGNORE_DEVICES", port_evdev_ignored);
	if (port_evdev_ignored_count < 0)
		port_evdev_ignored_count = 0;
	port_evdev_excepted_count = port_map_ids("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", port_evdev_excepted);
}

/* the hats that slide, a bit each. A hat has nine places, and the kernel gives
   a real one -1, 0 and 1. A touch pad or a trigger that comes as a hat's axis
   has many, and the driver says how fine they are or how far they tremble */
static unsigned char port_evdev_slides(int fd, const unsigned char *axes)
{
	unsigned char slides = 0;
	int code;
	for (code = ABS_HAT0X; code <= ABS_HAT3Y; code++)
	{
		struct input_absinfo info;
		if (port_bit(axes, code) && ioctl(fd, EVIOCGABS(code), &info) >= 0 && (info.minimum < -1 || info.maximum > 1) &&
			(info.fuzz || info.flat || info.resolution))
			slides |= (unsigned char)(1u << (code - ABS_HAT0X) / 2);
	}
	return slides;
}

/* reads a device's identity, name and codes; 0 when it is not an event
   device (a pipe in a test) */
static int port_evdev_describe(int fd, struct port_evdev_description *description)
{
	struct input_id id;
	unsigned short crc;
	memset(description, 0, sizeof(*description));
	if (ioctl(fd, EVIOCGID, &id) < 0)
		return 0;
	if (ioctl(fd, EVIOCGNAME(sizeof(description->name) - 1), description->name) < 0)
		description->name[0] = 0;
	description->name[sizeof(description->name) - 1] = 0;
	if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(description->keys)), description->keys) < 0)
		memset(description->keys, 0, sizeof(description->keys));
	if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(description->axes)), description->axes) < 0)
		memset(description->axes, 0, sizeof(description->axes));
	description->slides = port_evdev_slides(fd, description->axes);
	description->ids = (unsigned int)id.vendor << 16 | id.product;
	description->who.id = id;
	if (ioctl(fd, EVIOCGUNIQ(sizeof(description->who.number) - 1), description->who.number) < 0)
		memset(description->who.number, 0, sizeof(description->who.number));
	if (ioctl(fd, EVIOCGPHYS(sizeof(description->who.where) - 1), description->who.where) < 0)
		memset(description->who.where, 0, sizeof(description->who.where));
	crc = port_crc16(description->name);
	description->guid[0] = (unsigned char)id.bustype;
	description->guid[1] = (unsigned char)(id.bustype >> 8);
	description->guid[2] = (unsigned char)crc;
	description->guid[3] = (unsigned char)(crc >> 8);
	description->by_ids = id.vendor && id.product;
	if (description->by_ids)
	{
		description->guid[4] = (unsigned char)id.vendor;
		description->guid[5] = (unsigned char)(id.vendor >> 8);
		description->guid[8] = (unsigned char)id.product;
		description->guid[9] = (unsigned char)(id.product >> 8);
		description->guid[12] = (unsigned char)id.version;
		description->guid[13] = (unsigned char)(id.version >> 8);
	}
	else
		strncpy((char *)description->guid + 4, description->name, 11);
	return 1;
}

/* whether the library's device lists leave the device out */
static int port_evdev_ignored_device(const struct port_evdev_description *description)
{
	int i;
	for (i = 0; i < port_evdev_ignored_count; i++)
		if (port_evdev_ignored[i] == description->ids)
			return 1;
	if (port_evdev_excepted_count < 0)
		return 0;
	for (i = 0; i < port_evdev_excepted_count; i++)
		if (port_evdev_excepted[i] == description->ids)
			return 0;
	return 1;
}

/* the line for a device, or NULL: the bus, vendor and product (or name)
   must agree; the version agreeing counts 2, a check of 0 or the name's
   1; the best, and of equals the last read */
static const char *port_evdev_find_map(const struct port_evdev_description *description)
{
	const char *best = NULL;
	int best_score = -1, i;
	for (i = 0; i < port_evdev_map_count; i++)
	{
		const unsigned char *guid = port_evdev_maps[i].guid;
		int score = 0;
		if (memcmp(guid, description->guid, 2) != 0)
			continue;
		if (description->by_ids)
		{
			if (memcmp(guid + 4, description->guid + 4, 8) != 0 || memcmp(guid + 14, description->guid + 14, 2) != 0)
				continue;
			if (memcmp(guid + 12, description->guid + 12, 2) == 0)
				score += 2;
		}
		else
		{
			if (memcmp(guid + 4, description->guid + 4, 12) != 0)
				continue;
			score += 2;
		}
		if ((guid[2] == 0 && guid[3] == 0) || memcmp(guid + 2, description->guid + 2, 2) == 0)
			score += 1;
		if (score >= best_score)
		{
			best = port_evdev_maps[i].line;
			best_score = score;
		}
	}
	return best;
}

/* the port's own maps. The kernel has drivers for the pads of a few makers. For
   all others it counts: button n is BTN_A + n - 1, whatever is written on it.
   So a pad with BTN_A may still have its buttons in an order of its own, which
   shows in the codes it reports:
   - thirteen or fourteen from BTN_A on with none left out: the PlayStation
     pads' order, by place. Of the pads with so many that the open-source
     library SDL has a line for, all 25 models have this order whose triggers
     are axes beside the sticks', and 22 of 32 whose triggers are buttons,
     for the PlayStation 3 and the Switch. (The order that Android's pads
     follow needs fifteen for two sticks to press.) Its axes say where the
     triggers are: on the two beside the right stick's, or on the buttons 7
     and 8;
   - as many, by Nintendo: the Switch Pro Controller by radio, where the
     kernel is older than its driver;
   - ten or eleven, by Microsoft: an Xbox One pad's first program by radio. */
#define PORT_EVDEV_OWN "00000000000000000000000000000000,"
#define PORT_EVDEV_OWN_PLACES "leftx:a0,lefty:a1,leftshoulder:b4,rightshoulder:b5,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
#define PORT_EVDEV_OWN_PLAYSTATION PORT_EVDEV_OWN "pads with the order of PlayStation's," PORT_EVDEV_OWN_PLACES \
	"a:b1,b:b2,x:b0,y:b3,back:b8,start:b9,leftstick:b10,rightstick:b11,rightx:a2,"

static const char *port_evdev_own_map(const struct port_evdev_description *description)
{
	const unsigned char *keys = description->keys, *axes = description->axes;
	int code, first = BTN_JOYSTICK, sticks = 0;
	while (first < BTN_DIGI && !port_bit(keys, first))
		first++;
	for (code = first; code < BTN_DIGI && port_bit(keys, code); code++)
		;
	for (; code < BTN_DIGI; code++)
		if (port_bit(keys, code))
			return NULL; /* one left out: they are named */
	if (first != BTN_A || port_bit(axes, ABS_GAS) || port_bit(axes, ABS_BRAKE))
		return NULL;
	for (code = BTN_DIGI - 1; !port_bit(keys, code); code--)
		;
	for (first = ABS_X; first <= ABS_RZ; first++)
		sticks |= port_bit(axes, first) << first;
	if (code == BTN_MODE || code == BTN_THUMBL)
	{
		if (description->who.id.vendor == 0x057e)
			return PORT_EVDEV_OWN "a Switch Pro Controller," PORT_EVDEV_OWN_PLACES "a:b0,b:b1,x:b2,y:b3,back:b8,start:b9,"
				"leftstick:b10,rightstick:b11,rightx:a2,righty:a3,lefttrigger:b6,righttrigger:b7,";
		if (sticks == 0x3f)
			return PORT_EVDEV_OWN_PLAYSTATION "righty:a5,lefttrigger:a3,righttrigger:a4,";
		if (sticks == (1 << ABS_X | 1 << ABS_Y | 1 << ABS_Z | 1 << ABS_RZ))
			return PORT_EVDEV_OWN_PLAYSTATION "righty:a3,lefttrigger:b6,righttrigger:b7,";
	}
	else if ((code == BTN_TR2 || code == BTN_SELECT) && description->who.id.vendor == 0x045e && sticks == 0x3f)
		return PORT_EVDEV_OWN "an Xbox One pad's first program," PORT_EVDEV_OWN_PLACES "a:b0,b:b1,x:b2,y:b3,back:b6,start:b7,"
			"leftstick:b8,rightstick:b9,rightx:a3,righty:a4,lefttrigger:a2,righttrigger:a5,";
	return NULL;
}

/* the device's key code of the library's button n, its axis code of
   axis n and its hat number of hat n, or -1 */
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

static int port_map_axis_code(const struct port_evdev_description *description, int n)
{
	int code;
	for (code = 0; code < ABS_MAX; code++)
	{
		if (code >= ABS_HAT0X && code <= ABS_HAT3Y && !(description->slides >> (code - ABS_HAT0X) / 2 & 1))
			continue;
		if (port_bit(description->axes, code) && n-- == 0)
			return code;
	}
	return -1;
}

static int port_map_hat_number(const struct port_evdev_description *description, int n)
{
	int hat;
	for (hat = 0; hat < 4; hat++)
		if (!(description->slides >> hat & 1) && (port_bit(description->axes, ABS_HAT0X + 2 * hat) || port_bit(description->axes, ABS_HAT0Y + 2 * hat)) &&
			n-- == 0)
			return hat;
	return -1;
}

/* a whole number at text; its end in *end, or NULL when there is none */
static int port_map_number(const char *text, const char *limit, const char **end)
{
	int number = 0;
	const char *start = text;
	while (text < limit && *text >= '0' && *text <= '9' && number < 100000)
		number = number * 10 + (*text++ - '0');
	*end = text == start ? NULL : text;
	return number;
}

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
			return 0; /* platform, hint, crc and the rest */
		bind->output = PORT_BIND_AXIS;
		bind->target = (unsigned char)i;
		bind->output_minimum = PORT_MAP_AXIS_MIN;
		bind->output_maximum = PORT_MAP_AXIS_MAX;
		if (i == PORT_MAP_LEFT_TRIGGER || i == PORT_MAP_RIGHT_TRIGGER || half_output == '+')
			bind->output_minimum = 0;
		else if (half_output == '-')
		{
			bind->output_minimum = 0;
			bind->output_maximum = PORT_MAP_AXIS_MIN;
		}
	}
	return 1;
}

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
		bind->input_minimum = half_input ? 0 : PORT_MAP_AXIS_MIN;
		bind->input_maximum = half_input == '-' ? PORT_MAP_AXIS_MIN : PORT_MAP_AXIS_MAX;
		if (invert)
		{
			int swap = bind->input_minimum;
			bind->input_minimum = bind->input_maximum;
			bind->input_maximum = swap;
		}
	}
	else if (*value == 'h' && after < value + value_length && *after == '.')
	{
		const char *mask_end;
		int mask = port_map_number(after + 1, value + value_length, &mask_end);
		if (!mask_end || mask_end != value + value_length || mask < 1 || mask > 15)
			return 0;
		bind->input = PORT_BIND_HAT;
		bind->code = port_map_hat_number(description, number);
		bind->hat_mask = (unsigned char)mask;
	}
	else
		return 0;
	return bind->code >= 0;
}

/* a line's elements bound to the device's codes: the count kept in binds
   (an element the device lacks, or one the library would not read, is
   left out) */
static int port_map_binds(const char *line, const struct port_evdev_description *description,
	struct port_evdev_bind *binds, int capacity)
{
	const char *end = line + strlen(line), *field;
	int count = 0, skipped = 0;
	/* the GUID and the name come first */
	for (field = line; field < end && count < capacity; field++)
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

static void port_map_button(struct port_evdev_pad *pad, int target, int down)
{
	if (down)
		pad->map_buttons |= 1u << target;
	else
		pad->map_buttons &= ~(1u << target);
}

static void port_map_axis(struct port_evdev_pad *pad, int target, int value)
{
	pad->map_axes[target] = (short)(value < PORT_MAP_AXIS_MIN ? PORT_MAP_AXIS_MIN : value > PORT_MAP_AXIS_MAX ? PORT_MAP_AXIS_MAX : value);
}

/* a binding's output back at rest: a button up, an axis at 0 */
static void port_map_reset(struct port_evdev_pad *pad, const struct port_evdev_bind *bind)
{
	if (bind->output == PORT_BIND_AXIS)
		port_map_axis(pad, bind->target, 0);
	else
		port_map_button(pad, bind->target, 0);
}

/* a key's event on a mapped pad: its first binding */
static void port_map_key(struct port_evdev_pad *pad, int code, int value)
{
	int i;
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *bind = &pad->binds[i];
		if (bind->input != PORT_BIND_BUTTON || bind->code != code)
			continue;
		if (bind->output == PORT_BIND_AXIS)
			port_map_axis(pad, bind->target, value ? bind->output_maximum : bind->output_minimum);
		else
			port_map_button(pad, bind->target, value != 0);
		break;
	}
}

/* a hat's axis event on a mapped pad: the directions that changed */
static void port_map_hat(struct port_evdev_pad *pad, int hat, int axis, int value)
{
	unsigned char mask, changed;
	int i;
	pad->hat_axes[hat][axis] = (signed char)(value < 0 ? -1 : value > 0 ? 1 : 0);
	mask = (unsigned char)((pad->hat_axes[hat][1] < 0 ? 1 : 0) | (pad->hat_axes[hat][0] > 0 ? 2 : 0) |
		(pad->hat_axes[hat][1] > 0 ? 4 : 0) | (pad->hat_axes[hat][0] < 0 ? 8 : 0));
	changed = (unsigned char)(mask ^ pad->hat_mask[hat]);
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *bind = &pad->binds[i];
		if (bind->input != PORT_BIND_HAT || bind->code != hat || !(changed & bind->hat_mask))
			continue;
		if (!(mask & bind->hat_mask))
			port_map_reset(pad, bind);
		else if (bind->output == PORT_BIND_AXIS)
			port_map_axis(pad, bind->target, bind->output_maximum);
		else
			port_map_button(pad, bind->target, 1);
	}
	pad->hat_mask[hat] = mask;
}

/* an axis event on a mapped pad: the first binding whose range holds the
   value (scaled from the device's range); the last one's output put back
   at rest when another output takes over */
static void port_map_abs(struct port_evdev_pad *pad, int code, int raw)
{
	const struct port_evdev_bind *match = NULL, *last;
	long long range, scaled;
	int i, value, found = -1;
	if (code < 0 || code >= ABS_CNT)
		return;
	if (code >= ABS_HAT0X && code <= ABS_HAT3Y && !(pad->slides >> (code - ABS_HAT0X) / 2 & 1))
	{
		port_map_hat(pad, (code - ABS_HAT0X) / 2, (code - ABS_HAT0X) % 2, raw);
		return;
	}
	range = (long long)pad->abs_maximum[code] - pad->abs_minimum[code];
	if (range <= 0)
		return;
	scaled = ((long long)raw - pad->abs_minimum[code]) * 65535 / range + PORT_MAP_AXIS_MIN;
	value = (int)(scaled < PORT_MAP_AXIS_MIN ? PORT_MAP_AXIS_MIN : scaled > PORT_MAP_AXIS_MAX ? PORT_MAP_AXIS_MAX : scaled);
	for (i = 0; i < pad->bind_count; i++)
	{
		const struct port_evdev_bind *bind = &pad->binds[i];
		int low = bind->input_minimum < bind->input_maximum ? bind->input_minimum : bind->input_maximum;
		int high = bind->input_minimum < bind->input_maximum ? bind->input_maximum : bind->input_minimum;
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
		if (match->input_minimum != match->output_minimum || match->input_maximum != match->output_maximum)
			value = (int)(match->output_minimum + ((long long)value - match->input_minimum) *
				(match->output_maximum - match->output_minimum) / (match->input_maximum - match->input_minimum));
		port_map_axis(pad, match->target, value);
	}
	else if (match)
	{
		int threshold = match->input_minimum + (match->input_maximum - match->input_minimum) / 2;
		port_map_button(pad, match->target,
			match->input_maximum < match->input_minimum ? value <= threshold : value >= threshold);
	}
	pad->axis_match[code] = (signed char)found;
}

/* a mapped pad's elements as the game's state (the same places as the
   kernel's layout: leftshoulder white, rightshoulder black) */
static void port_map_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT],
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
	/* rounded: the axis was cut twice on its way here, and cutting once more
	   would give nearly every place of a trigger one step too few */
	analog[PORT_ANALOG_LEFT_TRIGGER] = (unsigned char)(pad->map_axes[PORT_MAP_LEFT_TRIGGER] <= 0 ? 0 :
		(pad->map_axes[PORT_MAP_LEFT_TRIGGER] * 255 + PORT_MAP_AXIS_MAX / 2) / PORT_MAP_AXIS_MAX);
	analog[PORT_ANALOG_RIGHT_TRIGGER] = (unsigned char)(pad->map_axes[PORT_MAP_RIGHT_TRIGGER] <= 0 ? 0 :
		(pad->map_axes[PORT_MAP_RIGHT_TRIGGER] * 255 + PORT_MAP_AXIS_MAX / 2) / PORT_MAP_AXIS_MAX);
	/* the library's y is positive down, as the kernel's; the game's up. A
	   stick at rest stays at rest: its elements may be buttons */
	sticks[0] = pad->map_axes[PORT_MAP_LEFT_X];
	sticks[1] = (short)(pad->map_axes[PORT_MAP_LEFT_Y] ? -1 - pad->map_axes[PORT_MAP_LEFT_Y] : 0);
	sticks[2] = pad->map_axes[PORT_MAP_RIGHT_X];
	sticks[3] = (short)(pad->map_axes[PORT_MAP_RIGHT_Y] ? -1 - pad->map_axes[PORT_MAP_RIGHT_Y] : 0);
}

/* the pad's state in the game's terms */
static void port_evdev_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4])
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

static void port_evdev_publish(const struct port_evdev_pad *pad)
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	port_evdev_state(pad, &buttons, analog, sticks);
	port_gamepad_set_state_at(pad->port, pad->when, buttons, analog, sticks[0], sticks[1], sticks[2], sticks[3]);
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

/* whether the device has not told of its sticks yet. Until it does the kernel
   says 0 for each axis. That is the middle for some, and for others the far
   left and up: a pad that is plugged in and that nobody has touched would walk
   and scroll the menus by itself. So: they all read 0, and for one of them that
   is no middle */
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

/* Some pads of the kernel's layout have their right stick on ABS_Z and
   ABS_RZ and their triggers on ABS_RX and ABS_RY. Let go, a stick is in the
   middle and a trigger at its lowest, so the pad itself says which is which.
   (Where the lowest of ABS_RX is below 0 a driver has named it for a stick.)
   1 when it has just been found to be such a pad */
static int port_evdev_rest(struct port_evdev_pad *pad)
{
	static const int codes[4] = {ABS_RX, ABS_RY, ABS_Z, ABS_RZ};
	static const int places[4] = {PORT_AXIS_RIGHT_X, PORT_AXIS_RIGHT_Y, PORT_AXIS_LEFT_TRIGGER, PORT_AXIS_RIGHT_TRIGGER};
	int i, low = 0, middle = 0;
	if (pad->settled)
		return 0;
	for (i = 0; i < 4; i++)
	{
		struct input_absinfo info;
		long long range, eighths;
		if (pad->binds || !pad->described || pad->z_is_stick || !port_bit(pad->axes, codes[i]) ||
			ioctl(pad->fd, EVIOCGABS(codes[i]), &info) < 0 || info.minimum < 0 || info.maximum <= info.minimum)
		{
			pad->settled = 1;
			return 0;
		}
		range = (long long)info.maximum - info.minimum;
		eighths = 8 * ((long long)info.value - info.minimum);
		low |= (eighths < range) << i;
		middle |= (eighths > 3 * range && eighths < 5 * range) << i;
	}
	pad->turned = low == 3 && middle == 12;
	pad->settled = pad->turned || (low == 12 && middle == 3);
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

/* reads the device's axes as they are; those of a device that has not told
   of them yet stay at rest */
static void port_evdev_sync_axes(struct port_evdev_pad *pad)
{
	static const int axes[] = {ABS_X, ABS_Y, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, ABS_BRAKE, ABS_GAS, ABS_HAT2X, ABS_HAT2Y, ABS_HAT0X,
		ABS_HAT0Y};
	struct input_absinfo info;
	size_t i;
	int j;
	pad->silent = pad->silent && port_evdev_is_silent(pad);
	if (!pad->silent)
		port_evdev_rest(pad);
	for (j = 0; pad->binds && j < pad->bind_count; j++)
	{
		const int code = pad->binds[j].code;
		int hat;
		/* (a stream that is not a device answers none of the calls, and
		   keeps what it has) */
		if (pad->binds[j].input == PORT_BIND_AXIS && !pad->silent && ioctl(pad->fd, EVIOCGABS(code), &info) >= 0)
			port_map_abs(pad, code, info.value);
		for (hat = 0; hat < 2 && pad->binds[j].input == PORT_BIND_HAT; hat++)
			if (ioctl(pad->fd, EVIOCGABS(ABS_HAT0X + 2 * code + hat), &info) >= 0)
				port_map_hat(pad, code, hat, info.value);
	}
	for (i = 0; !pad->binds && pad->described && i < sizeof(axes) / sizeof(axes[0]); i++)
		/* the kernel answers for an axis the device has not, too, with
		   zeros: a trigger held on ABS_Z would then be let go by ABS_BRAKE */
		if (port_bit(pad->axes, axes[i]) && !(pad->silent && axes[i] < ABS_HAT0X) && ioctl(pad->fd, EVIOCGABS(axes[i]), &info) >= 0)
			port_evdev_abs(pad, axes[i], info.value);
}

/* reads the device's current keys and axes (after it is opened, and after
   the kernel dropped events); a stream that is not a device keeps what it
   has */
static void port_evdev_sync(struct port_evdev_pad *pad)
{
	unsigned char keys[KEY_MAX / 8 + 1];
	static const int codes[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_C, BTN_Z, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2,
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

/* ---- a pad that is there twice ---- */

/* what is down, a bit each: the digital buttons, the analog ones past a
   quarter, and the sticks past half way to each side */
#define PORT_EVDEV_BUTTONS 0x00ffffffu
static unsigned port_evdev_down(const struct port_evdev_pad *pad)
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	unsigned down;
	int i;
	port_evdev_state(pad, &buttons, analog, sticks);
	down = buttons;
	for (i = 0; i < 8; i++)
		down |= analog[i] > 0x40 ? 0x10000u << i : 0;
	for (i = 0; i < 4; i++)
		down |= sticks[i] > 0x4000 ? 0x1000000u << i : sticks[i] < -0x4000 ? 0x10000000u << i : 0;
	return down;
}

/* a port for a pad that has none; with the lock. A program's pad takes that
   of a real one which has never said anything there */
static int port_evdev_claim(const struct port_evdev_identity *who);
static void port_evdev_play(struct port_evdev_pad *pad)
{
	int i, silent = -1;
	for (i = 0; i < PORT_EVDEV_MAX && pad->is_virtual; i++)
	{
		const struct port_evdev_pad *other = &port_evdev_pads[i];
		if (other->fd >= 0 && !other->is_virtual && other->port >= 0 && other->port < PORT_EVDEV_PORTS && !port_evdev_last[other->port].spoke &&
			(silent < 0 || other->port < port_evdev_pads[silent].port))
			silent = i;
	}
	if (silent >= 0)
	{
		pad->port = port_evdev_pads[silent].port;
		port_gamepad_disconnect(pad->port);
		port_evdev_pads[silent].port = -1;
		if (port_gamepad_claim_port(pad->port) != pad->port)
			pad->port = -1;
		else
		{
			port_evdev_last[pad->port].known = pad->described;
			port_evdev_last[pad->port].who = pad->who;
		}
	}
	if (pad->port < 0)
		pad->port = port_evdev_claim(pad->described ? &pad->who : NULL);
	if (pad->port < 0)
	{
		pad->port = -1;
		return;
	}
	port_gamepad_device(pad->port);
	port_evdev_publish(pad);
	fprintf(stderr, "port runtime: gamepads: the gamepad %04x:%04x plays in port %d now%s\n", pad->who.id.vendor, pad->who.id.product,
		pad->port + 1, silent >= 0 ? ", in the place of one that has said nothing" : "");
}

/* whether a program's press at WHEN is a real pad's at THEIRS too */
static int port_evdev_shared(uint64_t when, uint64_t theirs)
{
	return theirs && theirs <= when + PORT_EVDEV_COPY_BEFORE && theirs + PORT_EVDEV_COPY_AFTER >= when;
}

/* a press of a program's pad that the real PAD had too, so long before it;
   with the lock */
static void port_evdev_share(struct port_evdev_pad *copy, struct port_evdev_pad *pad, long long after)
{
	const int port = copy->port;
	copy->pressed = 0;
	if (port < 0)
		return;
	if (!copy->shares || after < copy->least)
		copy->least = after;
	if (!copy->shares || after > copy->most)
		copy->most = after;
	copy->shares++;
	if (copy->most - copy->least > PORT_EVDEV_COPY_SPREAD)
	{
		copy->shares = 1;
		copy->least = copy->most = after;
	}
	if (copy->shares < PORT_EVDEV_COPY_SHARES)
		return;
	copy->shares = 0;
	copy->port = -1;
	port_gamepad_disconnect(port);
	port_gamepad_disconnect(pad->port);
	pad->port = port_gamepad_claim_port(port);
	if (pad->port >= 0 && pad->port < PORT_EVDEV_PORTS)
	{
		port_evdev_last[port].known = pad->described;
		port_evdev_last[port].who = pad->who;
		port_evdev_last[port].spoke = 1;
		port_gamepad_device(port);
		port_evdev_publish(pad);
	}
	fprintf(stderr, "port runtime: gamepads: the gamepad %04x:%04x, which a program shows, is the gamepad %04x:%04x; that one plays "
		"in port %d now\n", copy->who.id.vendor, copy->who.id.product, pad->who.id.vendor, pad->who.id.product, port + 1);
}

/* looks at what a report has pressed; with the lock */
static void port_evdev_look(struct port_evdev_pad *pad)
{
	const unsigned down = port_evdev_down(pad), fresh = down & ~pad->down;
	uint64_t when = pad->when;
	struct port_evdev_pad *other;
	int i;
	pad->down = down;
	if (!fresh || pad->apart)
		return;
	if (!when)
		when = port_monotonic_ns();
	if (!pad->is_virtual)
	{
		pad->stirred[pad->stirs++ % PORT_EVDEV_STIRS] = when;
		for (other = port_evdev_pads; other < port_evdev_pads + PORT_EVDEV_MAX; other++)
			if (other->fd >= 0 && other->pressed && port_evdev_shared(other->pressed, when))
				port_evdev_share(other, pad, (long long)(other->pressed - when));
		if (pad->port < 0)
			port_evdev_play(pad);
		return;
	}
	if (!(fresh & PORT_EVDEV_BUTTONS))
		return;
	pad->used = 1;
	for (other = port_evdev_pads; other < port_evdev_pads + PORT_EVDEV_MAX; other++)
	{
		for (i = 0; other->fd >= 0 && !other->is_virtual && i < PORT_EVDEV_STIRS; i++)
		{
			if (port_evdev_shared(when, other->stirred[i]))
			{
				port_evdev_share(pad, other, (long long)(when - other->stirred[i]));
				return;
			}
		}
	}
	if (!pad->pressed)
		pad->pressed = when;
}

/* the presses of programs' pads that no real pad has shared in time; whether
   one is still looked at; with the lock */
static int port_evdev_settle(void)
{
	uint64_t now = port_monotonic_ns();
	int i, real = 0, looked_at = 0;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		real |= port_evdev_pads[i].fd >= 0 && !port_evdev_pads[i].is_virtual;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[i];
		if (pad->fd < 0 || !pad->pressed)
			continue;
		if (now < pad->pressed + PORT_EVDEV_COPY_AFTER)
		{
			looked_at = 1;
			continue;
		}
		pad->pressed = 0;
		pad->shares = 0;
		pad->apart = real; /* (with none there it may be the copy of one that sleeps) */
		if (pad->port < 0)
			port_evdev_play(pad);
	}
	return looked_at;
}

/* one event; a report hands the state built so far to the game */
static void port_evdev_event(struct port_evdev_pad *pad, const struct input_event *event)
{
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
				port_evdev_sync(pad);
			}
			else if (pad->silent ? !port_evdev_is_silent(pad) : port_evdev_rest(pad))
				port_evdev_sync_axes(pad); /* (no event tells of an axis whose number is the one the kernel gave before) */
			port_evdev_look(pad);
			port_evdev_publish(pad);
		}
		return;
	}
	if (pad->dropping)
		return;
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
}

/* ---- devices ---- */

static void port_evdev_wake_thread(void)
{
	char byte = 1;
	if (port_evdev_wake[1] >= 0)
		(void)!write(port_evdev_wake[1], &byte, 1);
}

static void *port_evdev_thread(void *unused);
static void PORT_HOST_CALL port_evdev_send_rumble(void);
static void PORT_HOST_CALL port_evdev_before_read(int port);

static void port_evdev_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int i;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		port_evdev_pads[i].fd = -1;
	port_evdev_load_maps();
	if (pipe2(port_evdev_wake, O_CLOEXEC | O_NONBLOCK) != 0)
		return;
	if (pthread_attr_init(&attributes) != 0)
		goto failed;
	if (pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
		pthread_create(&thread, &attributes, port_evdev_thread, NULL) == 0)
	{
		port_evdev_running = 1;
		/* the stop of every motor (port_gamepad_stop_rumble) sends through
		   the backend, and the game's reads take what has come */
		port_gamepad_backend_calls(port_evdev_before_read, port_evdev_send_rumble);
	}
	pthread_attr_destroy(&attributes);
	if (port_evdev_running)
		return;
failed:
	close(port_evdev_wake[0]);
	close(port_evdev_wake[1]);
	port_evdev_wake[0] = port_evdev_wake[1] = -1;
}

/* whether a stream takes rumble: open for writing (the start and stop of
   an effect are events written to the device) and a device that reports
   FF_RUMBLE */
static int port_evdev_takes_rumble(int fd)
{
	unsigned char effects[FF_MAX / 8 + 1];
	int flags = fcntl(fd, F_GETFL);
	if (flags < 0 || (flags & O_ACCMODE) == O_RDONLY)
		return 0;
	memset(effects, 0, sizeof(effects));
	if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(effects)), effects) < 0)
		return 0;
	return (effects[FF_RUMBLE / 8] >> (FF_RUMBLE % 8)) & 1;
}

void port_evdev_start(void)
{
	pthread_once(&port_evdev_once, port_evdev_start_once);
}

/* a port for a gamepad: the one it last had when that is free, else the
   lowest free one (-1 when none is); called with the lock. A pad with a
   number that is in another socket now is looked for by the number alone,
   after the ports whose last pad was in this one */
static int port_evdev_claim(const struct port_evdev_identity *who)
{
	int port, moved, claimed = -1;
	for (moved = 0; who && moved < (who->number[0] ? 2 : 1) && claimed < 0; moved++)
		for (port = 0; port < PORT_EVDEV_PORTS && claimed < 0; port++)
			if (port_evdev_last[port].known && memcmp(&port_evdev_last[port].who, who,
				moved ? offsetof(struct port_evdev_identity, where) : sizeof(*who)) == 0)
				claimed = port_gamepad_claim_port(port);
	if (claimed < 0)
		claimed = port_gamepad_claim();
	if (claimed >= 0 && claimed < PORT_EVDEV_PORTS)
	{
		port_evdev_last[claimed].known = who != NULL;
		if (who)
			port_evdev_last[claimed].who = *who;
	}
	return claimed;
}

/* Prefer a physical device over an unused virtual one. A virtual device
   found second waits until its events distinguish it from a copy. */
static int port_evdev_choose_port(int is_virtual, const struct port_evdev_identity *who)
{
	int i, waits = 0;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *other = &port_evdev_pads[i];
		if (other->fd < 0 || other->port < 0 || other->is_virtual == is_virtual)
			continue;
		if (is_virtual)
			waits = 1;
		else if (!other->used)
		{
			port_gamepad_disconnect(other->port);
			other->port = -1;
		}
	}
	return waits ? PORT_EVDEV_WAITS : port_evdev_claim(who);
}

static void port_evdev_init_axes(struct port_evdev_pad *pad, int fd,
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
		pad->z_is_stick = port_bit(axes, ABS_Z) && port_bit(axes, ABS_RZ) && !port_bit(axes, ABS_RX) && !port_bit(axes, ABS_RY) &&
			((port_bit(axes, ABS_BRAKE) && port_bit(axes, ABS_GAS)) || (port_bit(keys, BTN_TL2) && port_bit(keys, BTN_TR2)));
		pad->slides = description->slides;
		pad->clicks = port_bit(keys, BTN_DPAD_UP);
	}
	pad->swap_xy = description && (description->who.id.vendor == 0x054c || description->who.id.vendor == 0x057e);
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

static void port_evdev_init_map(struct port_evdev_pad *pad, int fd, const unsigned char *axes,
	struct port_evdev_bind *binds, int bind_count)
{
	int i;
	pad->binds = binds;
	pad->bind_count = bind_count;
	for (i = 0; i < ABS_CNT; i++)
	{
		struct input_absinfo info;
		pad->abs_minimum[i] = PORT_MAP_AXIS_MIN;
		pad->abs_maximum[i] = PORT_MAP_AXIS_MAX;
		if (port_bit(axes, i) && ioctl(fd, EVIOCGABS(i), &info) >= 0 && info.maximum > info.minimum)
		{
			pad->abs_minimum[i] = info.minimum;
			pad->abs_maximum[i] = info.maximum;
		}
	}
	memset(pad->axis_match, -1, sizeof(pad->axis_match));
}

/* Attach the stream and return its port, PORT_EVDEV_WAITS for a possible
   duplicate, or -1 if the caller still owns the descriptor. */
static int port_evdev_add(int fd, dev_t device, int is_virtual)
{
	struct port_evdev_pad *pad = NULL;
	const char *swap = port_setting("HALO2_PORT_GAMEPAD_SWAP_XY");
	struct port_evdev_description description;
	struct port_evdev_bind *binds = NULL;
	const char *map = NULL;
	int own = 0;
	int i, port, described, flags, waits, bind_count = 0;
	port_evdev_start();
	if (!port_evdev_running || fd < 0)
		return -1;
	/* a line for the device: its elements bound to the device's
	   codes */
	described = port_evdev_describe(fd, &description);
	is_virtual |= described && description.ids == PORT_EVDEV_STEAM_PAD;
	if (described && (map = port_evdev_find_map(&description)) == NULL)
		own = (map = port_evdev_own_map(&description)) != NULL;
	if (map)
	{
		binds = calloc(PORT_MAP_BINDS_MAX, sizeof(*binds));
		if (!binds)
			map = NULL;
		else
			bind_count = port_map_binds(map, &description, binds, PORT_MAP_BINDS_MAX);
	}
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		if (port_evdev_pads[i].fd < 0)
		{
			pad = &port_evdev_pads[i];
			break;
		}
	}
	/* A blocking read would hold the device lock. Check before
	   announcing a connection or taking ownership of the stream. */
	flags = pad && port_evdev_wake[1] >= 0 ? fcntl(fd, F_GETFL) : -1;
	port = -1;
	if (flags >= 0 && (flags & O_ACCMODE) != O_WRONLY &&
		((flags & O_NONBLOCK) || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0))
	{
		port = port_evdev_choose_port(is_virtual, described ? &description.who : NULL);
		if (port == -1 && !(flags & O_NONBLOCK))
			fcntl(fd, F_SETFL, flags);
	}
	if (port == -1)
	{
		pthread_mutex_unlock(&port_evdev_lock);
		free(binds);
		return -1;
	}
	waits = port == PORT_EVDEV_WAITS;
	memset(pad, 0, sizeof(*pad));
	pad->port = waits ? -1 : port;
	port_gamepad_device(port);
	pad->device = device;
	pad->described = described;
	pad->is_virtual = is_virtual;
	port_evdev_init_axes(pad, fd, described ? &description : NULL, swap);
	pad->swap_mapped = own && swap && swap[0] == '1';
	if (map)
		port_evdev_init_map(pad, fd, description.axes, binds, bind_count);
	pad->rumble = port_evdev_takes_rumble(fd);
	pad->effect = -1;
	pad->silent = described; /* (until it is found to have told of them) */
	pad->fd = fd;
	port_evdev_sync(pad);
	pad->down = port_evdev_down(pad);
	port_evdev_publish(pad);
	port_evdev_wake_thread();
	pthread_mutex_unlock(&port_evdev_lock);
	if (waits)
		fprintf(stderr, "port runtime: gamepads: a program shows one more gamepad (%04x:%04x) beside yours. It may be the same one "
			"twice, as Steam can show it. If it is another, press a button on it, and it plays.\n", pad->who.id.vendor, pad->who.id.product);
	if (map && !waits)
	{
		const char *name = map + 33, *name_end = strchr(name, ',');
		fprintf(stderr, "port runtime: gamepads: the gamepad in port %d follows the map for \"%.*s\" (%d elements)\n",
			port + 1, (int)(name_end ? (size_t)(name_end - name) : strlen(name)), name, bind_count);
	}
	return port;
}

int PORT_HOST_CALL port_evdev_attach(int fd)
{
	struct stat status;
	dev_t device = 0;
	if (fstat(fd, &status) == 0 && S_ISCHR(status.st_mode))
		device = status.st_rdev;
	return port_evdev_add(fd, device, 0);
}

/* takes a gamepad out (its stream ended or failed); called with the lock */
static void port_evdev_remove(struct port_evdev_pad *pad)
{
	port_gamepad_disconnect(pad->port);
	close(pad->fd);
	pad->fd = -1;
	free(pad->binds);
	pad->binds = NULL;
}

/* whether a device needs no look: it is plugged in, or known to be no
   gamepad */
static int port_evdev_known(const struct stat *status)
{
	int i, plugged = 0;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0 && port_evdev_pads[i].device == status->st_rdev)
			plugged = 1;
	pthread_mutex_unlock(&port_evdev_lock);
	if (plugged)
		return 1;
	for (i = 0; i < port_evdev_rejected_count; i++)
	{
		if (port_evdev_rejected[i].device == status->st_rdev && port_evdev_rejected[i].node == status->st_ino)
		{
			port_evdev_rejected[i].met = 1;
			return 1;
		}
	}
	return 0;
}

/* a device found not to be a gamepad (with no memory for it, it is looked
   at again at the next search) */
static void port_evdev_reject(const struct stat *status)
{
	if (port_evdev_rejected_count == port_evdev_rejected_capacity)
	{
		int capacity = port_evdev_rejected_capacity ? port_evdev_rejected_capacity * 2 : 32;
		struct port_evdev_reject *grown = realloc(port_evdev_rejected, (size_t)capacity * sizeof(*grown));
		if (!grown)
			return;
		port_evdev_rejected = grown;
		port_evdev_rejected_capacity = capacity;
	}
	port_evdev_rejected[port_evdev_rejected_count].device = status->st_rdev;
	port_evdev_rejected[port_evdev_rejected_count].node = status->st_ino;
	port_evdev_rejected[port_evdev_rejected_count].met = 1;
	port_evdev_rejected_count++;
}

/* gamepads and joysticks that number their buttons in a way of their own and
   have no line, so that nobody can say which is which: those the search met,
   each model once. The backend's thread alone uses the list */
static struct { unsigned int ids; int told; } port_evdev_unknown[8];
static int port_evdev_unknown_count;

static void port_evdev_note_unknown(const struct port_evdev_description *description)
{
	int code, i;
	if (!description->by_ids || !port_bit(description->axes, ABS_X) || !port_bit(description->axes, ABS_Y))
		return;
	for (code = BTN_JOYSTICK; code < BTN_DIGI && !port_bit(description->keys, code); code++)
		;
	for (i = 0; i < port_evdev_unknown_count && port_evdev_unknown[i].ids != description->ids; i++)
		;
	if (code < BTN_DIGI && i == port_evdev_unknown_count && i < (int)(sizeof(port_evdev_unknown) / sizeof(port_evdev_unknown[0])))
		port_evdev_unknown[port_evdev_unknown_count++].ids = description->ids;
}

/* says once of each why the game does not have it, after a whole search and
   while no gamepad plays: a wheel may always be there */
static void port_evdev_tell_unknown(void)
{
	int i, playing = 0;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		playing |= port_evdev_pads[i].fd >= 0;
	pthread_mutex_unlock(&port_evdev_lock);
	for (i = 0; i < port_evdev_unknown_count && !playing; i++)
	{
		const unsigned int ids = port_evdev_unknown[i].ids;
		if (port_evdev_unknown[i].told)
			continue;
		port_evdev_unknown[i].told = 1;
		fprintf(stderr, "port runtime: gamepads: a gamepad or joystick is plugged in (%04x:%04x) that numbers its buttons in a way of "
			"its own, so the game cannot use it as it is. The keyboard and the mouse play, and so does an Xbox pad; or give the "
			"game a line for it in HALO2_PORT_GAMEPAD_MAP, the one with " PORT_MAP_DIGITS " in its first word.\n",
			ids >> 16, ids & 0xffff, PORT_MAP_DIGITS_OF(ids >> 16, ids & 0xffff));
	}
}

/* whether an open event device is a gamepad: it reports BTN_A and a stick or
   a direction pad, or has a map's line, and the library's device
   lists do not leave it out */
static int port_evdev_is_gamepad(int fd)
{
	struct port_evdev_description description;
	if (!port_evdev_describe(fd, &description) || port_evdev_ignored_device(&description))
		return 0;
	if (port_evdev_find_map(&description) != NULL || (port_bit(description.keys, BTN_A) && (port_bit(description.axes, ABS_X) ||
		port_bit(description.axes, ABS_RX) || port_bit(description.axes, ABS_HAT0X) || port_bit(description.keys, BTN_DPAD_UP))))
		return 1;
	port_evdev_note_unknown(&description);
	return 0;
}

static int port_evdev_entry(const struct dirent *entry)
{
	return strncmp(entry->d_name, "event", 5) == 0;
}

/* ---- a gamepad that the user may not read ---- */

/* The kernel tells everyone which keys and axes a device has, also of one that
   only some may open: a line of numbers of this program's long, the lowest
   codes last. It lies beside the devices' folder as the system has them
   (/dev/input and /sys/class/input). WHAT: "key" or "abs" */
static int port_evdev_told_bit(const char *folder, const char *entry, const char *what, int bit)
{
	const int bits = 8 * (int)sizeof(long);
	char path[1024], text[1024], *end;
	FILE *file;
	int word;
	if (snprintf(path, sizeof(path), "%s/../../sys/class/input/%s/device/capabilities/%s", folder, entry, what) >= (int)sizeof(path))
		return 0;
	file = fopen(path, "re");
	if (!file)
		return 0;
	end = fgets(text, sizeof(text), file) ? text + strcspn(text, "\n") : text;
	fclose(file);
	*end = 0;
	for (word = bit / bits; word > 0; word--)
	{
		char *space = strrchr(text, ' ');
		if (!space)
			return 0;
		*space = 0;
	}
	end = strrchr(text, ' ');
	return strtoul(end ? end + 1 : text, NULL, 16) >> bit % bits & 1;
}

/* (by the rule of port_evdev_is_gamepad) */
static int port_evdev_closed_gamepad(const char *folder, const char *entry)
{
	return port_evdev_told_bit(folder, entry, "key", BTN_A) && (port_evdev_told_bit(folder, entry, "abs", ABS_X) ||
		port_evdev_told_bit(folder, entry, "abs", ABS_RX) || port_evdev_told_bit(folder, entry, "abs", ABS_HAT0X) ||
		port_evdev_told_bit(folder, entry, "key", BTN_DPAD_UP));
}

/* says once of a gamepad that cannot be opened why the game does not have
   it. A desktop gives its user the right to a new pad a moment after the pad
   is there, so nothing is said for the first seconds. Only the thread
   that searches comes here. */
#define PORT_EVDEV_CLOSED_MS 3000
static void port_evdev_tell_closed(const char *folder, const char *entry, const struct stat *status)
{
	static struct
	{
		dev_t device;
		long long since; /* -1: told, or no gamepad */
	} closed[32];
	static int count;
	const long long now = port_monotonic_ms();
	int i;
	for (i = 0; i < count && closed[i].device != status->st_rdev; i++)
		;
	if (i == (int)(sizeof(closed) / sizeof(closed[0])))
		return;
	if (i == count)
	{
		closed[count].device = status->st_rdev;
		closed[count++].since = port_evdev_closed_gamepad(folder, entry) ? now : -1;
	}
	if (closed[i].since < 0 || now - closed[i].since < PORT_EVDEV_CLOSED_MS)
		return;
	closed[i].since = -1;
	fprintf(stderr, "port runtime: gamepads: a gamepad is plugged in (%s) that your account may not read, so the game cannot use it. "
		"The package with the rules for gamepads mends that (steam-devices on most systems); plug the gamepad in again after it.\n", entry);
}

/* whether a program made an event device: the kernel's list of them has
   those in a folder of their own. (A pad without a cable is in another one,
   also where the system's Bluetooth service hands on what it sends.) */
static int port_evdev_is_virtual(const char *folder, const char *entry)
{
	char path[1024], target[1024];
	ssize_t length;
	if (snprintf(path, sizeof(path), "%s/../../sys/class/input/%s", folder, entry) >= (int)sizeof(path))
		return 0;
	length = readlink(path, target, sizeof(target) - 1);
	target[length > 0 ? length : 0] = 0;
	return strstr(target, "/devices/virtual/input/") != NULL;
}

/* looks for gamepads not yet attached, the programs' own last, and by their
   numbers (event2 before event10): the folder itself lists the newest
   first, which would give the first port to the pad plugged in last */
static void port_evdev_search(void)
{
	const char *folder = port_setting("HALO2_PORT_INPUT_DIR");
	const char *enabled = port_setting("HALO2_PORT_GAMEPADS");
	struct dirent **entries;
	int count, i, is_virtual, kept = 0;
	if (enabled && enabled[0] == '0')
		return;
	if (!folder || !*folder)
		folder = "/dev/input";
	count = scandir(folder, &entries, port_evdev_entry, versionsort);
	if (count < 0)
		return;
	for (i = 0; i < port_evdev_rejected_count; i++)
		port_evdev_rejected[i].met = 0;
	for (i = 0; i < 2 * count; i++)
	{
		char path[1024];
		struct stat status;
		char entry[32];
		int fd, length = snprintf(path, sizeof(path), "%s/%s", folder, entries[i % count]->d_name);
		snprintf(entry, sizeof(entry), "%.31s", entries[i % count]->d_name);
		if (i >= count)
			free(entries[i - count]);
		if (length >= (int)sizeof(path))
			continue;
		if (stat(path, &status) != 0 || !S_ISCHR(status.st_mode))
			continue;
		if (port_evdev_known(&status))
			continue;
		is_virtual = port_evdev_is_virtual(folder, entry);
		if (is_virtual != i / count)
			continue;
		/* for writing too where the user may, for rumble; reading is all
		   the rest needs */
		fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
		{
			if (errno == EACCES || errno == EPERM)
				port_evdev_tell_closed(folder, entry, &status);
			continue; /* tried again at the next search */
		}
		if (!port_evdev_is_gamepad(fd))
		{
			close(fd);
			port_evdev_reject(&status);
			continue;
		}
		if (port_evdev_add(fd, status.st_rdev, is_virtual) == -1)
			close(fd);
	}
	free(entries);
	for (i = 0; i < port_evdev_rejected_count; i++)
		if (port_evdev_rejected[i].met)
			port_evdev_rejected[kept++] = port_evdev_rejected[i];
	port_evdev_rejected_count = kept;
	port_evdev_tell_unknown();
}

/* reads what a stream has, at most PORT_EVDEV_READS_PER_WAKE buffers
   at a time: a stream that never runs dry (a pipe whose writer never
   waits) must not keep the lock, which the search, port_evdev_attach and
   the stop of the motors at the program's end all need; the thread's next
   poll comes back to it at once. 0 when it ended or failed. */
#define PORT_EVDEV_READS_PER_WAKE 16
static int port_evdev_read(struct port_evdev_pad *pad)
{
	unsigned char buffer[64 * sizeof(struct input_event)];
	int round;
	for (round = 0; round < PORT_EVDEV_READS_PER_WAKE; round++)
	{
		size_t used = pad->partial_length, offset = 0;
		ssize_t count;
		memcpy(buffer, pad->partial, used);
		count = read(pad->fd, buffer + used, sizeof(buffer) - used);
		if (count < 0)
			return errno == EAGAIN || errno == EINTR;
		if (count == 0)
			return 0;
		used += (size_t)count;
		while (used - offset >= sizeof(struct input_event))
		{
			struct input_event event;
			memcpy(&event, buffer + offset, sizeof(event));
			port_evdev_event(pad, &event);
			offset += sizeof(event);
		}
		pad->partial_length = used - offset;
		memcpy(pad->partial, buffer + offset, pad->partial_length);
	}
	return 1;
}

/* the game's read of a port, just before it: what the pad's stream has now.
   When the backend's thread has the lock it is at the same work, or sends
   the motors their speeds, which may take a while: the game does not wait */
static void PORT_HOST_CALL port_evdev_before_read(int port)
{
	int i;
	if (pthread_mutex_trylock(&port_evdev_lock) != 0)
		return;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[i];
		if (pad->fd >= 0 && pad->port == port)
		{
			if (!port_evdev_read(pad))
				port_evdev_remove(pad);
			break;
		}
	}
	pthread_mutex_unlock(&port_evdev_lock);
}

/* ---- rumble ---- */

/* starts the gamepad's effect at the two speeds, or stops it when both
   are 0; called with the lock. Whether the device took it. */
static int port_evdev_effect(struct port_evdev_pad *pad, unsigned short left, unsigned short right)
{
	struct input_event play;
	if (left || right)
	{
		struct ff_effect effect;
		memset(&effect, 0, sizeof(effect));
		effect.type = FF_RUMBLE;
		effect.id = (short)pad->effect; /* -1: a new effect; else that one changed */
		effect.u.rumble.strong_magnitude = left;
		effect.u.rumble.weak_magnitude = right;
		effect.replay.length = PORT_EVDEV_EFFECT_LENGTH_MS;
		if (ioctl(pad->fd, EVIOCSFF, &effect) < 0)
		{
			/* the kernel no longer has it: a new one */
			if (pad->effect < 0)
				return 0;
			effect.id = -1;
			if (ioctl(pad->fd, EVIOCSFF, &effect) < 0)
				return 0;
		}
		pad->effect = effect.id;
	}
	else if (pad->effect < 0)
		return 1; /* nothing was started */
	memset(&play, 0, sizeof(play));
	play.type = EV_FF;
	play.code = (unsigned short)pad->effect;
	play.value = left || right;
	return write(pad->fd, &play, sizeof(play)) == (ssize_t)sizeof(play);
}

/* sends each gamepad that takes rumble the speeds the game last asked
   for, when they are not the ones last sent (or a speed has been held
   for PORT_EVDEV_RUMBLE_REFRESH_MS); the thread's call each step, and
   input.c's for port_gamepad_stop_rumble */
static void PORT_HOST_CALL port_evdev_send_rumble(void)
{
	long long now = port_monotonic_ms();
	int i;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[i];
		unsigned short left = 0, right = 0;
		if (pad->fd < 0 || !pad->rumble)
			continue;
		port_gamepad_rumble(pad->port, &left, &right);
		if (left == pad->sent_left && right == pad->sent_right &&
			(!(left || right) || now - pad->sent_at < PORT_EVDEV_RUMBLE_REFRESH_MS))
			continue;
		if (port_evdev_effect(pad, left, right))
		{
			pad->sent_left = left;
			pad->sent_right = right;
			pad->sent_at = now;
			pad->refused = 0;
		}
		else if (++pad->refused >= PORT_EVDEV_RUMBLE_REFUSALS)
		{
			pad->rumble = 0;
			fprintf(stderr, "port runtime: gamepads: the gamepad in port %d refused its motor speeds %d times in a row; "
				"no rumble for it from now on\n", pad->port + 1, pad->refused);
		}
	}
	pthread_mutex_unlock(&port_evdev_lock);
}

/* ---- the thread ---- */

/* word of the folder's new entries, and of a change of their rights (the
   desktop gives its user the right to a pad a moment after the entry is
   there): -1 where the kernel gives none, and the search each second is all
   there is */
static int port_evdev_watch(void)
{
	const char *folder = port_setting("HALO2_PORT_INPUT_DIR");
	int watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (watch >= 0 && inotify_add_watch(watch, folder ? folder : "/dev/input", IN_CREATE | IN_MOVED_TO | IN_ATTRIB) < 0)
	{
		close(watch);
		watch = -1;
	}
	return watch;
}

#ifdef PORT_APP
static void port_evdev_close(void)
{
	int i;
	pthread_mutex_lock(&port_evdev_lock);
	close(port_evdev_wake[0]);
	close(port_evdev_wake[1]);
	port_evdev_wake[0] = port_evdev_wake[1] = -1;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0)
			port_evdev_remove(&port_evdev_pads[i]);
	pthread_mutex_unlock(&port_evdev_lock);
}
#endif

static void *port_evdev_thread(void *unused)
{
	long long searched = 0;
	const int watch = port_evdev_watch();
	(void)unused;
	port_host_fault_stack(); /* a stack overflow here is reported too */
	for (;;)
	{
		struct pollfd fds[PORT_EVDEV_MAX + 2];
		int which[PORT_EVDEV_MAX + 2];
		int count = 2, i, rumble = 0, looked_at;
		long long now = port_monotonic_ms();
		if (now - searched >= 1000)
		{
			port_evdev_search();
			searched = now;
		}
		fds[0].fd = port_evdev_wake[0];
		fds[0].events = POLLIN;
		fds[1].fd = watch; /* (poll leaves -1 out) */
		fds[1].events = POLLIN;
		fds[1].revents = 0;
		pthread_mutex_lock(&port_evdev_lock);
		looked_at = port_evdev_settle(); /* after every pad's events */
		for (i = 0; i < PORT_EVDEV_MAX; i++)
		{
			if (port_evdev_pads[i].fd >= 0)
			{
				fds[count].fd = port_evdev_pads[i].fd;
				fds[count].events = POLLIN;
				which[count++] = i;
				rumble |= port_evdev_pads[i].rumble;
			}
		}
		pthread_mutex_unlock(&port_evdev_lock);
		if (rumble)
			port_evdev_send_rumble();
#ifdef PORT_APP
		/* The watch and wake pipe normally live until process exit. */
		if (port_app_finishing())
		{
			if (watch >= 0)
				close(watch);
			port_evdev_close();
			break;
		}
#endif
		if (poll(fds, (nfds_t)count, rumble ? PORT_EVDEV_RUMBLE_TICK_MS : looked_at ? PORT_EVDEV_COPY_TICK_MS : PORT_EVDEV_IDLE_TICK_MS) <= 0)
			continue;
		if (fds[0].revents)
		{
			char drain[64];
			while (read(port_evdev_wake[0], drain, sizeof(drain)) > 0)
				;
		}
		if (fds[1].revents)
		{
			char drain[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
			while (read(watch, drain, sizeof(drain)) > 0)
				;
			searched = now - 1000; /* a search at once */
		}
		pthread_mutex_lock(&port_evdev_lock);
		for (i = 2; i < count; i++)
		{
			struct port_evdev_pad *pad = &port_evdev_pads[which[i]];
			if (!fds[i].revents || pad->fd != fds[i].fd)
				continue;
			if (!port_evdev_read(pad))
				port_evdev_remove(pad);
		}
		pthread_mutex_unlock(&port_evdev_lock);
	}
	return NULL;
}
