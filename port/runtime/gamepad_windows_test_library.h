/* port/runtime/gamepad_windows_test_library.h

   This library stands in for the Windows gamepad calls in
   gamepad_windows_test.cpp. It answers from records the test sets.
   It has no C library and no entry point. The comment above each stand-in
   begins with the Windows call that test.py exports it as.

   Start with port_fake_get_state for XInput or port_fake_joy_caps for
   joysticks. For pads that send reports, start with port_fake_devices
   to see which pads the test can list. Follow port_fake_open,
   port_fake_read and port_fake_write. The Switch helpers above those
   calls handle both Pro Controllers and Joy-Con.

   The library checks motor and startup reports against the pad's format.
   It checks the report number, length, required bytes and checksum or
   sequence number. It also checks that the report leaves the rest of
   the pad alone. A bad report increments wrong but the write succeeds.
   The library skips these checks for refused or pending PlayStation writes. */

/* ---- the gamepad library ---- */

/* the state (XINPUT_STATE) and the motor speeds (XINPUT_VIBRATION) as the system's
   library lays them out */
struct fake_state
{
	unsigned long packet;
	unsigned short buttons;
	unsigned char left_trigger;
	unsigned char right_trigger;
	short left_x;
	short left_y;
	short right_x;
	short right_y;
};

struct fake_motors
{
	unsigned short left;
	unsigned short right;
};

/* ERROR_DEVICE_NOT_CONNECTED: the system library's answer for a number with no gamepad */
#define FAKE_NOT_CONNECTED 1167

