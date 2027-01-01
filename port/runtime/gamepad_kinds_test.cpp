/* port/runtime/gamepad_kinds_test.cpp: kinds of gamepad that do not number
   their buttons and axes as the kernel's own drivers do, on the Linux backend
   (gamepad_evdev.c), and devices that look like a gamepad and are none.

   The expected button codes come from the mappings in the open-source
   library SDL and the kernel's rule for numbered buttons. SDL counts
   the button codes and axis codes a device has from zero. Its first
   button is b0 and its first axis is a0. The kernel numbers consecutive
   buttons from one. Button n has code BTN_A + n - 1, or BTN_TRIGGER
   + n - 1 on a joystick. For example, the joystick mapping assigns
   X to b0, so the test expects BTN_TRIGGER to give X.
   The devices are stand-ins (test_stand_in_pads.h).

   SDL is also the window library: it opens the game's window. Its own
   list of pads is a stand-in too. This test's
   dl_iterate_phdr (--wrap) tells the backend where the list is in memory.
   Its lines describe made-up pads.

   Start with g_kinds. For the first PLUGGED entries, main calls check_kind
   to test each action in the table. The last
   four entries go into a folder for the device search. Of those four, only
   the small pad with a direction pad should get a port. */

#include "test.h"
#include "test_root.h"
#include "test_stand_in_pads.h"

/* ---- the kinds ---- */

