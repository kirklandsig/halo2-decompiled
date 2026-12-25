/* port/runtime/gamepad_kinds_test.cpp: kinds of gamepad that do not number
   their buttons and axes as the kernel's own drivers do, on the Linux backend
   (gamepad_evdev.c), and devices that look like a gamepad and are none.

   Which code each kind gives a button is worked out from the lines that the
   open-source library SDL has for these pads (their "b" and "a" count the
   codes a device has) and from the kernel's rule that a pad's button n is
   BTN_A + n - 1. The devices are stand-ins: a socket's end carries the
   kernel's input events, or a pty stands in the folder the backend searches,
   and this test answers the backend's ioctl calls (test.py links it with the
   linker's --wrap for the name the backend's object calls, HOST_IOCTL). No
   such pad was at hand.

   As with the kernel, an axis reads 0 until the device has first said where
   it is, whatever its range. */

#include "test.h"
#include "test_root.h"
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
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3,
	KEY_ENTER = 28, KEY_A = 30, KEY_UP = 103, KEY_DOWN = 108, KEY_BACK = 158, KEY_HOMEPAGE = 172,
	BTN_THUMB = 0x121, BTN_THUMB2 = 0x122,
	BTN_A = 0x130, BTN_B, BTN_C, BTN_X, BTN_Y, BTN_Z, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START,
	BTN_MODE, BTN_THUMBL, BTN_THUMBR,
	BTN_GEAR_DOWN = 0x150, BTN_GEAR_UP, BTN_DPAD_UP = 0x220, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT,
	ABS_X = 0, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_GAS = 9, ABS_BRAKE = 10,
	ABS_HAT0X = 0x10, ABS_HAT0Y, ABS_HAT2X = 0x14, ABS_HAT2Y
};

/* ---- the kinds ---- */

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

struct kind
{
	const char *name;
	unsigned short vendor, product, version;
	short keys[24];   /* from the first to the last, or one by one, up to 0 */
	bool run;         /* keys[0] to keys[1], and the rest one by one */
	axis axes[9];
	act acts[32];
};

#define ONE_BYTE(code) {code, 0, 255, 128, 0, 0}
#define PULLED(code, most) {code, 0, most, 0, 0, 0}
#define HAT {ABS_HAT0X, -1, 1, 0, 0, 0}, {ABS_HAT0Y, -1, 1, 0, 0, 0}
#define HAT_ACTS {UP, 0, EV_ABS, ABS_HAT0Y, -1}, {DOWN, 0, EV_ABS, ABS_HAT0Y, 1}, {LEFT, 0, EV_ABS, ABS_HAT0X, -1}, \
	{RIGHT, 0, EV_ABS, ABS_HAT0X, 1}
#define STICK_ACTS(x, y, right_x, right_y, least, most) {LEFT_X, -1, EV_ABS, x, least}, {LEFT_X, 1, EV_ABS, x, most}, \
	{LEFT_Y, 1, EV_ABS, y, least}, {LEFT_Y, -1, EV_ABS, y, most}, {RIGHT_X, -1, EV_ABS, right_x, least}, \
	{RIGHT_X, 1, EV_ABS, right_x, most}, {RIGHT_Y, 1, EV_ABS, right_y, least}, {RIGHT_Y, -1, EV_ABS, right_y, most}
/* the order of the PlayStation pads' buttons, whose four lie as A, B, X and Y
   on the console's pad do */
#define PLAYSTATION_ACTS {X, 0, EV_KEY, BTN_A, 1}, {A, 0, EV_KEY, BTN_B, 1}, {B, 0, EV_KEY, BTN_C, 1}, {Y, 0, EV_KEY, BTN_X, 1}, \
	{WHITE, 0, EV_KEY, BTN_Y, 1}, {BLACK, 0, EV_KEY, BTN_Z, 1}, {BACK, 0, EV_KEY, BTN_TL2, 1}, {START, 0, EV_KEY, BTN_TR2, 1}, \
	{LEFT_THUMB, 0, EV_KEY, BTN_SELECT, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_START, 1}, {NOTHING, 0, EV_KEY, BTN_MODE, 1}
