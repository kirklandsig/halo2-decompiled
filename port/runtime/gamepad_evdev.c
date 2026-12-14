/* port/runtime/gamepad_evdev.c: the host input backend for gamepads on
   Linux: it finds gamepads among the kernel's event devices, plugs each
   into a free port of the runtime's four (input.c), and turns each device's
   events into the state the game reads with XInputGetState. No window and
   no host package are needed: the kernel's event interface is part of the
   host system.

   The game's side of the mapping comes from the game's code:
   - function_124c00 (unknown_1248b0.cpp) reads analog button j from byte j
     of the state's analog buttons (g_440c38) and digital button j from bit
     1 << j of its buttons (g_440c40);
   - the game numbers its buttons with the analog ones first: the text
     parser's button names (user_interface_text_parser.cpp) run a, b, x, y,
     black, white, left trigger, right trigger, dpad up, down, left, right,
     start, back, left thumb, right thumb; function_6c850 (unknown_06b590.cpp)
     agrees (2 is X, 6 the left trigger, 8 dpad up, 11 dpad right), and so
     does the menu input (unknown_190001.cpp: digital 0 moves up, 1 down,
     2 left, 3 right; digital 4 is event 12, start);
   - a stick's y is positive up (unknown_190001.cpp treats dpad up and a
     stick pushed to +y alike).

   The host's side is the kernel's gamepad layout, as the common pad
   drivers report it: the face buttons BTN_A, BTN_B, BTN_X, BTN_Y; the
   bumpers BTN_TL and BTN_TR; the triggers ABS_Z and ABS_RZ (or ABS_BRAKE
   and ABS_GAS, or the buttons BTN_TL2 and BTN_TR2); the sticks ABS_X,
   ABS_Y, ABS_RX, ABS_RY (y positive down); the pad as ABS_HAT0X and
   ABS_HAT0Y or the BTN_DPAD_ buttons; BTN_START, BTN_SELECT, BTN_THUMBL and
   BTN_THUMBR. The port's choices: the left bumper is the white button and
   the right bumper the black one (today's pads have bumpers where the
   console's pad had those two); BTN_X and BTN_Y are the game's X and Y,
   as the Xbox pads' driver reports them, and HALO2_PORT_GAMEPAD_SWAP_XY=1
   swaps them for drivers that name the two by position.

   Devices: every event* entry of $HALO2_PORT_INPUT_DIR (default
   /dev/input) that opens for reading and reports BTN_A (BTN_GAMEPAD) is a
   gamepad; the folder is searched again every second for new ones, and a
   device whose stream ends (unplugged) is taken out of its port.
   HALO2_PORT_GAMEPADS=0 turns the search off. The event devices usually
   belong to the group input, or to the seat's user through the desktop's
   access lists; a user who can open none gets no gamepads.

   Rumble. A gamepad whose device reports the kernel's rumble effect
   (FF_RUMBLE among its force-feedback bits) and that opened for writing
   gets the motor speeds the game asks for (XInputSetState, kept by
   input.c): the backend's thread looks at them every 8 ms while such a
   gamepad is plugged in and, when they change, uploads one rumble effect
   per gamepad (EVIOCSFF: the game's left motor, the heavy one, as the
   strong magnitude and its right motor as the weak one, both 0 to 65535
   on each side) and starts it, or stops it when both speeds are 0 (an
   EV_FF event written to the device). An effect lasts at most 65,535 ms
   on the device (its length field's largest value), so a speed held that
   long is sent again every 30 s. When the kernel no longer has the effect
   (a device reset, or a copy of the stream closed), it is uploaded anew.
   A gamepad whose device refuses the speeds three times in a row is left
   without rumble from then on (said once on the standard error), so a
   device that cannot take them is not asked again every step; its buttons
   and sticks go on as before. port_gamepad_stop_rumble (host_input.h)
   sends the stops before it returns.

   The ways out that run no exit-time function need no stop of their
   own on Linux: the kernel owns each effect for the open file that
   uploaded it and erases it when that file is closed (the kernel's
   driver header, linux/input.h, struct ff_device: "when file handle
   owning an effect gets closed the effect is automatically erased"), and
   a process that ends by any way at all, a crash or a signal included,
   has its files closed. Measured with a stand-in device only (the test):
   no gamepad with motors is at hand here.

   Left for later: per-model maps for pads that do not follow the
   kernel's layout. */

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
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "runtime.h"