#define STICK_8_BITS(code) {code, 0, 255, 128, 0, 0}
#define STICK_16_BITS(code) {code, 0, 65535, 32768, 0, 0}
#define TRIGGER(code, most) {code, 0, most, 0, 0, 0}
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
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), STICK_8_BITS(ABS_Z),
			TRIGGER(ABS_RX, 255), TRIGGER(ABS_RY, 255), STICK_8_BITS(ABS_RZ), HAT},
		{PLAYSTATION_ACTS, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255), {LEFT_TRIGGER, 0, EV_ABS, ABS_RX, 255},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_RY, 255}, {NOTHING, 0, EV_KEY, BTN_TL, 1}, {NOTHING, 0, EV_KEY, BTN_THUMBL, 1}} },
	{ "a PlayStation 3 or Switch pad of another maker", 0x20d6, 0xa713, 0x0111, {BTN_A, BTN_MODE}, true,
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), STICK_8_BITS(ABS_Z), STICK_8_BITS(ABS_RZ), HAT},
		{PLAYSTATION_ACTS, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255), {LEFT_TRIGGER, 0, EV_KEY, BTN_TL, 1},
			{RIGHT_TRIGGER, 0, EV_KEY, BTN_TR, 1}} },
	{ "Nintendo's own pad by radio, on a kernel without its driver", 0x057e, 0x2009, 0x0001, {BTN_A, BTN_THUMBL}, true,
		{STICK_16_BITS(ABS_X), STICK_16_BITS(ABS_Y), STICK_16_BITS(ABS_RX), STICK_16_BITS(ABS_RY), HAT},
		{{A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {X, 0, EV_KEY, BTN_C, 1}, {Y, 0, EV_KEY, BTN_X, 1},
			{WHITE, 0, EV_KEY, BTN_Y, 1}, {BLACK, 0, EV_KEY, BTN_Z, 1}, {LEFT_TRIGGER, 0, EV_KEY, BTN_TL, 1},
			{RIGHT_TRIGGER, 0, EV_KEY, BTN_TR, 1}, {BACK, 0, EV_KEY, BTN_TL2, 1}, {START, 0, EV_KEY, BTN_TR2, 1},
			{LEFT_THUMB, 0, EV_KEY, BTN_SELECT, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_START, 1}, {NOTHING, 0, EV_KEY, BTN_MODE, 1},
			HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, 0, 65535)} },
	{ "an Xbox One pad by radio, its first program", 0x045e, 0x02e0, 0x0903, {BTN_A, BTN_SELECT}, true,
		{STICK_16_BITS(ABS_X), STICK_16_BITS(ABS_Y), TRIGGER(ABS_Z, 1023),
			STICK_16_BITS(ABS_RX), STICK_16_BITS(ABS_RY), TRIGGER(ABS_RZ, 1023), HAT},
		{{A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {X, 0, EV_KEY, BTN_C, 1}, {Y, 0, EV_KEY, BTN_X, 1},
			{WHITE, 0, EV_KEY, BTN_Y, 1}, {BLACK, 0, EV_KEY, BTN_Z, 1}, {BACK, 0, EV_KEY, BTN_TL, 1}, {START, 0, EV_KEY, BTN_TR, 1},
			{LEFT_THUMB, 0, EV_KEY, BTN_TL2, 1}, {RIGHT_THUMB, 0, EV_KEY, BTN_TR2, 1}, {NOTHING, 0, EV_KEY, BTN_SELECT, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_RX, ABS_RY, 0, 65535), {LEFT_TRIGGER, 0, EV_ABS, ABS_Z, 1023},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_RZ, 1023}} },
	{ "an Xbox One pad by radio, whose Back is a key", 0x045e, 0x02fd, 0x0903, {BTN_A, BTN_THUMBR, KEY_BACK, KEY_HOMEPAGE}, true,
		{STICK_16_BITS(ABS_X), STICK_16_BITS(ABS_Y), STICK_16_BITS(ABS_Z), STICK_16_BITS(ABS_RZ),
			TRIGGER(ABS_BRAKE, 1023), TRIGGER(ABS_GAS, 1023), HAT},
		{PLAIN_ACTS, {BACK, 0, EV_KEY, KEY_BACK, 1}, {NOTHING, 0, EV_KEY, KEY_HOMEPAGE, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 65535), {LEFT_TRIGGER, 0, EV_ABS, ABS_BRAKE, 1023},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_GAS, 1023}} },
	{ "a pad for a television box, its triggers where others have the right stick", 0x0955, 0x7214, 0x0111,
		{BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_START, BTN_THUMBL, BTN_THUMBR, KEY_BACK, KEY_HOMEPAGE}, false,
		{STICK_16_BITS(ABS_X), STICK_16_BITS(ABS_Y), STICK_16_BITS(ABS_Z),
			TRIGGER(ABS_RX, 255), TRIGGER(ABS_RY, 255), STICK_16_BITS(ABS_RZ), HAT},
		{PLAIN_ACTS, {BACK, 0, EV_KEY, KEY_BACK, 1}, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 65535),
			{LEFT_TRIGGER, 0, EV_ABS, ABS_RX, 255}, {RIGHT_TRIGGER, 0, EV_ABS, ABS_RY, 255}} },
	{ "the kernel's own PlayStation 4 pad", 0x054c, 0x09cc, 0x8111,
		{BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR}, false,
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), TRIGGER(ABS_Z, 255),
			STICK_8_BITS(ABS_RX), STICK_8_BITS(ABS_RY), TRIGGER(ABS_RZ, 255), HAT},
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
	{ "a pad of Android's order, with fourteen buttons and a trigger's axes of their own", 0x1234, 0x0010, 0x0111, {BTN_A, BTN_THUMBL}, true,
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), STICK_8_BITS(ABS_Z), STICK_8_BITS(ABS_RZ),
			TRIGGER(ABS_BRAKE, 255), TRIGGER(ABS_GAS, 255), HAT},
		{{A, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {X, 0, EV_KEY, BTN_X, 1}, {Y, 0, EV_KEY, BTN_Y, 1},
			{WHITE, 0, EV_KEY, BTN_TL, 1}, {BLACK, 0, EV_KEY, BTN_TR, 1}, {BACK, 0, EV_KEY, BTN_SELECT, 1},
			{START, 0, EV_KEY, BTN_START, 1}, {LEFT_THUMB, 0, EV_KEY, BTN_THUMBL, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255), {LEFT_TRIGGER, 0, EV_ABS, ABS_BRAKE, 255},
			{RIGHT_TRIGGER, 0, EV_ABS, ABS_GAS, 255}} },
	{ "a pad that calls itself a joystick, with a line in the window library", 0x1234, 0x0011, 0x0111, {BTN_TRIGGER, BTN_BASE6}, true,
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), STICK_8_BITS(ABS_Z), STICK_8_BITS(ABS_RZ), HAT},
		{{X, 0, EV_KEY, BTN_TRIGGER, 1}, {A, 0, EV_KEY, BTN_TRIGGER + 1, 1}, {B, 0, EV_KEY, BTN_TRIGGER + 2, 1},
			{Y, 0, EV_KEY, BTN_TRIGGER + 3, 1}, {WHITE, 0, EV_KEY, BTN_TRIGGER + 4, 1}, {BLACK, 0, EV_KEY, BTN_TRIGGER + 5, 1},
			{LEFT_TRIGGER, 0, EV_KEY, BTN_TRIGGER + 6, 1}, {RIGHT_TRIGGER, 0, EV_KEY, BTN_TRIGGER + 7, 1},
			{BACK, 0, EV_KEY, BTN_TRIGGER + 8, 1}, {START, 0, EV_KEY, BTN_TRIGGER + 9, 1}, {LEFT_THUMB, 0, EV_KEY, BTN_TRIGGER + 10, 1},
			{RIGHT_THUMB, 0, EV_KEY, BTN_BASE6, 1}, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255)} },
	{ "a pad with thirteen buttons, whose line there is not the likely order", 0x1234, 0x0012, 0x0111, {BTN_A, BTN_MODE}, true,
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), STICK_8_BITS(ABS_Z), STICK_8_BITS(ABS_RZ), HAT},
		{{Y, 0, EV_KEY, BTN_A, 1}, {B, 0, EV_KEY, BTN_B, 1}, {A, 0, EV_KEY, BTN_C, 1}, {X, 0, EV_KEY, BTN_X, 1},
			{LEFT_TRIGGER, 0, EV_KEY, BTN_Y, 1}, {RIGHT_TRIGGER, 0, EV_KEY, BTN_Z, 1}, {WHITE, 0, EV_KEY, BTN_TL, 1},
			{BLACK, 0, EV_KEY, BTN_TR, 1}, HAT_ACTS, STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255)} },
	{ "a pad with Nintendo's letters and two lines there, by the places", 0x1234, 0x0013, 0x0222, {BTN_A, BTN_MODE}, true,
		{STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y), STICK_8_BITS(ABS_Z), STICK_8_BITS(ABS_RZ), HAT},
		{{Y, 0, EV_KEY, BTN_A, 1}, {A, 0, EV_KEY, BTN_B, 1}, {B, 0, EV_KEY, BTN_C, 1}, {X, 0, EV_KEY, BTN_X, 1}, HAT_ACTS,
			STICK_ACTS(ABS_X, ABS_Y, ABS_Z, ABS_RZ, 0, 255)} },
	/* the last four are only looked for by the search */
	{ "a keyboard that claims a pad's button", 0x1234, 0x0001, 0x0111, {KEY_ENTER, KEY_A, KEY_UP, KEY_DOWN, BTN_A}, false, {}, {} },
	{ "a remote control with a pad's buttons and no stick", 0x1234, 0x0002, 0x0111, {KEY_UP, KEY_DOWN, BTN_A, BTN_B, BTN_MODE}, false, {}, {} },
	{ "a small pad with a direction pad alone", 0x1234, 0x0003, 0x0111, {BTN_A, BTN_B, BTN_START, BTN_SELECT}, false, {HAT}, {} },
	{ "a joystick with no line anywhere", 0x1234, 0x0004, 0x0111, {BTN_TRIGGER, BTN_BASE6}, true, {STICK_8_BITS(ABS_X), STICK_8_BITS(ABS_Y)}, {} }
};
enum { SEARCHED = 4, KINDS = sizeof(g_kinds) / sizeof(g_kinds[0]), PLUGGED = KINDS - SEARCHED };

