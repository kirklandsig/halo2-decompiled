/* port/runtime/test_stand_in_pads.h: simulate Linux gamepads and check what
   the game sees in gamepad_kinds_test.cpp, gamepad_halves_test.cpp and
   gamepad_ports_test.cpp.
   Include this after test.h.

   Start with kind, which describes a pad as the kernel would. Each act pairs
   an input event with the control the game should see. plug_in connects a
   pad through a socket that carries input events. lay_down puts a link to
   a pseudoterminal in the folder the backend searches. wrong_acts tries
   each act and counts how many give the wrong game state.

   This header answers the backend's ioctl calls. test.py uses the linker's
   --wrap for HOST_IOCTL, the name the backend's object calls.
   An axis starts at 0 whatever its range, unless the test sets its
   initial position. */
#ifndef PORT_RUNTIME_TEST_STAND_IN_PADS_H
#define PORT_RUNTIME_TEST_STAND_IN_PADS_H

#include "test_event.h"
#include "host_input.h"

extern "C" int __cdecl close(int fd);
extern "C" int __cdecl mkdir(const char *path, unsigned int mode);
extern "C" int __cdecl symlink(const char *target, const char *path);
extern "C" int __cdecl unlink(const char *path);
extern "C" long __cdecl readlink(const char *path, char *buffer, unsigned long size);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);