extern "C" {

fake_gamepad port_fake_gamepads[4];
/* The tests that check the final motor stop set this hook. The library
   calls it after recording both motor speeds. */
void (__cdecl *port_fake_motor_hook)(unsigned long number, unsigned short left, unsigned short right);
/* The "taps" test sets this hook to delay the library's calls. The library calls it before
   it answers. CALL is 0 for a read of an empty slot, 1 for a motor write and 2 for a read
   of a connected pad. */
void (__cdecl *port_fake_slow_hook)(int call);

/* XInputGetState: a gamepad's buttons and sticks */
unsigned long __stdcall port_fake_get_state(unsigned long number, fake_state *state)
{
	if (number >= 4)
		return FAKE_NOT_CONNECTED;
	fake_gamepad &pad = port_fake_gamepads[number];
	__atomic_add_fetch(&pad.state_calls, 1, __ATOMIC_SEQ_CST);
	if (!pad.plugged_in)
	{
		if (port_fake_slow_hook)
			port_fake_slow_hook(0);
		return FAKE_NOT_CONNECTED;
	}
	if (port_fake_slow_hook)
		port_fake_slow_hook(2);
	/* the packet number never changes: the backend must not need it */
	state->packet = 0;
	state->buttons = pad.buttons;
	state->left_trigger = pad.left_trigger;
	state->right_trigger = pad.right_trigger;
	state->left_x = pad.left_x;
	state->left_y = pad.left_y;
	state->right_x = pad.right_x;
	state->right_y = pad.right_y;
	return 0;
}

/* XInputSetState: the speeds of a gamepad's two motors */
unsigned long __stdcall port_fake_set_motors(unsigned long number, fake_motors *motors)
{
	if (number >= 4 || !port_fake_gamepads[number].plugged_in)
		return FAKE_NOT_CONNECTED;
	fake_gamepad &pad = port_fake_gamepads[number];
	if (port_fake_slow_hook)
		port_fake_slow_hook(1);
	pad.motor_left = motors->left;
	pad.motor_right = motors->right;
	__atomic_add_fetch(&pad.motor_calls, 1, __ATOMIC_SEQ_CST);
	if (port_fake_motor_hook)
		port_fake_motor_hook(number, motors->left, motors->right);
	return 0;
}

/* port_fake_listed selects groups of devices by their FAKE_LIST_ bits.
   port_fake_keyboards counts the extra keyboards at the front of the list. */
long port_fake_listed;
long port_fake_keyboards;
#define FAKE_FIRST_REPORT_PAD 8 /* The first row of each group in port_fake_devices below. Change these when a row is added before one. */
#define FAKE_FIRST_SWITCH 12
#define FAKE_FIRST_HALF 17
fake_report_pad port_fake_report_pads[FAKE_REPORT_PADS];
fake_switch_pad port_fake_switch_pads[FAKE_SWITCH_PADS];
/* set by the test in its "playstation-crash" way: called after each
   PlayStation motor write that succeeds without waiting */
void (__cdecl *port_fake_report_motor_hook)(int pad, int strong, int weak);
/* and in its "switch-crash" way: after each report a Switch pad was sent */
void (__cdecl *port_fake_switch_hook)(int pad);
/* the test's wait of a moment (this library has no calls of its own) */
void (__cdecl *port_fake_wait_hook)(int closing);
/* what the test does while a pad is being opened */
void (__cdecl *port_fake_open_hook)(void);

struct fake_device
{
	long part;                        /* the FAKE_LIST_ bit that puts it into the list */
	unsigned long kind, maker, model; /* 0 a mouse, 2 a device that sends reports; its maker's number and its own */
	unsigned short page, use;         /* what it is by the HID usage tables: page 1 with 4 a joystick, with 5 a gamepad */
	const char *name;
};

static const fake_device port_fake_devices[] = {
	{FAKE_LIST_MIXED, 0, 0, 0, 0, 0, "\\\\?\\HID#VID_1234&PID_0001#1"},
	{FAKE_LIST_MIXED, 2, 0x1234, 0x0002, 12, 1, "\\\\?\\HID#VID_1234&PID_0002#2"},
	{FAKE_LIST_MIXED, 2, 0x045e, 0x028e, 1, 5, "\\\\?\\HID#VID_045E&PID_028E&IG_00#3"},
	{FAKE_LIST_MIXED, 2, 0x1234, 0x0003, 1, 5, "\\\\?\\HID#VID_1234&PID_0003&MI_03#4"},
	{FAKE_LIST_MIXED, 2, 0x1234, 0x0004, 1, 4, "\\\\?\\HID#VID_1234&PID_0004#5"},
	{FAKE_LIST_MIXED, 2, 0x1234, 0x0003, 1, 5, "\\\\?\\HID#VID_1234&PID_0003&MI_03#6"},
	{FAKE_LIST_DUALSENSE, 2, 0x054c, 0x0ce6, 1, 5, "\\\\?\\HID#VID_054C&PID_0CE6&MI_03#7"},
	{FAKE_LIST_SWITCH, 2, 0x057e, 0x2009, 1, 4, "\\\\?\\HID#VID_057E&PID_2009#8"},
	{FAKE_LIST_REPORT_1, 2, 0x054c, 0x0ce6, 1, 5, "\\\\?\\HID#VID_054C&PID_0CE6&MI_03#9"},
	{FAKE_LIST_REPORT_2, 2, 0x054c, 0x0ce6, 1, 5, "\\\\?\\HID#VID_054C&PID_0CE6&MI_03#10"},
	{FAKE_LIST_REPORT_3, 2, 0x054c, 0x09cc, 1, 5, "\\\\?\\HID#VID_054C&PID_09CC&MI_03#11"},
	{FAKE_LIST_REPORT_4, 2, 0x054c, 0x0ba0, 1, 5, "\\\\?\\HID#VID_054C&PID_0BA0&MI_03#12"},
	{FAKE_LIST_SWITCH_1, 2, 0x057e, 0x2009, 1, 4, "\\\\?\\HID#VID_057E&PID_2009#13"},
	{FAKE_LIST_SWITCH_2, 2, 0x057e, 0x2009, 1, 4, "\\\\?\\HID#VID_057E&PID_2009#14"},
	{FAKE_LIST_OTHER_MAKERS, 2, 0x0f0d, 0x0066, 1, 5, "\\\\?\\HID#VID_0F0D&PID_0066#15"},
	{FAKE_LIST_OTHER_MAKERS, 2, 0x0f0d, 0x0067, 1, 5, "\\\\?\\HID#VID_0F0D&PID_0067#16"},
	{FAKE_LIST_OTHER_MAKERS, 2, 0x1234, 0x0005, 1, 4, "\\\\?\\HID#VID_1234&PID_0005#17"},
	{FAKE_LIST_HALF_1, 2, 0x057e, 0x2006, 1, 5, "\\\\?\\HID#VID_057E&PID_2006#18"},
	{FAKE_LIST_HALF_1 << 1, 2, 0x057e, 0x2007, 1, 5, "\\\\?\\HID#VID_057E&PID_2007#19"},
	{FAKE_LIST_HALF_1 << 2, 2, 0x057e, 0x2006, 1, 5, "\\\\?\\HID#VID_057E&PID_2006#20"},
	{FAKE_LIST_HALF_1 << 3, 2, 0x057e, 0x2007, 1, 5, "\\\\?\\HID#VID_057E&PID_2007#21"},
	{FAKE_LIST_HALF_1 << 4, 2, 0x057e, 0x200e, 1, 5, "\\\\?\\HID#VID_057E&PID_200E&MI_00#22"},
	{FAKE_LIST_HALF_1 << 5, 2, 0x057e, 0x200e, 1, 5, "\\\\?\\HID#VID_057E&PID_200E&MI_01#23"},
	{FAKE_LIST_TWO_STICKS, 2, 0x046d, 0xc216, 1, 4, "\\\\?\\HID#VID_046D&PID_C216#24"},
	{FAKE_LIST_TWO_STICKS, 2, 0x20d6, 0xa711, 1, 5, "\\\\?\\HID#VID_20D6&PID_A711#25"},
	{FAKE_LIST_TWO_STICKS, 2, 0x2563, 0x0575, 1, 5, "\\\\?\\HID#VID_2563&PID_0575#26"},
	{FAKE_LIST_TWO_STICKS, 2, 0x146b, 0x0c01, 1, 5, "\\\\?\\HID#VID_146B&PID_0C01#27"},
	{FAKE_LIST_TWO_STICKS, 2, 0x0810, 0x0001, 1, 4, "\\\\?\\HID#VID_0810&PID_0001#28"},
	{FAKE_LIST_TWO_STICKS, 2, 0x0925, 0x8866, 1, 4, "\\\\?\\HID#VID_0925&PID_8866#29"},
	{FAKE_LIST_TWO_STICKS, 2, 0x2dc8, 0x6002, 1, 5, "\\\\?\\HID#VID_2DC8&PID_6002#30"},
	{FAKE_LIST_TWO_STICKS, 2, 0x1234, 0x0006, 1, 5, "\\\\?\\HID#VID_1234&PID_0006#31"},
	{FAKE_LIST_TWO_STICKS, 2, 0x1234, 0x0007, 1, 4, "\\\\?\\HID#VID_1234&PID_0007#32"},
	{FAKE_LIST_TWO_STICKS, 2, 0x1234, 0x0008, 1, 5, "\\\\?\\HID#VID_1234&PID_0008#33"},
};

/* ---- the joystick calls ---- */

fake_joypad port_fake_joypads[16];
long port_fake_anew; /* how often the program had the system look again */

/* Windows requires this size independently of the stand-in's layout. */
enum { JOYCAPSA_BYTES = 404 };
struct fake_joy_caps
{
	unsigned short maker, model;
	char name[32];
	unsigned int ends[6], buttons, period[2], more_ends[6], has, counts[3];
	char texts[292];
};

/* joyGetDevCapsA: what a joystick is and has. 165 is JOYERR_PARMS */
unsigned int __stdcall port_fake_joy_caps(unsigned long id, fake_joy_caps *caps, unsigned int size)
{
	if (id < 16 && port_fake_joypads[id].checking)
	{
		port_fake_joypads[id].checking = 2;
		while (port_fake_joypads[id].checking)
			port_fake_wait_hook(0);
	}
	if (id >= 16 || !port_fake_joypads[id].plugged_in || size != sizeof(*caps) || size != JOYCAPSA_BYTES)
		return 165;
	caps->maker = port_fake_joypads[id].maker;
	caps->model = port_fake_joypads[id].model;
	for (int i = 0; i < 6; i++)
		caps->ends[i] = caps->more_ends[i] = i & 1 ? 65535 : 0;
	caps->has = port_fake_joypads[id].has;
	caps->buttons = port_fake_joypads[id].count;
	return 0;
}

/* joyGetPosEx: a joystick's axes, buttons and direction. STATE is a JOYINFOEX of 13
   numbers: its size first, then what is asked for (0x80 is JOY_RETURNBUTTONS). 165 is
   JOYERR_PARMS, 167 JOYERR_UNPLUGGED */
unsigned int __stdcall port_fake_joy_state(unsigned int id, unsigned long *state)
{
	if (id >= 16 || state[0] != 52 || !(state[1] & 0x80))
		return 165;
	fake_joypad &pad = port_fake_joypads[id];
	__atomic_add_fetch(&pad.state_calls, 1, __ATOMIC_SEQ_CST);
	if (!pad.plugged_in)
		return 167;
	for (int i = 0; i < 6; i++)
		state[2 + i] = pad.axis[i];
	state[8] = pad.buttons;
	state[10] = pad.direction;
	return 0;
}

/* joyConfigChanged: the system looks for its joysticks again */
unsigned int __stdcall port_fake_joy_anew(unsigned long flags)
{
	port_fake_anew++;
	return flags ? 165 : 0;
}

/* The library's handles are plain numbers: a base plus an index. The first base takes a
   device's index in port_fake_devices. The others take a pad's index, for reading, writing
   and describing its reports. The calls compare a handle with the bases, so keep their order. */
#define FAKE_DEVICE_BASE ((unsigned long)0x100)
#define FAKE_OPEN ((unsigned long)0x200)
#define FAKE_OPEN_OUT ((unsigned long)0x280) /* for writing */
#define FAKE_PREPARSED ((unsigned long)0x300)
#define FAKE_SWITCH ((unsigned long)0x400)
#define FAKE_SWITCH_OUT ((unsigned long)0x480)
#define FAKE_SWITCH_PREPARSED ((unsigned long)0x500)

/* RAWINPUTDEVICELIST */
struct fake_listed
{
	void *device;
	unsigned long kind;
};

/* GetRawInputDeviceList: every input device, the keyboards first */
unsigned int __stdcall port_fake_device_list(fake_listed *list, unsigned int *count, unsigned int size)
{
	const unsigned int all = sizeof(port_fake_devices) / sizeof(port_fake_devices[0]);
	const long listed = __atomic_load_n(&port_fake_listed, __ATOMIC_SEQ_CST);
	unsigned int have = (unsigned int)port_fake_keyboards, put = 0;
	for (unsigned int i = 0; i < all; i++)
		have += (port_fake_devices[i].part & listed) != 0;
	if (size != sizeof(fake_listed) || (list && *count < have))
	{
		*count = have;
		return (unsigned int)-1;
	}
	while (list && put < (unsigned int)port_fake_keyboards)
	{
		list[put].device = 0;
		list[put++].kind = 1;
	}
	for (unsigned int i = 0; list && i < all; i++)
	{
		if (!(port_fake_devices[i].part & listed))
			continue;
		list[put].device = (void *)(FAKE_DEVICE_BASE + i);
		list[put++].kind = port_fake_devices[i].kind;
	}
	*count = have;
	return list ? have : 0;
}

/* GetRawInputDeviceInfoA: a device's name (0x20000007, RIDI_DEVICENAME) or what it is
   (0x2000000b, RIDI_DEVICEINFO, in a RID_DEVICE_INFO of 32 bytes) */
unsigned int __stdcall port_fake_device_info(void *device, unsigned int what, void *data, unsigned int *size)
{
	const fake_device &one = port_fake_devices[(unsigned long)device - FAKE_DEVICE_BASE];
	if (what == 0x20000007) /* its name */
	{
		unsigned int length = 0;
		while (one.name[length])
			length++;
		if (*size < length + 1)
			return (unsigned int)-1;
		for (unsigned int i = 0; i <= length; i++)
			((char *)data)[i] = one.name[i];
		return length + 1;
	}
	unsigned long *told = (unsigned long *)data;
	if (what != 0x2000000b || *size < 32 || told[0] != 32)
		return (unsigned int)-1;
	told[1] = one.kind;
	told[2] = one.maker;
	told[3] = one.model;
	told[4] = 0x100;
	told[5] = (unsigned long)one.use << 16 | one.page;
	return 32;
}

/* A pad's path opens like a file. A read waits for its next report.

   The test stores PlayStation input in the wired format. Report number 1
   comes first, then four stick values, two triggers and a count. The next
   byte holds the direction in its low four bits. The buttons start at bit 4. */

/* Maximum input and output report lengths in bytes. The system asks for
   buffers of these sizes even when the pad sends a shorter report.
   Indices 0 and 1 are PlayStation 5 pads, 2 and 3 are PlayStation 4 devices. */
static unsigned long fake_length(int pad)
{
	return !port_fake_report_pads[pad].wireless ? 64 : pad >= 2 ? 547 : 78;
}

static unsigned long fake_out_length(int pad)
{
	return port_fake_report_pads[pad].wireless ? 547 : pad >= 2 ? 32 : 48;
}

static bool fake_same_path(const unsigned short *path, const char *name)
{
	int k = 0;
	while (name[k] && path[k] == (unsigned char)name[k])
		k++;
	return !name[k] && !path[k];
}

/* Sets the calling thread's last error, as a failed system call does. Returns 0 for the
   caller to return. The error is at 0x34 in the thread information block. */
static int fake_fails(unsigned long error)
{
	__asm__ volatile("movl %0, %%fs:0x34" : : "r"(error));
	return 0;
}

/* ---- the Switch Pro Controllers, and the gamepads in two halves ---- */

/* Report numbers. An order is a command to the pad, such as to light its lamps, in report
   0x01. The command byte follows the motor bytes (FAKE_DEVICE_INFO and the other commands
   in gamepad_windows_test_pads.h). */
enum
{
	FAKE_ORDER_REPORT = 0x01, FAKE_MOTOR_REPORT = 0x10, FAKE_REPLY_REPORT = 0x21,
	FAKE_FULL_REPORT = 0x30, FAKE_SHORT_REPORT = 0x3f,
	FAKE_CABLE_REPORT = 0x80, FAKE_CABLE_REPLY = 0x81
};

/* The input buffer must fit the longest report the device describes. */
static unsigned short fake_switch_input_size(const fake_switch_pad &pad)
{
	return pad.wireless ? 362 : 64;
}

/* Full reports, command replies and writes use the same length in bytes. */
static unsigned short fake_switch_report_length(const fake_switch_pad &pad)
{
	return pad.wireless ? 49 : 64;
}

/* Fills the state shared by full reports and command replies after the
   report number. It writes the read count, status, buttons and sticks.
   For a Joy-Con it clears the other side's button byte and stick values. */
static void fake_switch_state(const fake_switch_pad &pad, volatile unsigned char *to)
{
	to[1] = (unsigned char)pad.reads;
	to[2] = 0x8e;
	to[3] = pad.device_type == 1 ? 0 : pad.keys[0];
	/* (minus, the left stick and the picture key are the left half's; plus, the right stick and home the right one's) */
	to[4] = pad.keys[1] & (pad.device_type == 1 ? 0x29 : pad.device_type == 2 ? 0x16 : 0xff);
	to[5] = pad.device_type == 2 ? 0 : pad.keys[2];
	for (int i = 0; i < 2; i++)
	{
		if (pad.device_type == 2 - i)
		{
			to[6 + 3 * i] = to[7 + 3 * i] = to[8 + 3 * i] = 0;
			continue;
		}
		const unsigned x = pad.place[2 * i], y = pad.place[2 * i + 1];
		to[6 + 3 * i] = (unsigned char)x;
		to[7 + 3 * i] = (unsigned char)(x >> 8 | (y & 15) << 4);
		to[8 + 3 * i] = (unsigned char)(y >> 4);
	}
}

/* Queues the pad's reply to an order for the next read. It includes
   the pad's state, a success bit, the order number and any extra data. */
static void fake_switch_answers(fake_switch_pad &pad, unsigned char order,
	const volatile unsigned char *more, int size, bool done = true)
{
	for (unsigned i = 0; i < sizeof(pad.answers); i++)
		pad.answers[i] = 0;
	pad.answers[0] = FAKE_REPLY_REPORT;
	fake_switch_state(pad, pad.answers);
	pad.answers[13] = done ? 0x80 : 0;
	pad.answers[14] = order;
	for (int i = 0; i < size; i++)
		pad.answers[15 + i] = more[i];
	__atomic_store_n(&pad.answer, 1, __ATOMIC_SEQ_CST);
}

/* Decodes one motor's strength as a step from 0 to 100. Returns -1 if
   the encoding is invalid or the two pitches disagree in strength.
   Byte 0 is zero. Byte 1 holds twice the step plus 1. For the other
   pitch, bytes 2 and 3 start at 0x40 each. The high bit of byte 2
   holds the low bit of the step. Byte 3 adds half the step, rounded down. */
static long fake_switch_motor(const unsigned char *side)
{
	const long step = (side[1] - 1) / 2, low = (long)side[2] << 8 | side[3];
	return side[0] == 0 && side[1] % 2 == 1 && step <= 100 && low == (step % 2 ? 0xc040 : 0x4040) + step / 2 ? step : -1;
}

/* Checks a wired startup command. Returns true for a greeting (2),
   a speed change (3) after a greeting, or a request to stay on the
   cable (4) after at least two greetings. A wireless pad fails the check.
   Unless the pad is mute, it counts each command and queues a reply
   for all but the request to stay on the cable. With leaves set, that
   request also makes the pad mute and quiet, like a half that is taken
   out of the grip. */
static bool fake_switch_cable_word(fake_switch_pad &pad, unsigned char word)
{
	const bool right = !pad.wireless && word >= 2 && word <= 4 && (word == 2 || pad.greeted) && (word != 4 || pad.greeted >= 2);
	if (pad.mute)
		return right;
	pad.greeted += word == 2;
	pad.line += word == 3;
	pad.stays += word == 4;
	if (word == 4 && pad.leaves)
		pad.mute = pad.quiet = 1;
	if (word != 4)
	{
		pad.answers[0] = FAKE_CABLE_REPLY;
		pad.answers[1] = word;
		__atomic_store_n(&pad.answer, 1, __ATOMIC_SEQ_CST);
	}
	return right;
}

/* Handles a request for stick calibration data. Returns true if the
   address and length match either the factory or the player record.
   Unless the pad is mute, the reply repeats the address and length
   before the calibration bytes. */
static bool fake_switch_measure(fake_switch_pad &pad, const unsigned char *order)
{
	const unsigned long at = order[1] | order[2] << 8 | (unsigned long)order[3] << 16 | (unsigned long)order[4] << 24;
	const bool makers = at == 0x603d && order[5] == 18, players = at == 0x8010 && order[5] == 22;
	unsigned char more[27];
	for (int i = 0; i < 5; i++)
		more[i] = order[1 + i];
	for (int i = 0; i < 22; i++)
		more[5 + i] = players ? pad.players[i] : i < 18 ? pad.makers[i] : 0;
	if (!pad.mute)
		fake_switch_answers(pad, FAKE_READ_CALIBRATION, more, 5 + order[5]);
	return makers || players;
}

/* Return true if the command and its argument are valid for this pad. */
static bool fake_switch_valid_order(const fake_switch_pad &pad, unsigned char order, unsigned char what)
{
	switch (order)
	{
	case FAKE_DEVICE_INFO:
		return what == 0 && ((!pad.wireless && &pad < port_fake_switch_pads + FAKE_HALF_LEFT) ||
			&pad >= port_fake_switch_pads + FAKE_GRIP_SIDE);
	case FAKE_ENABLE_MOTORS:
		return what == 1;
	case FAKE_SET_LAMPS:
		return what == 1 || what == 3 || what == 7 || what == 15;
	case FAKE_INPUT_MODE:
		return what == FAKE_FULL_REPORT || (what == FAKE_SHORT_REPORT && pad.wireless);
	default:
		return false;
	}
}

/* Checks an order and its argument and simulates the pad's response.
   The grip reports its half's type. A wired Pro pad gives its address
   in the next six bytes after the type and the following byte.
   Returns whether the order is valid even if the pad ignores or rejects it. */
static bool fake_switch_order(fake_switch_pad &pad, unsigned char order, unsigned char what)
{
	const unsigned char device_info[12] = {3, 0x48, (unsigned char)pad.device_type, 2, 2, 0, 0x5e, 0x10, 0, 1, 1, 1};
	const bool right = fake_switch_valid_order(pad, order, what);
	if (pad.mute)
		return right;
	if (pad.reject == order)
	{
		pad.reject = 0;
		fake_switch_answers(pad, order, 0, 0, false);
		return right;
	}
	pad.motors_on |= order == FAKE_ENABLE_MOTORS;
	if (order == FAKE_SET_LAMPS)
		pad.lamps = what;
	if (order == FAKE_INPUT_MODE)
		pad.full = what == FAKE_FULL_REPORT;
	pad.shortened += order == FAKE_INPUT_MODE && what == FAKE_SHORT_REPORT;
	fake_switch_answers(pad, order, device_info, order == FAKE_DEVICE_INFO ? sizeof(device_info) : 0);
	return right;
}

/* Checks a report sent to Switch pad WHICH and has the pad act on it.
   Returns 0 with the error 31 (ERROR_GEN_FAILURE) if the pad is not there,
   and otherwise 1. A bad report counts in wrong. The local variable used is
   the length of what the report holds. All remaining bytes must be zero. */
static int fake_switch_write(int which, const unsigned char *data, unsigned long size)
{
	fake_switch_pad &pad = port_fake_switch_pads[which];
	if (!pad.here)
		return fake_fails(31);
	__atomic_add_fetch(&pad.writes, 1, __ATOMIC_SEQ_CST);
	bool right = size == fake_switch_report_length(pad);
	int used = 2;
	if (data[0] == FAKE_CABLE_REPORT)
		right = fake_switch_cable_word(pad, data[1]) && right;
	else
	{
		const long left_step = fake_switch_motor(data + 2), right_step = fake_switch_motor(data + 6);
		right = right && (data[0] == FAKE_ORDER_REPORT || data[0] == FAKE_MOTOR_REPORT) &&
			data[1] == (pad.turn & 15) && left_step >= 0 && right_step >= 0 &&
			(pad.wireless || pad.stays || pad.full);
		pad.turn++;
		pad.left_step = left_step;
		pad.right_step = right_step;
		used = 10;
		if (data[0] == FAKE_MOTOR_REPORT)
		{
			pad.motor_reports++;
			pad.stop_reports = left_step || right_step ? 0 : pad.stop_reports + 1;
		}
		else if (data[0] == FAKE_ORDER_REPORT)
		{
			const unsigned char order = data[10];
			(order == FAKE_SET_LAMPS ? pad.lamp_orders : pad.asked)++;
			if (order == FAKE_READ_CALIBRATION)
			{
				used = 16;
				right = fake_switch_measure(pad, data + 10) && right;
			}
			else
			{
				used = 12;
				right = fake_switch_order(pad, order, data[11]) && right;
			}
		}
	}
	for (unsigned long i = used; right && i < size; i++)
		right = data[i] == 0;
	if (!right)
		__atomic_add_fetch(&pad.wrong, 1, __ATOMIC_SEQ_CST);
	if (port_fake_switch_hook)
		port_fake_switch_hook(which);
	return 1;
}

/* Builds a short report from the pad's buttons, direction pad and sticks.
   Each stick axis uses 16 bits. Down is positive.
   The first eight entries in numbers map the bits of keys[0] to button
   masks in report[1]. The next eight map the bits of keys[2]. A zero
   leaves that bit out. On a whole pad report[2] takes the low six bits
   of keys[1] with the two stick presses exchanged.
   The low four bits of keys[2] index ways, which
   gives the direction clockwise from up, or 8 for no direction.
   A single half acts like a small pad held sideways. It has four buttons
   and two more on its edge. Its stick values stay at center. */
static void fake_switch_short(const fake_switch_pad &pad, unsigned char *report)
{
	static const unsigned char numbers[16] = {4, 8, 1, 2, 0, 0, 0x20, 0x80, 0, 0, 0, 0, 0, 0, 0x10, 0x40};
	static const unsigned char ways[16] = {8, 4, 0, 8, 2, 3, 1, 8, 6, 5, 7, 8, 8, 8, 8, 8};
	report[0] = FAKE_SHORT_REPORT;
	if (pad.device_type)
	{
		report[1] = pad.keys[pad.device_type == 1 ? 2 : 0] & 0x3f;
		report[2] = pad.keys[1] & 0x3f;
		report[3] = 8;
		for (unsigned i = 4; i < sizeof(pad.sent); i++)
			report[i] = i & 1 ? 0x80 : 0;
		return;
	}
	report[1] = 0;
	for (int i = 0; i < 8; i++)
		report[1] |= (pad.keys[0] >> i & 1 ? numbers[i] : 0) | (pad.keys[2] >> i & 1 ? numbers[8 + i] : 0);
	report[2] = (unsigned char)((pad.keys[1] & 3) | (pad.keys[1] & 8) >> 1 | (pad.keys[1] & 4) << 1 | (pad.keys[1] & 0x30));
	report[3] = ways[pad.keys[2] & 15];
	for (int i = 0; i < 4; i++)
	{
		const unsigned value = (unsigned)pad.place[i] << 4, down = i & 1 ? 65535 - value : value;
		report[4 + 2 * i] = (unsigned char)down;
		report[5 + 2 * i] = (unsigned char)(down >> 8);
	}
}

/* Waits for the next report of Switch pad WHICH: a reply to an order first,
   then a full report, or a short one when a control has changed. Returns 0
   if the pad is gone or SIZE is not its input size, and otherwise 1. A quiet
   pad sends nothing. A wired pad waits until asked unless it already
   sends full reports. */
static int fake_switch_read(int which, unsigned char *to, unsigned long size, unsigned long *got)
{
	fake_switch_pad &pad = port_fake_switch_pads[which];
	__atomic_store_n(&pad.processed, pad.reads, __ATOMIC_RELEASE);
	for (;;)
	{
		port_fake_wait_hook(0);
		if (!pad.here || size != fake_switch_input_size(pad))
			return 0;
		if (pad.quiet)
			continue;
		if (__atomic_load_n(&pad.answer, __ATOMIC_SEQ_CST))
		{
			for (unsigned i = 0; i < sizeof(pad.answers); i++)
				to[i] = pad.answers[i];
			*got = fake_switch_report_length(pad);
			__atomic_store_n(&pad.answer, 0, __ATOMIC_SEQ_CST);
			return 1;
		}
		if (pad.full)
			break;
		if (!pad.wireless)
			continue; /* not a word before it is asked */
		unsigned char report[sizeof(pad.sent)];
		bool same = true;
		fake_switch_short(pad, report);
		for (unsigned i = 0; i < sizeof(pad.sent); i++)
			same = same && report[i] == pad.sent[i];
		if (same || !pad.sent[0])
		{
			/* Save the initial state. Short reports begin with the first change. */
			for (unsigned i = 0; i < sizeof(pad.sent); i++)
				pad.sent[i] = report[i];
			continue;
		}
		for (unsigned i = 0; i < sizeof(pad.sent); i++)
			to[i] = pad.sent[i] = report[i];
		*got = sizeof(pad.sent);
		__atomic_add_fetch(&pad.reads, 1, __ATOMIC_SEQ_CST);
		return 1;
	}
	*got = fake_switch_report_length(pad);
	to[0] = FAKE_FULL_REPORT;
	fake_switch_state(pad, to);
	__atomic_add_fetch(&pad.reads, 1, __ATOMIC_SEQ_CST);
	return 1;
}

/* ---- the calls ---- */

/* CreateFileW flags the stand-in expects from the report reader. */
enum
{
	FAKE_ACCESS_READ = 0x80000000ul, FAKE_ACCESS_WRITE = 0x40000000ul,
	FAKE_SHARE_READ_WRITE = 3, FAKE_OPEN_EXISTING = 3, FAKE_OVERLAPPED = 0x40000000ul
};

/* CreateFileW opens a shared handle for reading or writing a pad.
   Only writes may finish asynchronously. */
void *__stdcall port_fake_open(const unsigned short *path, unsigned long access, unsigned long share, void *, unsigned long how,
	unsigned long flags, void *)
{
	const bool out = access == FAKE_ACCESS_WRITE;
	if ((!out && access != FAKE_ACCESS_READ) || share != FAKE_SHARE_READ_WRITE || how != FAKE_OPEN_EXISTING ||
		flags != (out ? FAKE_OVERLAPPED : 0))
		return (void *)-1;
	for (int i = 0; i < FAKE_SWITCH_PADS; i++)
	{
		fake_switch_pad &pad = port_fake_switch_pads[i];
		const int device_index = i < FAKE_HALF_LEFT ? FAKE_FIRST_SWITCH + i : FAKE_FIRST_HALF + (i - FAKE_HALF_LEFT);
		if (!fake_same_path(path, port_fake_devices[device_index].name))
			continue;
		if (!pad.here || (out && pad.out_kept))
			return (void *)-1;
		if (!out && pad.opening)
		{
			pad.opening = 2;
			while (pad.opening)
				port_fake_wait_hook(0);
			return (void *)-1;
		}
		__atomic_add_fetch(out ? &pad.out_opened : &pad.opened, 1, __ATOMIC_SEQ_CST);
		return (void *)((out ? FAKE_SWITCH_OUT : FAKE_SWITCH) + i);
	}
	for (int i = 0; i < FAKE_REPORT_PADS; i++)
	{
		fake_report_pad &pad = port_fake_report_pads[i];
		if (!fake_same_path(path, port_fake_devices[FAKE_FIRST_REPORT_PAD + i].name))
			continue;
		if ((out ? pad.out_kept : pad.kept) || !pad.here)
			return (void *)-1;
		__atomic_add_fetch(out ? &pad.out_opened : &pad.opened, 1, __ATOMIC_SEQ_CST);
		return (void *)((out ? FAKE_OPEN_OUT : FAKE_OPEN) + i);
	}
	return (void *)-1;
}

/* CloseHandle counts the close of a read or write handle and returns 1.
   The system may take a while to close a handle. The pad must receive
   nothing during that time. */
int __stdcall port_fake_close(void *file)
{
	fake_switch_pad *const pad = (unsigned long)file >= FAKE_SWITCH ? &port_fake_switch_pads[(unsigned long)file & 15] : 0;
	for (int i = 0; i < 20; i++)
		port_fake_wait_hook(1);
	if (pad)
	{
		__atomic_add_fetch((unsigned long)file >= FAKE_SWITCH_OUT ? &pad->out_closed : &pad->closed, 1, __ATOMIC_SEQ_CST);
		return 1;
	}
	if ((unsigned long)file >= FAKE_OPEN_OUT)
	{
		__atomic_add_fetch(&port_fake_report_pads[(unsigned long)file - FAKE_OPEN_OUT].out_closed, 1, __ATOMIC_SEQ_CST);
		return 1;
	}
	__atomic_add_fetch(&port_fake_report_pads[(unsigned long)file - FAKE_OPEN].closed, 1, __ATOMIC_SEQ_CST);
	return 1;
}

/* ReadFile: waits for a pad's next report */
int __stdcall port_fake_read(void *file, void *data, unsigned long size, unsigned long *got, void *)
{
	if ((unsigned long)file >= FAKE_SWITCH)
		return fake_switch_read((int)((unsigned long)file - FAKE_SWITCH), (unsigned char *)data, size, got);
	const int which = (int)((unsigned long)file - FAKE_OPEN);
	fake_report_pad &pad = port_fake_report_pads[which];
	unsigned char *to = (unsigned char *)data;
	do
	{
		port_fake_wait_hook(0);
		if (!pad.here || size != fake_length(which))
			return 0;
		if (!pad.busy && pad.on_its_way)
		{
			/* it takes the report after all */
			unsigned long *const record = pad.on_its_way;
			pad.on_its_way = 0;
			__atomic_store_n(record, 0, __ATOMIC_SEQ_CST);
		}
	} while (pad.silent);
	if (pad.own_form)
	{
		/* Convert the wired report to the long wireless format. PlayStation 5
		   keeps the field order and adds one byte after the report number.
		   PlayStation 4 adds two and puts the buttons before the triggers. The bit
		   0x80 in its second byte says that it has controls and not sound alone. */
		*got = 78;
		to[0] = which >= 2 ? 0x11 : 0x31;
		if (which >= 2)
		{
			static const unsigned char wired_indices[] = {1, 2, 3, 4, 8, 9, 10, 5, 6};
			to[1] = pad.sound_only ? 0x40 : 0xc0;
			for (unsigned i = 0; i < sizeof(wired_indices); i++)
				to[3 + i] = pad.report[wired_indices[i]];
		}
		else
		{
			to[1] = 0x41;
			for (int i = 2; i < 8; i++)
				to[i] = pad.report[i - 1];
			to[8] = 0x77; /* a count */
			for (int i = 9; i < 12; i++)
				to[i] = pad.report[i - 1];
		}
		__atomic_add_fetch(&pad.reads, 1, __ATOMIC_SEQ_CST);
		return 1;
	}
	*got = sizeof(pad.report) - pad.shorter;
	for (unsigned int i = 0; i < *got; i++)
		to[i] = pad.report[i];
	__atomic_add_fetch(&pad.reads, 1, __ATOMIC_SEQ_CST);
	return 1;
}

/* Computes a wireless report's checksum independently of the backend
   by long division, taking the low bit of each byte first. The prefix
   0xa2 enters it before the report and is not sent. */
static unsigned long fake_sum(const unsigned char *report, int length)
{
	unsigned long rest = 0xffffffff, turned = 0;
	for (int i = -1; i < length; i++)
	{
		const unsigned char byte = i < 0 ? 0xa2 : report[i];
		for (int bit = 0; bit < 8; bit++)
		{
			const unsigned long top = rest >> 31 ^ (byte >> bit & 1);
			rest = rest << 1 ^ (top ? 0x04c11db7 : 0);
		}
	}
	for (int bit = 0; bit < 32; bit++)
		turned |= (rest >> bit & 1) << (31 - bit);
	return ~turned;
}

/* CancelIoEx returns 1 if the request names a pending PlayStation write
   and 0 otherwise. With busy == 1 it cancels the write and sets its status
   to 0xc0000120 (STATUS_CANCELLED). With busy == 2 it returns 1 but leaves
   the write pending. */
int __stdcall port_fake_cancel(void *file, void *record)
{
	fake_report_pad &pad = port_fake_report_pads[(unsigned long)file & 3];
	if ((unsigned long)file >= FAKE_SWITCH || pad.on_its_way != record || !pad.on_its_way)
		return 0;
	if (pad.busy == 1)
	{
		pad.on_its_way = 0;
		pad.taken_back++;
		__atomic_store_n((unsigned long *)record, 0xc0000120ul, __ATOMIC_SEQ_CST);
	}
	return 1;
}

/* WriteFile: a report for a pad's motors or its start-up, checked. 0x103 is
   STATUS_PENDING, 997 ERROR_IO_PENDING, 31 ERROR_GEN_FAILURE */
int __stdcall port_fake_write(void *file, const unsigned char *data, unsigned long size, unsigned long *put, void *record)
{
	if ((unsigned long)file >= FAKE_SWITCH_OUT)
	{
		*put = size;
		return fake_switch_write((int)((unsigned long)file - FAKE_SWITCH_OUT), data, size);
	}
	const int which = (int)((unsigned long)file - FAKE_OPEN_OUT);
	if (which < 0 || which >= FAKE_REPORT_PADS)
		return 0;
	fake_report_pad &pad = port_fake_report_pads[which];
	__atomic_add_fetch(&pad.writes, 1, __ATOMIC_SEQ_CST);
	if (!pad.here || pad.refuses)
		return fake_fails(31);
	if (pad.on_its_way)
		__atomic_add_fetch(&pad.wrong, 1, __ATOMIC_SEQ_CST); /* one more while the last is still on its way */
	if (pad.busy)
	{
		pad.on_its_way = (unsigned long *)record;
		*(unsigned long *)record = 0x103;
		return fake_fails(997);
	}
	enum { CHECKSUM_OFFSET = 74, CHECKSUM_BYTES = 4 };
	const bool is_ps5 = which < 2;
	const int wired_offset = is_ps5 ? 3 : 4;
	const int weak_motor_offset = wired_offset + (pad.wireless ? 2 : 0);
	/* Bytes before the motor speeds, indexed by model and then by wireless mode. */
	const unsigned char report_prefixes[2][2][6] = {{{0x05, 1, 0, 0}, {0x11, 0xc4, 0, 1, 0, 0}},
		{{0x02, 3, 0}, {0x31, data[1], 0x10, 3, 0}}};
	bool right = size == fake_out_length(which);
	for (int i = 0; right && i < weak_motor_offset; i++)
		right = data[i] == report_prefixes[is_ps5][pad.wireless != 0][i];
	if (right && pad.wireless)
	{
		const unsigned long sum = fake_sum(data, CHECKSUM_OFFSET);
		for (int i = 0; i < CHECKSUM_BYTES; i++)
			right = right && data[CHECKSUM_OFFSET + i] == (unsigned char)(sum >> 8 * i);
		/* (each report has the next number, in the upper half) */
		if (is_ps5)
			right = right && data[1] == (unsigned char)((pad.writes - 1) << 4);
	}
	for (unsigned long i = weak_motor_offset + 2; right && i < size; i++)
		right = data[i] == 0 || (pad.wireless && i >= CHECKSUM_OFFSET && i < CHECKSUM_OFFSET + CHECKSUM_BYTES);
	if (!right)
		__atomic_add_fetch(&pad.wrong, 1, __ATOMIC_SEQ_CST);
	pad.weak = data[weak_motor_offset];
	pad.strong = data[weak_motor_offset + 1];
	pad.own_form = pad.wireless;
	*put = size;
	if (port_fake_report_motor_hook)
		port_fake_report_motor_hook(which, pad.strong, pad.weak);
	return 1;
}

/* HidD_GetPreparsedData: the description of a pad's reports, which the HidP_ calls below read */
unsigned char __stdcall port_fake_describe(void *file, void **preparsed_data)
{
	*preparsed_data = (void *)((unsigned long)file >= FAKE_SWITCH ? FAKE_SWITCH_PREPARSED + ((unsigned long)file - FAKE_SWITCH) :
		FAKE_PREPARSED + ((unsigned long)file - FAKE_OPEN));
	return 1;
}

/* HidD_GetSerialNumberString and HidD_GetFeature: these pads do not tell their number */
unsigned char __stdcall port_fake_number(void *, void *, unsigned long) { return 0; }

/* HidD_FreePreparsedData: the description given back */
unsigned char __stdcall port_fake_forget(void *) { return 1; }

enum { FAKE_GENERIC_DESKTOP = 1, FAKE_BUTTON_PAGE = 9 };

/* HidP_GetCaps: what a pad is, and the lengths of its longest reports (HIDP_CAPS: usage,
   page, input length, output length). 0x00110000 is HIDP_STATUS_SUCCESS */
long __stdcall port_fake_sizes(void *preparsed_data, unsigned short *sizes)
{
	if (port_fake_open_hook)
		port_fake_open_hook();
	sizes[0] = 5;
	sizes[1] = FAKE_GENERIC_DESKTOP;
	if ((unsigned long)preparsed_data >= FAKE_SWITCH_PREPARSED)
	{
		const fake_switch_pad &pad = port_fake_switch_pads[(unsigned long)preparsed_data - FAKE_SWITCH_PREPARSED];
		sizes[2] = fake_switch_input_size(pad);
		sizes[3] = fake_switch_report_length(pad);
		return 0x00110000;
	}
	sizes[2] = (unsigned short)fake_length((int)((unsigned long)preparsed_data - FAKE_PREPARSED));
	sizes[3] = (unsigned short)fake_out_length((int)((unsigned long)preparsed_data - FAKE_PREPARSED));
	return 0x00110000;
}

/* the system's answers for a report whose number the device has not told of,
   and for a call that is not made as it should be */
#define FAKE_OTHER_REPORT ((long)0xc011000a) /* HIDP_STATUS_INCOMPATIBLE_REPORT_ID */
#define FAKE_WRONG ((long)0xc0110001)        /* HIDP_STATUS_INVALID_PREPARSED_DATA */

/* Return zero for a readable input report or the HID error for this query.
   Count attempts to read values from sound reports even though the report number fails. */
static long fake_check_report(int kind, unsigned short page, unsigned short group, unsigned short expected_page,
	void *preparsed_data, const unsigned char *report, unsigned long length)
{
	const unsigned long index = (unsigned long)preparsed_data - FAKE_PREPARSED;
	if (kind || page != expected_page || group || index >= FAKE_REPORT_PADS || length != fake_length((int)index))
		return FAKE_WRONG;
	if (report[0] == 0x11 && !(report[1] & 0x80))
		port_fake_report_pads[index].sound_lookups++;
	return report[0] == 1 ? 0 : FAKE_OTHER_REPORT;
}

/* HidP_GetUsageValue reads one stick axis, trigger or direction from a report.
   The usage numbers in uses select left X, left Y, right X, right Y,
   left trigger, right trigger and direction, in that order. The first six
   values occupy bytes 1 through 6. Direction uses the low four bits of
   byte 8. If the query and report pass their checks, an unknown usage
   returns 0xc0110004 (HIDP_STATUS_USAGE_NOT_FOUND). */
long __stdcall port_fake_value(int kind, unsigned short page, unsigned short group, unsigned short use, unsigned long *value,
	void *preparsed_data, const unsigned char *report, unsigned long length)
{
	static const unsigned char uses[7] = {0x30, 0x31, 0x32, 0x35, 0x33, 0x34, 0x39};
	const long error = fake_check_report(kind, page, group, FAKE_GENERIC_DESKTOP, preparsed_data, report, length);
	if (error)
		return error;
	for (int i = 0; i < 7; i++)
		if (uses[i] == use)
		{
			*value = i < 6 ? report[1 + i] : report[8] & 15;
			return 0x00110000;
		}
	return (long)0xc0110004;
}

/* HidP_GetUsages: the numbers of the buttons that are down in a report */
long __stdcall port_fake_buttons(int kind, unsigned short page, unsigned short group, unsigned short *pressed, unsigned long *count,
	void *preparsed_data, const unsigned char *report, unsigned long length)
{
	const long error = fake_check_report(kind, page, group, FAKE_BUTTON_PAGE, preparsed_data, report, length);
	if (error)
		return error;
	const unsigned long bits = (unsigned long)report[8] >> 4 | (unsigned long)report[9] << 4 | (unsigned long)(report[10] & 7) << 12;
	unsigned long have = 0;
	for (int i = 0; i < 15; i++)
		if (bits >> i & 1 && have < *count)
			pressed[have++] = (unsigned short)(i + 1);
	*count = have;
	return 0x00110000;
}

}