/* SDL's own line for the pad with touch pads */
static const char g_line[] = "03000000de2800004211000011010000,Steam Controller,a:b2,b:b3,back:b10,dpdown:+a5,dpleft:-a4,dpright:+a4,"
	"dpup:-a5,guide:b12,leftshoulder:b6,leftstick:b13,lefttrigger:a7,leftx:a0,lefty:a1,paddle1:b15,paddle2:b16,rightshoulder:b7,"
	"rightstick:b14,righttrigger:a6,rightx:a2,righty:a3,start:b11,x:b4,y:b5,platform:Linux,";

/* ---- the window library's list ---- */

#define LIBRARY_FILE "a window library.so"
#define LIBRARY_STICKS "leftx:a0,lefty:a1,rightx:a2,righty:a3,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"

/* The library stores each mapping among other strings, with a zero byte
   after it. A mapping with a nonzero crc field applies only when the checksum
   of the device name matches that field. The stand-ins use DEVICE_NAME,
   whose checksum is a51f. */
static const char g_library_text[] = "a text of the library's that is no line at all, however long it goes on\0"
	"03000000341200001100000011010000,A Joystick Pad,a:b1,b:b2,x:b0,y:b3,back:b8,start:b9,leftshoulder:b4,rightshoulder:b5,"
	"lefttrigger:b6,righttrigger:b7,leftstick:b10,rightstick:b11," LIBRARY_STICKS "\0"
	"03000000341200001100000011010000,Another Name,crc:a51e,a:b9,b:b8," LIBRARY_STICKS "\0"
	"03000000341200001200000011010000,A Pad,crc:a51f,a:b2,b:b1,x:b3,y:b0,lefttrigger:b4,righttrigger:b5,leftshoulder:b6,rightshoulder:b7,"
	LIBRARY_STICKS "\0"
	"03000000341200001200000011010000,Any Other Name,a:b9,b:b8," LIBRARY_STICKS "\0"
	"03000000341200001300000011010000,A Switch Pad,a:b1,b:b2,x:b3,y:b0," LIBRARY_STICKS "hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,\0"
	"03000000341200001300000011010000,A Switch Pad,a:b2,b:b1,x:b0,y:b3," LIBRARY_STICKS "hint:SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,\0"
	"another text";
