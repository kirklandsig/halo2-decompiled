/* port/runtime/test_stand_in_pads.h: simulate Linux gamepads and check what
   the game sees in gamepad_kinds_test.cpp and gamepad_halves_test.cpp.
   Include this after test.h.

   Start with kind, which describes a pad as the kernel would. Each act pairs
   an input event with the control the game should see. plug_in connects a
   pad through a socket that carries input events. lay_down puts a link to
   a pseudoterminal in the folder the backend searches. wrong_acts tries
   each act and counts how many give the wrong game state.

   This header answers the backend's ioctl calls. test.py uses the linker's
   --wrap for HOST_IOCTL, the name the backend's object calls.
   As with the kernel, an axis reads 0 until the device first reports its
   position, whatever its range. */
#ifndef PORT_RUNTIME_TEST_STAND_IN_PADS_H
#define PORT_RUNTIME_TEST_STAND_IN_PADS_H

#include "test_event.h"
#include "host_input.h"

extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl close(int fd);
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl mkdir(const char *path, unsigned int mode);
extern "C" int __cdecl symlink(const char *target, const char *path);
extern "C" long __cdecl readlink(const char *path, char *buffer, unsigned long size);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl socketpair(int domain, int type, int protocol, int fds[2]);
extern "C" int __cdecl unlockpt(int fd);
extern "C" int __cdecl ptsname_r(int fd, char *buffer, unsigned long size);

enum
{
	HOST_AF_UNIX = 1, HOST_SOCK_STREAM = 1,
	HOST_O_RDWR = 02, HOST_O_NOCTTY = 0400,
	HOST_BUS_USB = 3,
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3, EV_FF = 0x15, FF_RUMBLE = 0x50,
	KEY_ENTER = 28, KEY_A = 30, KEY_UP = 103, KEY_DOWN = 108, KEY_BACK = 158, KEY_HOMEPAGE = 172,
	BTN_LEFT = 0x110, BTN_TRIGGER = 0x120, BTN_THUMB, BTN_THUMB2, BTN_BASE6 = 0x12b,
	BTN_A = 0x130, BTN_B, BTN_C, BTN_X, BTN_Y, BTN_Z, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START,
	BTN_MODE, BTN_THUMBL, BTN_THUMBR,
	BTN_TOOL_FINGER = 0x145, BTN_TOUCH = 0x14a, BTN_GEAR_DOWN = 0x150, BTN_GEAR_UP,
	BTN_DPAD_UP = 0x220, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT,
	ABS_X = 0, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_GAS = 9, ABS_BRAKE = 10,
	ABS_HAT0X = 0x10, ABS_HAT0Y, ABS_HAT2X = 0x14, ABS_HAT2Y
};

/* ---- what a pad is ---- */

struct axis
{
	short code;
	long least, most, rest; /* rest: where it is with nobody at it */
	long fuzz, resolution;
};

/* what the player does, and what the game is to have of it alone */
enum
{
	A, B, X, Y, BLACK, WHITE, LEFT_TRIGGER, RIGHT_TRIGGER, UP, DOWN, LEFT, RIGHT, START, BACK, LEFT_THUMB, RIGHT_THUMB,
	STICKS, LEFT_X = STICKS, LEFT_Y, RIGHT_X, RIGHT_Y, NOTHING = 99
};
struct act
{
	short what;       /* one of the above; a stick's all the way to WAY */
	short way;
	short type, code;
	long value;
};

enum { MAX_PAD_KEYS = 24, MAX_PAD_AXES = 9, MAX_ACTS = 32, MAX_STAND_INS = 8, ABS_COUNT = 0x40 };

struct kind
{
	const char *name;
	unsigned short vendor, product, version;
	short keys[MAX_PAD_KEYS]; /* from the first to the last, or one by one, up to 0 */
	bool run;                 /* keys[0] to keys[1], and the rest one by one */
	axis axes[MAX_PAD_AXES];
	act acts[MAX_ACTS];
};

/* one that is plugged in */
struct stand_in
{
	const kind *is;
	int device, other;        /* the backend's end of a socket, and the test's */
	char file[64];            /* or the pty that stands in the searched folder */
	long said[ABS_COUNT];     /* what the kernel has of each axis */
	unsigned short speeds[2]; /* its motors', the strong one's first */
};

static stand_in g_stand_ins[MAX_STAND_INS];
/* whether each of them has a number of its own, as gamepads by radio have */
static bool g_numbered;

static const axis *axis_of(const kind *k, int code)
{
	for (int i = 0; i < MAX_PAD_AXES; i++)
		if (k->axes[i].most > k->axes[i].least && k->axes[i].code == code)
			return &k->axes[i];
	return 0;
}

static stand_in *stand_in_of(int fd)
{
	char path[32], file[64];
	snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
	const long length = readlink(path, file, sizeof(file) - 1);
	file[length > 0 ? length : 0] = 0;
	for (stand_in *pad = g_stand_ins; pad < g_stand_ins + MAX_STAND_INS; pad++)
		if (pad->is && (pad->file[0] ? test_same(pad->file, file) : fd >= 0 && fd == pad->device))
			return pad;
	return 0;
}