/* the game's digital button bits and analog button bytes (above) are in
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
};

#define PORT_EVDEV_MAX 8

struct port_evdev_pad
{
	int fd; /* -1: the entry is free */
	int port;
	dev_t device; /* 0 for a stream that is not a device */
	int swap_xy; /* HALO2_PORT_GAMEPAD_SWAP_XY when the pad was attached */
	int minimum[PORT_AXIS_COUNT];
	int maximum[PORT_AXIS_COUNT];
	/* the state being built from the events since the last report */
	unsigned short key_bits;
	unsigned short hat_bits;
	unsigned char analog[PORT_ANALOG_COUNT];
	short sticks[4];
	int dropping; /* after SYN_DROPPED: events are skipped until a report */
	/* a part of an event a pipe gave without the rest */
	unsigned char partial[sizeof(struct input_event)];
	size_t partial_length;
	/* rumble (above): whether the device takes it, the number the kernel
	   gave the gamepad's effect (-1 before the first upload), the sends it
	   refused in a row, the speeds last sent and when */
	int rumble;
	int effect;
	int refused;
	unsigned short sent_left;
	unsigned short sent_right;
	long long sent_at;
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
   the node is made anew for it */
#define PORT_EVDEV_REJECTED_MAX 64
static struct
{
	dev_t device;
	ino_t node;
} port_evdev_rejected[PORT_EVDEV_REJECTED_MAX];
static int port_evdev_rejected_count;

/* ---- the mapping ---- */

/* an axis value as a stick value, -32768 to 32767 (up positive when
   inverted: the kernel's y is positive down, the game's up) */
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
		scaled = scaled == -32768 ? 32767 : -scaled;
	return (short)scaled;
}

/* an axis value as an analog button, 0 to 255 */
static unsigned char port_trigger(const struct port_evdev_pad *pad, int axis, int value)
{
	long long range = (long long)pad->maximum[axis] - pad->minimum[axis];
	long long scaled;
	if (range <= 0)
		return 0;
	scaled = ((long long)value - pad->minimum[axis]) * 255 / range;
	return (unsigned char)(scaled < 0 ? 0 : scaled > 255 ? 255 : scaled);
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
	case BTN_TL2: analog = PORT_ANALOG_LEFT_TRIGGER; break;
	case BTN_TR2: analog = PORT_ANALOG_RIGHT_TRIGGER; break;
	case BTN_DPAD_UP: bit = PORT_PAD_UP; break;
	case BTN_DPAD_DOWN: bit = PORT_PAD_DOWN; break;
	case BTN_DPAD_LEFT: bit = PORT_PAD_LEFT; break;
	case BTN_DPAD_RIGHT: bit = PORT_PAD_RIGHT; break;
	case BTN_START: bit = PORT_PAD_START; break;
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

static void port_evdev_abs(struct port_evdev_pad *pad, int code, int value)
{
	switch (code)
	{
	case ABS_X: pad->sticks[0] = port_stick(pad, PORT_AXIS_LEFT_X, value, 0); break;
	case ABS_Y: pad->sticks[1] = port_stick(pad, PORT_AXIS_LEFT_Y, value, 1); break;
	case ABS_RX: pad->sticks[2] = port_stick(pad, PORT_AXIS_RIGHT_X, value, 0); break;
	case ABS_RY: pad->sticks[3] = port_stick(pad, PORT_AXIS_RIGHT_Y, value, 1); break;
	case ABS_Z: pad->analog[PORT_ANALOG_LEFT_TRIGGER] = port_trigger(pad, PORT_AXIS_LEFT_TRIGGER, value); break;
	case ABS_RZ: pad->analog[PORT_ANALOG_RIGHT_TRIGGER] = port_trigger(pad, PORT_AXIS_RIGHT_TRIGGER, value); break;
	case ABS_BRAKE: pad->analog[PORT_ANALOG_LEFT_TRIGGER] = port_trigger(pad, PORT_AXIS_LEFT_TRIGGER_ALT, value); break;
	case ABS_GAS: pad->analog[PORT_ANALOG_RIGHT_TRIGGER] = port_trigger(pad, PORT_AXIS_RIGHT_TRIGGER_ALT, value); break;
	case ABS_HAT0X:
		pad->hat_bits &= (unsigned short)~(PORT_PAD_LEFT | PORT_PAD_RIGHT);
		pad->hat_bits |= value < 0 ? PORT_PAD_LEFT : value > 0 ? PORT_PAD_RIGHT : 0;
		break;
	case ABS_HAT0Y:
		pad->hat_bits &= (unsigned short)~(PORT_PAD_UP | PORT_PAD_DOWN);
		pad->hat_bits |= value < 0 ? PORT_PAD_UP : value > 0 ? PORT_PAD_DOWN : 0;
		break;
	default:
		break;
	}
}

static void port_evdev_publish(const struct port_evdev_pad *pad)
{
	port_gamepad_set_state(pad->port, (unsigned short)(pad->key_bits | pad->hat_bits), pad->analog,
		pad->sticks[0], pad->sticks[1], pad->sticks[2], pad->sticks[3]);
}

/* reads the device's current keys and axes (after it is opened, and after
   the kernel dropped events); a stream that is not a device keeps what it
   has */
static void port_evdev_sync(struct port_evdev_pad *pad)
{
	unsigned char keys[KEY_MAX / 8 + 1];
	static const int codes[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2,
		BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT, BTN_START, BTN_SELECT, BTN_THUMBL, BTN_THUMBR};
	static const int axes[] = {ABS_X, ABS_Y, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, ABS_BRAKE, ABS_GAS, ABS_HAT0X, ABS_HAT0Y};
	size_t i;
	if (!pad->device)
		return;
	memset(keys, 0, sizeof(keys));
	if (ioctl(pad->fd, EVIOCGKEY(sizeof(keys)), keys) >= 0)
	{
		for (i = 0; i < sizeof(codes) / sizeof(codes[0]); i++)
			port_evdev_key(pad, codes[i], (keys[codes[i] / 8] >> (codes[i] % 8)) & 1);
	}
	for (i = 0; i < sizeof(axes) / sizeof(axes[0]); i++)
	{
		struct input_absinfo info;
		if (ioctl(pad->fd, EVIOCGABS(axes[i]), &info) >= 0)
			port_evdev_abs(pad, axes[i], info.value);
	}
}

/* one event; a report hands the state built so far to the game */
static void port_evdev_event(struct port_evdev_pad *pad, const struct input_event *event)
{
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
			port_evdev_publish(pad);
		}
		return;
	}
	if (pad->dropping)
		return;
	if (event->type == EV_KEY)
		port_evdev_key(pad, event->code, event->value);
	else if (event->type == EV_ABS)
		port_evdev_abs(pad, event->code, event->value);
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