enum
{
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

/* The game's controls. is_act relies on their order: A to RIGHT_TRIGGER are
   the places in bAnalogButtons, UP to RIGHT_THUMB the bits of wButtons from
   the lowest, and LEFT_X to RIGHT_Y the stick axes from sThumbLX on.
   NOTHING is for input that must leave every control at rest. */
enum
{
	A, B, X, Y, BLACK, WHITE, LEFT_TRIGGER, RIGHT_TRIGGER, UP, DOWN, LEFT, RIGHT, START, BACK, LEFT_THUMB, RIGHT_THUMB,
	STICKS, LEFT_X = STICKS, LEFT_Y, RIGHT_X, RIGHT_Y, NOTHING = 99
};
/* One input event and what the game should see of it. */
struct act
{
	short what;       /* the only control that should be active; a stick axis is at its highest number if WAY > 0, else at its lowest */
	short way;
	short type, code;
	long value;
};

enum { MAX_PAD_KEYS = 24, MAX_PAD_AXES = 9, MAX_ACTS = 32, MAX_STAND_INS = 80, ABS_COUNT = 0x40 };

struct kind
{
	const char *name;
	unsigned short vendor, product, version;
	short keys[MAX_PAD_KEYS]; /* from the first to the last, or one by one, up to 0 */
	bool run;                 /* keys[0] to keys[1], and the rest one by one */
	axis axes[MAX_PAD_AXES];
	act acts[MAX_ACTS];
	const char *serial;       /* its own number, or NULL */
	const char *place;        /* the socket it is plugged into, or NULL */
};

/* one that is plugged in */
struct stand_in
{
	const kind *model;
	int device, other;        /* the backend's end of a socket, and the test's */
	char file[64];            /* or the pty that stands in the searched folder */
	long axis_values[ABS_COUNT];
	unsigned short speeds[2]; /* its motors', the strong one's first */
	int asked;                /* how often the backend has asked who it is */
	int turn;                 /* its place in the order in which the backend asked them first */
};

static stand_in g_stand_ins[MAX_STAND_INS];
static int g_turns; /* how many of them the backend has asked */

/* Read a number that the backend's thread changes. On ARM the game build allows any alignment
   (-fmax-type-align=1). On 32-bit ARM __atomic_load_n then calls a library and __sync does not. */
static int number_now(int *number)
{
	return __sync_fetch_and_add(number, 0);
}

/* whether each of them whose kind has no serial gets a number of its own, as gamepads by radio have */
static bool g_numbered;

static const axis *axis_of(const kind *k, int code)
{
	for (int i = 0; i < MAX_PAD_AXES; i++)
		if (k->axes[i].most > k->axes[i].least && k->axes[i].code == code)
			return &k->axes[i];
	return 0;
}

/* The pad behind a descriptor, or 0. A pseudoterminal is found by its path, a socket by the descriptor itself, for which
   it does not matter if readlink fails. */
static stand_in *stand_in_of(int fd)
{
	char path[32], file[64];
	snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
	const long length = readlink(path, file, sizeof(file) - 1);
	file[length > 0 ? length : 0] = 0;
	for (stand_in *pad = g_stand_ins; pad < g_stand_ins + MAX_STAND_INS; pad++)
		if (pad->model && (pad->file[0] ? test_same(pad->file, file) : fd >= 0 && fd == pad->device))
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

/* Give the current position and range of an axis, or zeros for an absent axis. */
static int answer_axis(const stand_in *pad, int code, host_absinfo *info)
{
	const axis *one = axis_of(pad->model, code);
	test_fill(info, 0, sizeof(*info));
	if (one)
	{
		info->value = pad->axis_values[code];
		info->minimum = one->least;
		info->maximum = one->most;
		info->fuzz = one->fuzz;
		info->resolution = one->resolution;
	}
	return 0;
}

/* A device that has no such text gives an error, as the kernel does. */
static int answer_text(const char *text, char *buffer, unsigned long size)
{
	return text ? snprintf(buffer, size, "%s", text) + 1 : -1;
}

#define DEVICE_NAME "A Pad"

static int answer(stand_in *pad, unsigned long number, void *argument, unsigned long size)
{
	if (number >= HOST_IOCTL_GET_ABS && number < HOST_IOCTL_GET_ABS + ABS_COUNT)
		return answer_axis(pad, (int)number - HOST_IOCTL_GET_ABS, (host_absinfo *)argument);
	switch (number)
	{
	case HOST_IOCTL_GET_ID:
	{
		const host_input_id id = {HOST_BUS_USB, pad->model->vendor, pad->model->product, pad->model->version};
		*(host_input_id *)argument = id;
		if (!__sync_fetch_and_add(&pad->asked, 1))
		{
			pad->turn = g_turns + 1;
			__sync_fetch_and_add(&g_turns, 1);
		}
		return 0;
	}
	case HOST_IOCTL_GET_NAME:
		snprintf((char *)argument, size, DEVICE_NAME);
		return sizeof(DEVICE_NAME);
	case HOST_IOCTL_GET_PLACE:
		return answer_text(pad->model->place, (char *)argument, size);
	case HOST_IOCTL_GET_UNIQUE_ID:
		if (pad->model->serial)
			return answer_text(pad->model->serial, (char *)argument, size);
		return g_numbered ? snprintf((char *)argument, size, "pad %d", (int)(pad - g_stand_ins)) + 1 : -1;
	case HOST_IOCTL_SET_FF:
	{
		/* Linux ff_effect, in 16-bit words. The rumble data starts at byte 16. */
		enum { EFFECT_ID = 1, STRONG_MAGNITUDE = 8, WEAK_MAGNITUDE = 9 };
		unsigned short *effect = (unsigned short *)argument;
		pad->speeds[0] = effect[STRONG_MAGNITUDE];
		pad->speeds[1] = effect[WEAK_MAGNITUDE];
		effect[EFFECT_ID] = 1;
		return 0;
	}
	}
	if (number != HOST_IOCTL_GET_KEYS_DOWN && number != HOST_IOCTL_GET_KEY_BITS &&
		number != HOST_IOCTL_GET_ABS_BITS && number != HOST_IOCTL_GET_FF_BITS)
		return -1;
	/* No keys are down when the backend asks for their current state. */
	unsigned char *bits = (unsigned char *)argument;
	test_fill(bits, 0, size);
	if (number == HOST_IOCTL_GET_KEY_BITS)
		return answer_keys(pad->model, bits, size);
	if (number == HOST_IOCTL_GET_ABS_BITS)
		return answer_axes(pad->model, bits, size);
	if (number == HOST_IOCTL_GET_FF_BITS)
		set_bit(bits, size, FF_RUMBLE);
	return (int)size;
}

#ifdef HOST_IOCTL
extern "C" int __cdecl HOST_IOCTL_ANSWER(int fd, unsigned long request, void *argument)
{
	stand_in *pad = stand_in_of(fd);
	return pad ? answer(pad, request & 0xffff, argument, (request >> 16) & 0x3fff) : HOST_IOCTL_REAL(fd, request, argument);
}
#endif

/* ---- what the test does with one ---- */

static void event(stand_in *pad, int type, int code, long value)
{
	/* The kernel reports an axis only when it moves. */
	if (type == EV_ABS)
	{
		if (pad->axis_values[code] == value)
			return;
		pad->axis_values[code] = value;
	}
	send_event(pad->other, (unsigned short)type, (unsigned short)code, value);
}

/* Send one input event and end the report with EV_SYN.
   If an axis stays in place, send only EV_SYN. */
static void report(stand_in *pad, int type, int code, long value)
{
	event(pad, type, code, value);
	event(pad, EV_SYN, 0, 0);
}

/* Disconnect the pad by closing the test's end of the socket.
   Clear its identity so the stand-in won't answer for a file that
   gets the same descriptor later. */
static void pull_out(stand_in *pad)
{
	if (pad->other >= 0)
		close(pad->other);
	pad->other = -1;
	pad->model = 0;
}

/* Connect a pad through a socket and return its port number.
   A return of -2 means the backend accepts the stream but has no port
   for it yet. Only -1 leaves both ends for us to close. */
static int plug_in(stand_in *pad, const kind *k)
{
	test_fill(pad, 0, sizeof(*pad));
	pad->model = k;
	pad->device = open_event_stream(&pad->other);
	const int port = port_evdev_attach(pad->device);
	if (port == -1)
	{
		if (pad->device >= 0)
			close(pad->device);
		pull_out(pad);
	}
	return port;
}

/* Put a link to the pad into the folder the backend searches, or take it out
   again. The link's name is event followed by INDEX. */
static void link_in_folder(const stand_in *pad, const char *folder, int index)
{
	char path[300];
	snprintf(path, sizeof(path), "%s/event%d", folder, index);
	symlink(pad->file, path);
}

static void unlink_from_folder(const char *folder, int index)
{
	char path[300];
	snprintf(path, sizeof(path), "%s/event%d", folder, index);
	unlink(path);
}

/* Open a pseudoterminal that stands for the pad. The caller links it into the folder later. */
static void open_terminal(stand_in *pad, const kind *k)
{
	test_fill(pad, 0, sizeof(*pad));
	pad->model = k;
	pad->other = open_test_terminal(pad->file, sizeof(pad->file));
}

static void lay_down(stand_in *pad, const kind *k, const char *folder, int index)
{
	open_terminal(pad, k);
	link_in_folder(pad, folder, index);
}

/* ---- the game's ports ---- */

#define WAITS (-2) /* port_evdev_attach: taken, with no port yet */

/* Returns the mask of occupied ports after up to LONGEST / 2 polls, with
   at least one poll, stopping when it matches WANTED. Each poll waits two
   milliseconds. Each occupied port sets one bit, so ~0u makes it use all the polls. */
static DWORD ports(DWORD wanted, long longest = 3000)
{
	static DWORD there;
	for (long i = 0; i == 0 || (i < longest / 2 && there != wanted); i++)
	{
		DWORD in = 0, out = 0;
		Sleep(2);
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
		there = (there & ~out) | in;
	}
	return there;
}

/* Does the mask reach WANTED and still match 300 ms later? */
static bool ports_stay(DWORD wanted)
{
	return ports(wanted) == wanted && ports(~0u, 300) == wanted;
}

/* Unplugs PAD and waits for the remaining ports to match WANTED. */
static void unplug_and_wait_for_ports(stand_in *pad, DWORD wanted)
{
	pull_out(pad);
	ports(wanted);
}

/* ---- what the game has ---- */

static XINPUT_STATE g_state;

/* Return true if only the expected control is active. Stick axes from -399 to 399
   count as at rest. A null pointer or NOTHING requires all controls at rest. */
static bool is_act(const act *one)
{
	const int stick_rest_limit = 400;
	const int what = one && one->what != NOTHING ? one->what : -1;
	const short *stick = &g_state.Gamepad.sThumbLX;
	bool right = g_state.Gamepad.wButtons == (what >= UP && what < STICKS ? 1 << (what - UP) : 0);
	for (int i = 0; i < 8; i++)
		right = right && g_state.Gamepad.bAnalogButtons[i] == (i == what ? 255 : 0);
	for (int i = 0; i < 4; i++)
		right = right && (what == STICKS + i ? stick[i] == (one->way > 0 ? 32767 : -32768) :
			stick[i] > -stick_rest_limit && stick[i] < stick_rest_limit);
	return right;
}

enum { PAD_POLL_MS = 2, STABLE_READS = 40, ACT_READ_LIMIT = 300, DEFAULT_MAX_READS = 1500 };

/* Return true as soon as the game reports the expected act within the read limit. */
static bool wait_for_act(HANDLE pad, const act *one, long max_reads = DEFAULT_MAX_READS)
{
	for (long i = 0; i < max_reads; i++)
	{
		if (SUCCEEDED(XInputGetState(pad, &g_state)) && is_act(one))
			return true;
		Sleep(PAD_POLL_MS);
	}
	return false;
}

/* Checks that the game sees only the expected act over several reads while the backend catches up. */
static bool stays(HANDLE pad, const act *one)
{
	bool right = true;
	for (long i = 0; i < STABLE_READS && right; i++)
	{
		right = SUCCEEDED(XInputGetState(pad, &g_state)) && is_act(one);
		Sleep(PAD_POLL_MS);
	}
	return right;
}

/* Send each act of the pad's kind and put its control back to rest after it.
   Return how many acts the game does not see as expected. *COUNT receives
   the number of acts tried. A NOTE line tells of each wrong act, and a last
   one counts the right ones. */
static int wrong_acts(stand_in *pad, HANDLE game, int *count)
{
	int wrong = 0;
	*count = 0;
	for (const act *one = pad->model->acts; one < pad->model->acts + MAX_ACTS && one->type; one++, ++*count)
	{
		const axis *moved = one->type == EV_ABS ? axis_of(pad->model, one->code) : 0;
		report(pad, one->type, one->code, one->value);
		bool seen = wait_for_act(game, one, ACT_READ_LIMIT) && stays(game, one);
		if (!seen)
		{
			const BYTE *analog = g_state.Gamepad.bAnalogButtons;
			const short *stick = &g_state.Gamepad.sThumbLX;
			wrong++;
			printf("NOTE  %s: act %d (event %d, code 0x%x) gives buttons %04x, a %d b %d x %d y %d black %d white %d, triggers %d %d, "
				"sticks %d %d, %d %d\n", pad->model->name, *count, one->type, one->code, g_state.Gamepad.wButtons, analog[0], analog[1], analog[2],
				analog[3], analog[4], analog[5], analog[6], analog[7], stick[0], stick[1], stick[2], stick[3]);
		}
		report(pad, one->type, one->code, moved ? moved->rest : 0);
		if (!wait_for_act(game, 0, ACT_READ_LIMIT) && seen)
		{
			wrong++;
			printf("NOTE  %s: act %d did not return to rest\n", pad->model->name, *count);
		}
	}
	printf("NOTE  %s: %d of %d acts right\n", pad->model->name, *count - wrong, *count);
	return wrong;
}

#endif