/* ---- the kernel's answers ---- */

static void set_bit(unsigned char *bits, unsigned long size, int bit)
{
	if ((unsigned long)bit / 8 < size)
		bits[bit / 8] = (unsigned char)(bits[bit / 8] | 1 << bit % 8);
}

static int answer_keys(const kind *k, unsigned char *bits, unsigned long size)
{
	for (int code = k->keys[0]; k->run && code <= k->keys[1]; code++)
		set_bit(bits, size, code);
	for (int i = k->run ? 2 : 0; i < MAX_PAD_KEYS && k->keys[i]; i++)
		set_bit(bits, size, k->keys[i]);
	return (int)size;
}

static int answer_axes(const kind *k, unsigned char *bits, unsigned long size)
{
	for (int i = 0; i < MAX_PAD_AXES; i++)
		if (k->axes[i].most > k->axes[i].least)
			set_bit(bits, size, k->axes[i].code);
	return (int)size;
}

/* Linux input requests with the direction and buffer size stripped off.
   Each axis has its own request, starting at HOST_IOCTL_GET_ABS. */
enum
{
	HOST_IOCTL_GET_ID = 0x4502, HOST_IOCTL_GET_NAME = 0x4506, HOST_IOCTL_GET_UNIQUE_ID = 0x4508,
	HOST_IOCTL_GET_KEYS_DOWN = 0x4518,
	HOST_IOCTL_GET_BITS = 0x4520,
	HOST_IOCTL_GET_KEY_BITS = HOST_IOCTL_GET_BITS + EV_KEY,
	HOST_IOCTL_GET_ABS_BITS = HOST_IOCTL_GET_BITS + EV_ABS,
	HOST_IOCTL_GET_FF_BITS = HOST_IOCTL_GET_BITS + EV_FF,
	HOST_IOCTL_GET_ABS = 0x4540, HOST_IOCTL_SET_FF = 0x4580
};

/* The six words of Linux's input_absinfo, as in gamepad_map_test.cpp. */
struct host_absinfo
{
	long value, minimum, maximum, fuzz, flat, resolution;
};

/* Give the current position and range of an axis, or zeros for an absent axis. */
static int answer_axis(const stand_in *pad, int code, host_absinfo *info)
{
	const axis *one = axis_of(pad->is, code);
	test_fill(info, 0, sizeof(*info));
	if (one)
	{
		info->value = pad->said[code];
		info->minimum = one->least;
		info->maximum = one->most;
		info->fuzz = one->fuzz;
		info->resolution = one->resolution;
	}
	return 0;
}

#define DEVICE_NAME "A Pad"

static int answer(stand_in *pad, unsigned long number, void *argument, unsigned long size)
{
	unsigned short *words = (unsigned short *)argument;
	if (number >= HOST_IOCTL_GET_ABS && number < HOST_IOCTL_GET_ABS + ABS_COUNT)
		return answer_axis(pad, (int)number - HOST_IOCTL_GET_ABS, (host_absinfo *)argument);
	switch (number)
	{
	case HOST_IOCTL_GET_ID:
		words[0] = HOST_BUS_USB, words[1] = pad->is->vendor, words[2] = pad->is->product, words[3] = pad->is->version;
		return 0;
	case HOST_IOCTL_GET_NAME:
		snprintf((char *)argument, size, DEVICE_NAME);
		return sizeof(DEVICE_NAME);
	case HOST_IOCTL_GET_UNIQUE_ID:
		return g_numbered ? snprintf((char *)argument, size, "pad %d", (int)(pad - g_stand_ins)) + 1 : -1;
	case HOST_IOCTL_SET_FF: /* an effect for its motors, whose speeds are the ninth word and the tenth */
		pad->speeds[0] = words[8], pad->speeds[1] = words[9];
		words[1] = 1; /* the effect's number */
		return 0;
	}
	if (number != HOST_IOCTL_GET_KEYS_DOWN && number != HOST_IOCTL_GET_KEY_BITS &&
		number != HOST_IOCTL_GET_ABS_BITS && number != HOST_IOCTL_GET_FF_BITS)
		return -1;
	/* No keys are down when the backend asks for their current state. */
	unsigned char *bits = (unsigned char *)argument;
	test_fill(bits, 0, size);
	if (number == HOST_IOCTL_GET_KEY_BITS)
		return answer_keys(pad->is, bits, size);
	if (number == HOST_IOCTL_GET_ABS_BITS)
		return answer_axes(pad->is, bits, size);
	if (number == HOST_IOCTL_GET_FF_BITS)
		set_bit(bits, size, FF_RUMBLE);
	return (int)size;
}

#ifdef HOST_IOCTL
#define TEST_PASTE2(a, b) a##b
#define TEST_PASTE(a, b) TEST_PASTE2(a, b)
extern "C" int __cdecl TEST_PASTE(__real_, HOST_IOCTL)(int fd, unsigned long request, void *argument);
extern "C" int __cdecl TEST_PASTE(__wrap_, HOST_IOCTL)(int fd, unsigned long request, void *argument)
{
	stand_in *pad = stand_in_of(fd);
	return pad ? answer(pad, request & 0xffff, argument, (request >> 16) & 0x3fff) : TEST_PASTE(__real_, HOST_IOCTL)(fd, request, argument);
}
#endif