/* what must not be read: another library's text, and what the library keeps
   where it writes */
static const char g_other_text[] = "03000000341200001100000011010000,Wrong,a:b9,b:b8," LIBRARY_STICKS "\0"
	"03000000341200000400000011010000,Wrong,a:b0,b:b1," LIBRARY_STICKS;

/* What dl_iterate_phdr hands out, laid out as in the C library. library_part
   is its ElfW(Phdr), and library is the start of its struct dl_phdr_info. The
   fields have to keep their order and size. host_word is the C library's
   word, whose addresses are the host's: on a 64-bit one longer than this
   test's own */
#ifdef PORT_ARM64_32
typedef unsigned long long host_word;
#else
typedef unsigned host_word;
#endif

struct library_part
{
	unsigned kind;
#ifdef PORT_ARM64_32
	unsigned flags;
#endif
	host_word offset, place, unused_place, length, room;
#ifndef PORT_ARM64_32
	unsigned flags;
#endif
	host_word step;
};
struct library
{
	host_word base, name, parts;
	unsigned short count;
};

/* ELF program header values for a loadable segment and its permissions. */
enum { PT_LOAD = 1, PF_W = 2, PF_R = 4 };

static library_part part_of(const char *text, unsigned length, unsigned flags)
{
	library_part part;
	test_fill(&part, 0, sizeof(part));
	part.kind = PT_LOAD;
	part.flags = flags;
	part.place = (unsigned)text;
	part.length = part.room = length;
	return part;
}

static bool g_library_open;

extern "C" void *__cdecl __wrap_dlopen(const char *name, int)
{
	g_library_open = test_same(name, LIBRARY_FILE);
	return g_library_open ? &g_library_open : 0;
}

extern "C" int __cdecl __wrap_dl_iterate_phdr(int (__cdecl *tell)(library *, unsigned long, void *), void *data)
{
	const library_part parts[2] = {part_of(g_other_text, sizeof(g_other_text), PF_R | PF_W),
		part_of(g_library_text, sizeof(g_library_text), PF_R)};
	const library_part other = part_of(g_other_text, sizeof(g_other_text), PF_R);
	library unrelated_library = {0, (unsigned)"/usr/lib/libother.so.1", (unsigned)&other, 1};
	library sdl_library = {0, (unsigned)"/usr/lib/libSDL3.so.0", (unsigned)parts, 2};
	return tell(&unrelated_library, sizeof(unrelated_library), data) ||
		tell(&sdl_library, sizeof(sdl_library), data);
}

/* ---- the checks ---- */

static const char *const g_call = "port_evdev_attach";

/* the first of the stand-ins is the one plugged in by its stream */
static stand_in *const g_pad = &g_stand_ins[0];

static HANDLE connect_and_open_pad(const kind *k)
{
	DWORD in, out;
	if (plug_in(g_pad, k) != 0)
		return NULL;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out);
	return XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
}

static void disconnect_and_wait_for_change(HANDLE game)
{
	DWORD in = 0, out = 0;
	XInputClose(game);
	pull_out(g_pad);
	long i = 0;
	for (; i < DEFAULT_MAX_READS && !XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out); i++)
		Sleep(PAD_POLL_MS);
	TEST_CHECK("XGetDeviceChanges", "unplugging the pad removes it from the first port",
		i < DEFAULT_MAX_READS && !in && out == 1);
}

/* Sends the device's first axis report. The axis whose code is held
   is at its minimum. All other axes are at rest. Pass -1 to leave
   every axis at rest. */
static void first_axis_report(const kind *k, int held)
{
	for (unsigned i = 0; i < sizeof(k->axes) / sizeof(k->axes[0]); i++)
		if (k->axes[i].most > k->axes[i].least)
			event(g_pad, EV_ABS, k->axes[i].code, k->axes[i].code == held ? k->axes[i].least : k->axes[i].rest);
	event(g_pad, EV_SYN, 0, 0);
}