#define PLAIN_ACTS {A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {X, 0, EV_KEY, BTN_X, 1}, {Y, 0, EV_KEY, BTN_Y, 1}, \
	{WHITE, 0, EV_KEY, BTN_TL, 1}, {BLACK, 0, EV_KEY, BTN_TR, 1}, {START, 0, EV_KEY, BTN_START, 1}, \
	{LEFT_THUMB, 0, EV_KEY, BTN_THUMBL, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_THUMBR, 1}
#define STEAM_AXES {ABS_X, -32767, 32767, 0, 0, 0}, {ABS_Y, -32767, 32767, 0, 0, 0}, {ABS_RX, -32767, 32767, 0, 256, 0}, \
	{ABS_RY, -32767, 32767, 0, 256, 0}, {ABS_HAT0X, -32767, 32767, 0, 256, 1000}, {ABS_HAT0Y, -32767, 32767, 0, 256, 1000}, \
	{ABS_HAT2X, 0, 255, 0, 0, 50}, {ABS_HAT2Y, 0, 255, 0, 0, 50}
#define STEAM_KEYS {BTN_A, BTN_B, BTN_THUMB, BTN_THUMB2, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START, \
	BTN_MODE, BTN_THUMBL, BTN_THUMBR, BTN_GEAR_DOWN, BTN_GEAR_UP, BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT}