/* ---- what the test does with one ---- */

static void event(stand_in *pad, int type, int code, long value)
{
	host_input_event one;
	test_fill(&one, 0, sizeof(one));
	one.type = (unsigned short)type;
	one.code = (unsigned short)code;
	one.value = value;
	/* (the kernel tells of no axis that has not moved) */
	if (type == EV_ABS && pad->said[code] == value)
		return;
	if (type == EV_ABS)
		pad->said[code] = value;
	write(pad->other, &one, sizeof(one));
}

/* one thing of an act, and the end of the device's report */
static void report(stand_in *pad, int type, int code, long value)
{
	event(pad, type, code, value);
	event(pad, EV_SYN, 0, 0);
}

/* Connect a pad through a socket and return its port number.
   A return of -2 means the backend accepts the stream but has no port
   for it yet. Only -1 leaves the backend's end for the caller to close. */
static int plug_in(stand_in *pad, const kind *k)
{
	int pair[2];
	socketpair(HOST_AF_UNIX, HOST_SOCK_STREAM, 0, pair);
	test_fill(pad, 0, sizeof(*pad));
	pad->is = k;
	pad->device = pair[0];
	pad->other = pair[1];
	return port_evdev_attach(pair[0]);
}

/* Disconnect the pad by closing the test's end of the socket.
   Clear the pad's identity because the backend closes its end and
   another file can then get the same descriptor number. */
static void pull_out(stand_in *pad)
{
	close(pad->other);
	pad->is = 0;
}

/* one of the devices in the folder that is searched, INDEX in its name */
static void lay_down(stand_in *pad, const kind *k, const char *folder, int index)
{
	char path[300];
	test_fill(pad, 0, sizeof(*pad));
	pad->is = k;
	pad->other = open("/dev/ptmx", HOST_O_RDWR | HOST_O_NOCTTY);
	unlockpt(pad->other);
	ptsname_r(pad->other, pad->file, sizeof(pad->file));
	snprintf(path, sizeof(path), "%s/event%d", folder, index);
	symlink(pad->file, path);
}

/* ---- what the game has ---- */

static XINPUT_STATE g_state;

/* whether the game's state is one act's, and nothing else. ONE NULL: all at
   rest */
static bool is_act(const act *one)
{
	const int what = one && one->what != NOTHING ? one->what : -1;
	const short *stick = &g_state.Gamepad.sThumbLX;
	bool right = g_state.Gamepad.wButtons == (what >= UP && what < STICKS ? 1 << (what - UP) : 0);
	for (int i = 0; i < 8; i++)
		right = right && g_state.Gamepad.bAnalogButtons[i] == (i == what ? 255 : 0);
	for (int i = 0; i < 4; i++)
		right = right && (what == STICKS + i ? stick[i] == (one->way > 0 ? 32767 : -32768) : stick[i] > -400 && stick[i] < 400);
	return right;
}

static bool has(HANDLE pad, const act *one, long most = 1500)
{
	for (long i = 0; i < most; i++)
	{
		if (SUCCEEDED(XInputGetState(pad, &g_state)) && is_act(one))
			return true;
		Sleep(2);
	}
	return false;
}

/* Checks that the game sees only the expected act over several reads while the backend catches up. */
static bool stays(HANDLE pad, const act *one)
{
	bool right = true;
	for (long i = 0; i < 40 && right; i++)
	{
		right = SUCCEEDED(XInputGetState(pad, &g_state)) && is_act(one);
		Sleep(2);
	}
	return right;
}

/* every act of a kind done on its stand-in, and what the game has of each:
   how many are wrong */
static int wrong_acts(stand_in *pad, HANDLE game, int *count)
{
	int wrong = 0;
	*count = 0;
	for (const act *one = pad->is->acts; one < pad->is->acts + MAX_ACTS && one->type; one++, ++*count)
	{
		const axis *moved = one->type == EV_ABS ? axis_of(pad->is, one->code) : 0;
		report(pad, one->type, one->code, one->value);
		if (!has(game, one, 300) || !stays(game, one))
		{
			const BYTE *analog = g_state.Gamepad.bAnalogButtons;
			const short *stick = &g_state.Gamepad.sThumbLX;
			wrong++;
			printf("NOTE  %s: act %d (event %d, code 0x%x) gives buttons %04x, a %d b %d x %d y %d black %d white %d, triggers %d %d, "
				"sticks %d %d, %d %d\n", pad->is->name, *count, one->type, one->code, g_state.Gamepad.wButtons, analog[0], analog[1], analog[2],
				analog[3], analog[4], analog[5], analog[6], analog[7], stick[0], stick[1], stick[2], stick[3]);
		}
		report(pad, one->type, one->code, moved ? moved->rest : 0);
		has(game, 0, 300);
	}
	printf("NOTE  %s: %d of %d acts right\n", pad->is->name, *count - wrong, *count);
	return wrong;
}

#endif