static void port_evdev_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int i;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		port_evdev_pads[i].fd = -1;
	if (pipe2(port_evdev_wake, O_CLOEXEC | O_NONBLOCK) != 0)
		return;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&thread, &attributes, port_evdev_thread, NULL) == 0)
	{
		port_evdev_running = 1;
		/* the stop of every motor (port_gamepad_stop_rumble) sends through
		   the backend; the backend reads its devices as their events come,
		   so it needs no call before a read */
		port_gamepad_backend_calls(NULL, port_evdev_send_rumble);
	}
	pthread_attr_destroy(&attributes);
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

/* attaches a stream; device is its device number (0 for a stream that is
   not a device). The port, or -1. */
static int port_evdev_add(int fd, dev_t device)
{
	struct port_evdev_pad *pad = NULL;
	const char *swap = getenv("HALO2_PORT_GAMEPAD_SWAP_XY");
	int i, port;
	port_evdev_start();
	if (!port_evdev_running || fd < 0)
		return -1;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		if (port_evdev_pads[i].fd < 0)
		{
			pad = &port_evdev_pads[i];
			break;
		}
	}
	port = pad ? port_gamepad_claim() : -1;
	if (port < 0)
	{
		pthread_mutex_unlock(&port_evdev_lock);
		return -1;
	}
	memset(pad, 0, sizeof(*pad));
	pad->port = port;
	pad->device = device;
	pad->swap_xy = swap && swap[0] == '1';
	for (i = 0; i < PORT_AXIS_COUNT; i++)
	{
		struct input_absinfo info;
		pad->minimum[i] = port_axes[i].minimum;
		pad->maximum[i] = port_axes[i].maximum;
		if (device && ioctl(fd, EVIOCGABS(port_axes[i].code), &info) >= 0 && info.maximum > info.minimum)
		{
			pad->minimum[i] = info.minimum;
			pad->maximum[i] = info.maximum;
		}
	}
	pad->rumble = port_evdev_takes_rumble(fd);
	pad->effect = -1;
	/* a centred stick reads 0 before its first event */
	pad->fd = fd;
	port_evdev_sync(pad);
	port_evdev_publish(pad);
	pthread_mutex_unlock(&port_evdev_lock);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	port_evdev_wake_thread();
	return port;
}