static const kind g_kinds[] = {
	{ "a PlayStation 4 pad of another maker", 0x0f0d, 0x0066, 0x0111, {BTN_A, BTN_THUMBL}, true,
		{ONE_BYTE(ABS_X), ONE_BYTE(ABS_Y), ONE_BYTE(ABS_Z), PULLED(ABS_RX, 255), PULLED(ABS_RY, 255), ONE_BYTE(ABS_RZ), HAT},
		{PLAYSTATION_ACTS, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255), {LEFT_TRIGGER, 0, EV_ABS, ABS_RX, 255},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_RY, 255}, {NOTHING, 0, EV_KEY, BTN_TL, 1}, {NOTHING, 0, EV_KEY, BTN_THUMBL, 1}} },
	{ "a PlayStation 3 or Switch pad of another maker", 0x20d6, 0xa713, 0x0111, {BTN_A, BTN_MODE}, true,
		{ONE_BYTE(ABS_X), ONE_BYTE(ABS_Y), ONE_BYTE(ABS_Z), ONE_BYTE(ABS_RZ), HAT},
		{PLAYSTATION_ACTS, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255), {LEFT_TRIGGER, 0, EV_KEY, BTN_TL, 1},
			{RIGHT_TRIGGER, 0, EV_KEY, BTN_TR, 1}} },
	{ "Nintendo's own pad by radio, on a kernel without its driver", 0x057e, 0x2009, 0x0001, {BTN_A, BTN_THUMBL}, true,
		{{ABS_X, 0, 65535, 32768, 0, 0}, {ABS_Y, 0, 65535, 32768, 0, 0}, {ABS_RX, 0, 65535, 32768, 0, 0},
			{ABS_RY, 0, 65535, 32768, 0, 0}, HAT},
		{{A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {X, 0, EV_KEY, BTN_C, 1}, {Y, 0, EV_KEY, BTN_X, 1},
			{WHITE, 0, EV_KEY, BTN_Y, 1}, {BLACK, 0, EV_KEY, BTN_Z, 1}, {LEFT_TRIGGER, 0, EV_KEY, BTN_TL, 1},
			{RIGHT_TRIGGER, 0, EV_KEY, BTN_TR, 1}, {BACK, 0, EV_KEY, BTN_TL2, 1}, {START, 0, EV_KEY, BTN_TR2, 1},
			{LEFT_THUMB, 0, EV_KEY, BTN_SELECT, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_START, 1}, {NOTHING, 0, EV_KEY, BTN_MODE, 1},
			HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, 0, 65535)} },
	{ "an Xbox One pad by radio, its first program", 0x045e, 0x02e0, 0x0903, {BTN_A, BTN_SELECT}, true,
		{{ABS_X, 0, 65535, 32768, 0, 0}, {ABS_Y, 0, 65535, 32768, 0, 0}, PULLED(ABS_Z, 1023), {ABS_RX, 0, 65535, 32768, 0, 0},
			{ABS_RY, 0, 65535, 32768, 0, 0}, PULLED(ABS_RZ, 1023), HAT},
		{{A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {X, 0, EV_KEY, BTN_C, 1}, {Y, 0, EV_KEY, BTN_X, 1},
			{WHITE, 0, EV_KEY, BTN_Y, 1}, {BLACK, 0, EV_KEY, BTN_Z, 1}, {BACK, 0, EV_KEY, BTN_TL, 1}, {START, 0, EV_KEY, BTN_TR, 1},
			{LEFT_THUMB, 0, EV_KEY, BTN_TL2, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_TR2, 1}, {NOTHING, 0, EV_KEY, BTN_SELECT, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, 0, 65535), {LEFT_TRIGGER, 0, EV_ABS, ABS_Z, 1023},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_RZ, 1023}} },
	{ "an Xbox One pad by radio, whose Back is a key", 0x045e, 0x02fd, 0x0903, {BTN_A, BTN_THUMBR, KEY_BACK, KEY_HOMEPAGE}, true,
		{{ABS_X, 0, 65535, 32768, 0, 0}, {ABS_Y, 0, 65535, 32768, 0, 0}, {ABS_Z, 0, 65535, 32768, 0, 0},
			{ABS_RZ, 0, 65535, 32768, 0, 0}, PULLED(ABS_BRAKE, 1023), PULLED(ABS_GAS, 1023), HAT},
		{PLAIN_ACTS, {BACK, 0, EV_KEY, KEY_BACK, 1}, {NOTHING, 0, EV_KEY, KEY_HOMEPAGE, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 65535), {LEFT_TRIGGER, 0, EV_ABS, ABS_BRAKE, 1023},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_GAS, 1023}} },
	{ "a pad for a television box, its triggers where others have the right stick", 0x0955, 0x7214, 0x0111,
		{BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_START, BTN_THUMBL, BTN_THUMBR, KEY_BACK, KEY_HOMEPAGE}, false,
		{{ABS_X, 0, 65535, 32768, 0, 0}, {ABS_Y, 0, 65535, 32768, 0, 0}, {ABS_Z, 0, 65535, 32768, 0, 0}, PULLED(ABS_RX, 255),
			PULLED(ABS_RY, 255), {ABS_RZ, 0, 65535, 32768, 0, 0}, HAT},
		{PLAIN_ACTS, {BACK, 0, EV_KEY, KEY_BACK, 1}, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 65535),
			{LEFT_TRIGGER, 0, EV_ABS, ABS_RX, 255}, {RIGHT_TRIGGER, 0, EV_ABS, ABS_RY, 255}} },
	{ "the kernel's own PlayStation 4 pad", 0x054c, 0x09cc, 0x8111,
		{BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR}, false,
		{ONE_BYTE(ABS_X), ONE_BYTE(ABS_Y), PULLED(ABS_Z, 255), ONE_BYTE(ABS_RX), ONE_BYTE(ABS_RY), PULLED(ABS_RZ, 255), HAT},
		{{A, 0, EV_KEY, BTN_A, 1}, {X, 0, EV_KEY, BTN_Y, 1}, {BACK, 0, EV_KEY, BTN_SELECT, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, 0, 255), {LEFT_TRIGGER, 0, EV_ABS, ABS_Z, 255},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_RZ, 255}} },
	{ "a pad with touch pads (Steam's)", 0x28de, 0x1102, 0x0111, STEAM_KEYS, false, {STEAM_AXES},
		{PLAIN_ACTS, {BACK, 0, EV_KEY, BTN_SELECT, 1}, {UP, 0, EV_KEY, BTN_DPAD_UP, 1}, {RIGHT, 0, EV_KEY, BTN_DPAD_RIGHT, 1},
			{NOTHING, 0, EV_ABS, ABS_HAT0X, -900}, {NOTHING, 0, EV_ABS, ABS_HAT0Y, 32767},
			STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, -32767, 32767), {LEFT_TRIGGER, 0, EV_ABS, ABS_HAT2Y, 255},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_HAT2X, 255}, {NOTHING, 0, EV_KEY, BTN_TL2, 1}} },
	{ "the same with its line, whose axes count the touch pads", 0x28de, 0x1142, 0x0111, STEAM_KEYS, false, {STEAM_AXES},
		{PLAIN_ACTS, {UP, 0, EV_ABS, ABS_HAT0Y, -32767}, {DOWN, 0, EV_ABS, ABS_HAT0Y, 32767}, {LEFT, 0, EV_ABS, ABS_HAT0X, -32767},
			{RIGHT, 0, EV_ABS, ABS_HAT0X, 32767}, {NOTHING, 0, EV_ABS, ABS_HAT0X, 900},
			STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, -32767, 32767), {LEFT_TRIGGER, 0, EV_ABS, ABS_HAT2Y, 255},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_HAT2X, 255}} },
	/* the last three are only looked for by the search */
	{ "a keyboard that claims a pad's button", 0x1234, 0x0001, 0x0111, {KEY_ENTER, KEY_A, KEY_UP, KEY_DOWN, BTN_A}, false, {}, {} },
	{ "a remote control with a pad's buttons and no stick", 0x1234, 0x0002, 0x0111, {KEY_UP, KEY_DOWN, BTN_A, BTN_B, BTN_MODE}, false, {}, {} },
	{ "a small pad with a direction pad alone", 0x1234, 0x0003, 0x0111, {BTN_A, BTN_B, BTN_START, BTN_SELECT}, false, {HAT}, {} }
};
enum { SEARCHED = 3, KINDS = sizeof(g_kinds) / sizeof(g_kinds[0]), PLUGGED = KINDS - SEARCHED };