/* Returns what the game is to have of a key of the pad's, or 0 for a key that the table has nothing on. */
static const act *act_of_key(const kind *k, int code)
{
	for (const act *one = k->acts; one < k->acts + MAX_ACTS && one->type; one++)
		if (one->type == EV_KEY && one->code == code)
			return one;
	return 0;
}

/* Checks a kind of pad: silent, with a button pressed, at rest and with each listed action.
   If the minimum of ABS_X is zero, it also checks a stick held as the pad first speaks. */
static void check_kind(const kind *k)
{
	enum { minimum_actions_per_pad = 11 };
	char what[200];
	int count;
	HANDLE game = connect_and_open_pad(k);
	snprintf(what, sizeof(what), "%s: nothing is pushed or pressed before the pad has said anything", k->name);
	TEST_CHECK(g_call, what, game && stays(game, 0));
	/* Wait for the press or a timeout before releasing the button. Before the press arrives the game still
	   has the pad at rest, and the check for rest after the button would pass too soon. */
	report(g_pad, EV_KEY, k->keys[0], 1);
	const bool pressed_alone = wait_for_act(game, act_of_key(k, k->keys[0]));
	snprintf(what, sizeof(what), "%s: its first button is what the table says, and nothing else with it", k->name);
	TEST_CHECK(g_call, what, pressed_alone);
	report(g_pad, EV_KEY, k->keys[0], 0);
	snprintf(what, sizeof(what), "%s: nor after a button, with no word on the sticks yet", k->name);
	TEST_CHECK(g_call, what, pressed_alone && wait_for_act(game, 0) && stays(game, 0));
	first_axis_report(k, -1);
	snprintf(what, sizeof(what), "%s: nor when it has said that all is at rest", k->name);
	TEST_CHECK(g_call, what, stays(game, 0));
	const int wrong = wrong_acts(g_pad, game, &count);
	snprintf(what, sizeof(what), "%s: each button, stick and trigger is the game's at the same place, and nothing else with it", k->name);
	TEST_CHECK(g_call, what, !wrong && count >= minimum_actions_per_pad);
	disconnect_and_wait_for_change(game);

	/* Check that the game sees a stick held all the way left in the first
	   report. Its value is zero, the same as the kernel's initial value.
	   The stand-in sends the rest of the report but skips this unchanged
	   axis, just as the kernel does. */
	if (axis_of(k, ABS_X)->least != 0)
		return;
	static const act left = {LEFT_X, -1, EV_ABS, ABS_X, 0};
	game = connect_and_open_pad(k);
	first_axis_report(k, ABS_X);
	snprintf(what, sizeof(what), "%s: a stick held to its first end as the pad first speaks is pushed", k->name);
	TEST_CHECK(g_call, what, game && wait_for_act(game, &left) && stays(game, &left));
	disconnect_and_wait_for_change(game);
}

/* Lays the last four kinds of pads into the folder that is searched. */
static void lay_down_searched_pads(const char *root)
{
	char folder[300];
	snprintf(folder, sizeof(folder), "%s/input", root);
	mkdir(folder, 0755);
	setenv("HALO2_PORT_INPUT_DIR", folder, 1);
	for (int i = 0; i < SEARCHED; i++)
		lay_down(&g_stand_ins[1 + i], &g_kinds[PLUGGED + i], folder, i);
}

int main()
{
	DWORD in = 0, out = 0, all = 0;
	test_own_root();
	setenv("HALO2_PORT_GAMEPAD_MAP", g_line, 1);
	setenv("HALO2_PORT_WINDOW_LIBRARY", LIBRARY_FILE, 1);
	lay_down_searched_pads(getenv("HALO2_PORT_ROOT"));
	setenv("HALO2_PORT_GAMEPADS", "0", 1); /* (none is searched for yet) */
#ifdef HOST_IOCTL
	for (int i = 0; i < PLUGGED; i++)
		check_kind(&g_kinds[i]);
#else
	TEST_CHECK(g_call, "test.py names the backend's ioctl (HOST_IOCTL), so the stand-ins answer", false);
#endif
	setenv("HALO2_PORT_GAMEPADS", "", 1);
	XInitDevices(0, NULL);
	for (long i = 0; i < 2000; i++) /* allow about two seconds for searches */
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &in, &out))
			all |= in;
		Sleep(1);
	}
	TEST_CHECK(g_call, "of a keyboard and a remote control that have a pad's button, a joystick with no line, and a small pad with a direction "
		"pad alone, the pad plays", all == 1);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