int PORT_HOST_CALL port_evdev_attach(int fd)
{
	struct stat status;
	dev_t device = 0;
	if (fstat(fd, &status) == 0 && S_ISCHR(status.st_mode))
		device = status.st_rdev;
	return port_evdev_add(fd, device);
}

/* takes a gamepad out (its stream ended or failed); called with the lock */
static void port_evdev_remove(struct port_evdev_pad *pad)
{
	port_gamepad_disconnect(pad->port);
	close(pad->fd);
	pad->fd = -1;
}

static int port_evdev_known(const struct stat *status)
{
	int i;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
		if (port_evdev_pads[i].fd >= 0 && port_evdev_pads[i].device == status->st_rdev)
			return 1;
	for (i = 0; i < port_evdev_rejected_count; i++)
		if (port_evdev_rejected[i].device == status->st_rdev && port_evdev_rejected[i].node == status->st_ino)
			return 1;
	return 0;
}

/* whether an open event device is a gamepad: it reports BTN_A */
static int port_evdev_is_gamepad(int fd)
{
	unsigned char keys[KEY_MAX / 8 + 1];
	memset(keys, 0, sizeof(keys));
	if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0)
		return 0;
	return (keys[BTN_A / 8] >> (BTN_A % 8)) & 1;
}

/* looks for gamepads not yet attached */
static void port_evdev_search(void)
{
	const char *folder = getenv("HALO2_PORT_INPUT_DIR");
	const char *enabled = getenv("HALO2_PORT_GAMEPADS");
	DIR *directory;
	struct dirent *entry;
	if (enabled && enabled[0] == '0')
		return;
	if (!folder || !*folder)
		folder = "/dev/input";
	directory = opendir(folder);
	if (!directory)
		return;
	while ((entry = readdir(directory)) != NULL)
	{
		char path[1024];
		struct stat status;
		int fd, known;
		if (strncmp(entry->d_name, "event", 5) != 0)
			continue;
		if (snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name) >= (int)sizeof(path))
			continue;
		if (stat(path, &status) != 0 || !S_ISCHR(status.st_mode))
			continue;
		pthread_mutex_lock(&port_evdev_lock);
		known = port_evdev_known(&status);
		pthread_mutex_unlock(&port_evdev_lock);
		if (known)
			continue;
		/* for writing too where the user may, for rumble; reading is all
		   the rest needs */
		fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue; /* no access: tried again at the next search */
		if (!port_evdev_is_gamepad(fd))
		{
			close(fd);
			pthread_mutex_lock(&port_evdev_lock);
			if (port_evdev_rejected_count < PORT_EVDEV_REJECTED_MAX)
			{
				port_evdev_rejected[port_evdev_rejected_count].device = status.st_rdev;
				port_evdev_rejected[port_evdev_rejected_count].node = status.st_ino;
				port_evdev_rejected_count++;
			}
			pthread_mutex_unlock(&port_evdev_lock);
			continue;
		}
		if (port_evdev_add(fd, status.st_rdev) < 0)
			close(fd);
	}
	closedir(directory);
}

/* reads what a stream has; 0 when it ended or failed */
static int port_evdev_read(struct port_evdev_pad *pad)
{
	unsigned char buffer[64 * sizeof(struct input_event)];
	for (;;)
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
}

static long long port_evdev_milliseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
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
			/* the kernel no longer has it (above): a new one */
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
	long long now = port_evdev_milliseconds();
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

static void *port_evdev_thread(void *unused)
{
	long long searched = 0;
	(void)unused;
	for (;;)
	{
		struct pollfd fds[PORT_EVDEV_MAX + 1];
		int which[PORT_EVDEV_MAX + 1];
		int count = 1, i, rumble = 0;
		long long now = port_evdev_milliseconds();
		if (now - searched >= 1000)
		{
			port_evdev_search();
			searched = now;
		}
		fds[0].fd = port_evdev_wake[0];
		fds[0].events = POLLIN;
		pthread_mutex_lock(&port_evdev_lock);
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
		if (poll(fds, (nfds_t)count, rumble ? PORT_EVDEV_RUMBLE_TICK_MS : PORT_EVDEV_IDLE_TICK_MS) <= 0)
			continue;
		if (fds[0].revents)
		{
			char drain[64];
			while (read(port_evdev_wake[0], drain, sizeof(drain)) > 0)
				;
		}
		pthread_mutex_lock(&port_evdev_lock);
		for (i = 1; i < count; i++)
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