/* the line the open-source library has for the pad with touch pads */
static const char g_line[] = "03000000de2800004211000011010000,Steam Controller,a:b2,b:b3,back:b10,dpdown:+a5,dpleft:-a4,dpright:+a4,"
	"dpup:-a5,guide:b12,leftshoulder:b6,leftstick:b13,lefttrigger:a7,leftx:a0,lefty:a1,paddle1:b15,paddle2:b16,rightshoulder:b7,"
	"rightstick:b14,righttrigger:a6,rightx:a2,righty:a3,start:b11,x:b4,y:b5,platform:Linux,";

/* ---- the stand-ins ---- */

static const kind *g_kind; /* the one that is plugged in, by a socket */
static int g_device = -1, g_other = -1;
static long g_said[64];     /* what the kernel has of each axis */
static char g_files[SEARCHED][64]; /* the ptys of those that are searched for */

static const axis *axis_of(const kind *k, int code)
{
	for (int i = 0; i < 9; i++)
		if (k->axes[i].most > k->axes[i].least && k->axes[i].code == code)
			return &k->axes[i];
	return 0;
}

static void set_bit(unsigned char *bits, unsigned long size, int bit)
{
	if ((unsigned long)bit / 8 < size)
		bits[bit / 8] = (unsigned char)(bits[bit / 8] | 1 << bit % 8);
}

static const kind *kind_of(int fd)
{
	char path[32], file[64];
	if (fd >= 0 && fd == g_device)
		return g_kind;
	snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
	const long length = readlink(path, file, sizeof(file) - 1);
	file[length > 0 ? length : 0] = 0;
	for (int i = 0; i < SEARCHED; i++)
		if (g_files[i][0] && test_same(g_files[i], file))
			return &g_kinds[PLUGGED + i];
	return 0;
}

#ifdef HOST_IOCTL
#define TEST_PASTE2(a, b) a##b
#define TEST_PASTE(a, b) TEST_PASTE2(a, b)
extern "C" int __cdecl TEST_PASTE(__real_, HOST_IOCTL)(int fd, unsigned long request, void *argument);
extern "C" int __cdecl TEST_PASTE(__wrap_, HOST_IOCTL)(int fd, unsigned long request, void *argument)
{
	const unsigned long number = request & 0xffff, size = (request >> 16) & 0x3fff;
	const kind *k = kind_of(fd);
	if (!k)
		return TEST_PASTE(__real_, HOST_IOCTL)(fd, request, argument);
	if (number == 0x4502) /* who it is */
	{
		unsigned short *id = (unsigned short *)argument;
		id[0] = 3, id[1] = k->vendor, id[2] = k->product, id[3] = k->version;
		return 0;
	}
	if (number == 0x4518 || number == 0x4521 || number == 0x4523) /* what is down (nothing), its keys, its axes */
	{
		unsigned char *bits = (unsigned char *)argument;
		test_fill(bits, 0, size);
		if (number == 0x4521)
		{
			for (int code = k->keys[0]; k->run && code <= k->keys[1]; code++)
				set_bit(bits, size, code);
			for (int i = k->run ? 2 : 0; i < 24 && k->keys[i]; i++)
				set_bit(bits, size, k->keys[i]);
		}
		for (int i = 0; i < 9 && number == 0x4523; i++)
			if (k->axes[i].most > k->axes[i].least)
				set_bit(bits, size, k->axes[i].code);
		return (int)size;
	}
	if (number >= 0x4540 && number < 0x4580) /* an axis: where it is, its ends, and how it slides */
	{
		long *info = (long *)argument;
		const axis *one = axis_of(k, (int)number - 0x4540);
		test_fill(info, 0, 24);
		if (one)
			info[0] = g_said[one->code], info[1] = one->least, info[2] = one->most, info[3] = one->fuzz, info[5] = one->resolution;
		return 0;
	}
	return -1;
}
#endif

static void event(int type, int code, long value)
{
	host_input_event one;
	test_fill(&one, 0, sizeof(one));
	one.type = (unsigned short)type;
	one.code = (unsigned short)code;
	one.value = value;
	/* (the kernel tells of no axis that has not moved) */
	if (type == EV_ABS && g_said[code] == value)
		return;
	if (type == EV_ABS)
		g_said[code] = value;
	write(g_other, &one, sizeof(one));
}

/* ---- what the game has ---- */

static XINPUT_STATE g_state;

/* whether the game's state is one act's, and nothing else, within three
   seconds. ACT NULL: all at rest */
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

/* the same for as long as it takes the backend to have read all there is */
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

static HANDLE plug_in(const kind *k)
{
	int pair[2];
	DWORD in, out;
	socketpair(1, 1, 0, pair);
	g_kind = k;
	g_device = pair[0];
	g_other = pair[1];
	test_fill(g_said, 0, sizeof(g_said));
	if (port_evdev_attach(pair[0]) != 0)
		return NULL;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
	return XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
}

static void pull_out(HANDLE pad)
{
	DWORD in, out;
	XInputClose(pad);
	close(g_other);
	for (long i = 0; i < 1500 && !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out); i++)
		Sleep(2);
	g_device = -1;
}

/* the device's first report: each axis where it is with nobody at it, but
   for one that is held to its first end */
static void first_report(const kind *k, int held)
{
	for (int i = 0; i < 9; i++)
		if (k->axes[i].most > k->axes[i].least)
			event(EV_ABS, k->axes[i].code, k->axes[i].code == held ? k->axes[i].least : k->axes[i].rest);
	event(EV_SYN, 0, 0);
}

static const char *const g_call = "port_evdev_attach";

static void check_kind(const kind *k)
{
	char what[200];
	HANDLE pad = plug_in(k);
	snprintf(what, sizeof(what), "%s: nothing is pushed or pressed before the pad has said anything", k->name);
	TEST_CHECK(g_call, what, pad && stays(pad, 0));
	event(EV_KEY, k->keys[0], 1);
	event(EV_SYN, 0, 0);
	event(EV_KEY, k->keys[0], 0);
	event(EV_SYN, 0, 0);
	snprintf(what, sizeof(what), "%s: nor after a button, with no word on the sticks yet", k->name);
	TEST_CHECK(g_call, what, has(pad, 0) && stays(pad, 0));
	first_report(k, -1);
	snprintf(what, sizeof(what), "%s: nor when it has said that all is at rest", k->name);
	TEST_CHECK(g_call, what, stays(pad, 0));
	int wrong = 0, count = 0;
	for (const act *one = k->acts; one < k->acts + 32 && one->type; one++)
	{
		const axis *moved = one->type == EV_ABS ? axis_of(k, one->code) : 0;
		event(one->type, one->code, one->value);
		event(EV_SYN, 0, 0);
		const bool right = has(pad, one, 300) && stays(pad, one);
		if (!right)
			printf("NOTE  %s: act %d (event %d, code 0x%x) gives buttons %04x, a %d b %d x %d y %d black %d white %d, triggers %d %d, "
				"sticks %d %d, %d %d\n", k->name, count, one->type, one->code, g_state.Gamepad.wButtons, g_state.Gamepad.bAnalogButtons[0],
				g_state.Gamepad.bAnalogButtons[1], g_state.Gamepad.bAnalogButtons[2], g_state.Gamepad.bAnalogButtons[3],
				g_state.Gamepad.bAnalogButtons[4], g_state.Gamepad.bAnalogButtons[5], g_state.Gamepad.bAnalogButtons[6],
				g_state.Gamepad.bAnalogButtons[7], g_state.Gamepad.sThumbLX, g_state.Gamepad.sThumbLY, g_state.Gamepad.sThumbRX,
				g_state.Gamepad.sThumbRY);
		wrong += !right;
		count++;
		event(one->type, one->code, moved ? moved->rest : 0);
		event(EV_SYN, 0, 0);
		has(pad, 0, 300);
	}
	snprintf(what, sizeof(what), "%s: each button, stick and trigger is the game's at the same place, and nothing else with it", k->name);
	printf("NOTE  %s: %d of %d acts right\n", k->name, count - wrong, count);
	TEST_CHECK(g_call, what, !wrong && count > 10);
	pull_out(pad);

	/* a stick held to the left as the pad first speaks: its number is the 0
	   the kernel gave before, so no event tells of it */
	if (axis_of(k, ABS_X)->least != 0)
		return;
	static const act left = {LEFT_X, -1, EV_ABS, ABS_X, 0};
	pad = plug_in(k);
	first_report(k, ABS_X);
	snprintf(what, sizeof(what), "%s: a stick held to its first end as the pad first speaks is pushed", k->name);
	TEST_CHECK(g_call, what, pad && has(pad, &left) && stays(pad, &left));
	pull_out(pad);
}

/* the last three kinds as ptys in the folder that is searched */
static void searched(const char *root)
{
	char path[300];
	snprintf(path, sizeof(path), "%s/input", root);
	mkdir(path, 0755);
	setenv("HALO2_PORT_INPUT_DIR", path, 1);
	for (int i = 0; i < SEARCHED; i++)
	{
		const int end = open("/dev/ptmx", 0402);
		unlockpt(end);
		ptsname_r(end, g_files[i], sizeof(g_files[i]));
		snprintf(path, sizeof(path), "%s/input/event%d", root, i);
		symlink(g_files[i], path);
	}
}

int main()
{
	DWORD in = 0, out = 0, all = 0;
	test_own_root();
	setenv("HALO2_PORT_GAMEPAD_MAP", g_line, 1);
	searched(getenv("HALO2_PORT_ROOT"));
	for (int i = 0; i < PLUGGED; i++)
	{
#ifdef HOST_IOCTL
		if (i == 0)
			setenv("HALO2_PORT_GAMEPADS", "0", 1); /* (none is searched for yet) */
		check_kind(&g_kinds[i]);
#endif
	}
	setenv("HALO2_PORT_GAMEPADS", "", 1);
	XInitDevices(0, NULL);
	for (long i = 0; i < 2000; i++) /* two searches at least */
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out))
			all |= in;
		Sleep(1);
	}
	TEST_CHECK(g_call, "of a keyboard and a remote control that have a pad's button, and a small pad with a direction pad alone, the pad plays",
		all == 1);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
