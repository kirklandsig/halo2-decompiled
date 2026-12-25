/* port/runtime/gamepad_windows_test.cpp: tests of the Windows gamepad
   backend (gamepad_windows.c) through the game's declarations, as a
   Windows program (port/runtime/test.py --windows --wine). No real gamepad
   is needed: the backend is given a stand-in for the system's gamepad
   library (HALO2_PORT_GAMEPAD_LIBRARY), a small library with the same two
   calls whose four gamepads the test plugs in, moves and unplugs, and
   which records what the backend asks of it.

   This one file is both sides. Built with PORT_FAKE_GAMEPAD_LIBRARY it is
   the stand-in library (test.py links it as port_fake_gamepads.dll, beside
   the test program, with its two calls exported under the system library's
   names); built without, it is the test.

   The test runs in one of some thirty ways, by HALO2_PORT_TEST_MODE (test.py sets
   the variables of each):
   - (unset) the stand-in library: gamepads found at the start and later,
     every button, trigger and stick as the game reads it, the motor
     speeds, unplugging, four gamepads;
   - "off": HALO2_PORT_GAMEPADS=0, so the library is never loaded;
   - "missing": the variable names a library that is not there;
   - "script": a script is set, so the scripted gamepad takes the first
     port and the library is never loaded;
   - "system": no stand-in; the backend loads the system's own library and
     the test passes on whatever gamepads the host has (usually none);
   - "taps": the game reads a few times a second, as in slow frames, and a
     button is pressed for 50 ms between two reads: the next read has it,
     the one after it has not. So with a library that answers at once, with
     one that takes 100 ms to say that a number has no gamepad, and with one
     that takes 100 ms for each motor speed. With quick frames every read is
     the gamepad as it is, and empty numbers are asked about once a second
     through it all. Then main returns with a motor running and the library
     slow: the runtime's stop at exit is heard, the program ends with 0;
   - "crash" and "timed": a stand-in gamepad's motors running, then the
     program ends: by a crash, which the start-up's crash report ends with
     status 3 and no exit-time function, or by the start-up's time limit
     (HALO2_PORT_WINDOWS_SECONDS), status 5, through exit. Either way the
     start-up stops the motors first (port_windows_gamepads_motors_off),
     and the stand-in library hears the zero speeds: the test's last
     lines, "done ok" among them, are written from the library's call
     (after the time limit a second time, from the runtime's own stop at
     exit);
   - "overflow" and "overflow-thread": the same stand-in gamepad's motors
     running, then a stack overflow, of the main thread or of a thread
     the test starts as the game starts its own (CreateThread, with the
     game's 0x4000-byte stack, which the runtime makes 1 MB): a function
     that calls itself, each call with 1,000 bytes of variables. The
     start-up's crash filter has a fresh thread write its line and stop
     the motors (port_windows_gamepads_motors_off), in the room the
     start-up keeps at the bottom of each thread's stack (the main
     thread's, and each thread's the runtime starts): before it
     overflows, the thread checks its room (a stack guarantee of 16 KB,
     and the page 16 KB above its stack's bottom a guard page where that
     page is committed, as Wine commits a whole stack). The stand-in
     library hears the zero speeds, from a thread that is neither the
     main thread nor the one that overflowed, and the status is the crash
     report's 3. The thread that overflows waits until the main thread
     has written its check of the thread's start;
   - "interrupt-twice" and "close": the same stand-in gamepad's motors
     running, and an exit-time function of the test's own registered after
     the runtime's motor stop at exit, so it runs before that stop. Then a
     console event: test.py types Ctrl+C twice ("interrupt-twice"; the
     first press's exit stops in the test's function, which never
     finishes, and the second ends the process by the system's default),
     or a thread of the test's calls the system's routine for the
     console's closing ("close"; exit runs on the event's thread). The
     start-up's handler stops the motors itself: on the second press, so
     the library hears the zero speeds after the exit-time functions have
     begun, and after the closing before exit, so it hears them before
     they begin. Either way the status is the one the system gives a
     program a console event ended (0xc000013a);
   - "others" and "others-playing": the stand-in library also has the
     system's two calls that list the input devices, and the list has pads
     that nobody knows and two PlayStation pads kept by another program. No port gets one. test.py
     reads what the program said: one line for each, once ("others"), and
     only the two kept ones while a gamepad plays ("others-playing");
   - "joypads", "joypads-twin" and "joypads-map": the stand-in library also
     has the system's joystick calls, and the list has a DualSense and a
     Switch Pro Controller that the player has lines for and a pad nobody
     knows. Every button, stick and trigger
     of the first two as the game reads it, a pad pulled out and put back
     under another number, and a pad of the library's that comes later
     ("joypads"); one pad that Windows shows twice, as both kinds, which is
     one player's ("joypads-twin"); and the player's own lines
     ("joypads-map");
   - "joypads-form": two pads of other makers with a PlayStation 4 pad's
     buttons and axes, one of them with a trigger held as it comes, and a
     wheel with as many buttons and axes, which is no gamepad;
   - "playstation" and "playstation-beside": the PlayStation pads open, and
     the stand-in library has the system's calls that read a device's reports.
     Every button, trigger, direction and stick step as the game reads it, and
     the ports as pads come and go ("playstation"); and a gamepad of the
     library beside them, which is a friend's or the same one shown twice
     ("playstation-beside");
   - "playstation-form": the pad reports in a form nobody can read, so it gets
     no port and is named once, until it is switched off and on;
   - "playstation-wireless": two pads without a cable, a PlayStation 5 and a
     PlayStation 4 one. Each goes over to the maker's own form with the first
     report for its motors, and is read the same way after it;
   - "playstation-kept": a launcher's list of pads that it keeps names the
     first kind, which is left alone; the other kind plays;
   - "playstation-crash": such a pad's motors running as the program crashes;
   - "playstation-adapter": the wireless adapter for a PlayStation 4 pad, which
     is there with and without its pad;
   - "playstation-busy": a pad that keeps a report for its motors, as one out of
     reach does, while the others go on;
   - "switch": a Switch Pro Controller on a cable, which says nothing until it
     is greeted, and one without: what each is told before it plays, every
     button, direction and stick place, the measures the pads tell of, and the
     motors;
   - "switch-silent": one that does not answer at first, one that knows no
     orders, one that another program has started, and one that lets nobody
     write to it;
   - "switch-end" and "switch-crash": both kinds' motors running as the
     program ends through exit, or crashes; the one without a cable is told to
     go back to its short reports.

   A report for the motors or a start-up is looked at by the stand-in itself:
   its number and its length by the kind of pad, its marks, its checksum or its
   count, and that nothing else of the pad is touched. */

/* ---- what both sides share: the stand-in's gamepads ---- */

/* a pad of the joystick calls: which axes it has (Z 1, R 2, U 4, V 8, the
   direction pad 16), and its state as those calls give it */
struct fake_joypad
{
	volatile long plugged_in;
	unsigned short maker, model;
	unsigned int has, count; /* and how many buttons, where that counts */
	volatile unsigned long axis[6]; /* X, Y, Z, R, U, V, from 0 to 65535 */
	volatile unsigned long buttons;
	volatile unsigned long direction;
	volatile long state_calls;
};

struct fake_gamepad
{
	/* set by the test */
	volatile long plugged_in;
	volatile unsigned short buttons;
	volatile unsigned char left_trigger;
	volatile unsigned char right_trigger;
	volatile short left_x;
	volatile short left_y;
	volatile short right_x;
	volatile short right_y;
	/* kept by the library: the motor speeds last sent, and how often the
	   backend asked for the state and sent speeds */
	volatile unsigned short motor_left;
	volatile unsigned short motor_right;
	volatile long state_calls;
	volatile long motor_calls;
};

/* a PlayStation pad of the stand-in's: set by the test, but for the counts */
struct fake_report_pad
{
	volatile long here;             /* 0: a read of it fails */
	volatile long kept;             /* another program has it for itself */
	volatile long silent;           /* it sends nothing */
	volatile long shorter;          /* so many bytes of a report are not sent */
	volatile unsigned char report[64];
	volatile long opened, closed, reads;
	volatile long wireless;         /* it has no cable: longer reports, a checksum */
	volatile long own_form;         /* it sends the maker's own form (a wireless one from its first motor report on) */
	volatile long sound_only;       /* a PlayStation 4 pad's report that has no buttons in it */
	volatile long refuses;          /* it takes no motor report */
	volatile long out_kept;         /* another program lets nobody write to it */
	volatile long out_opened, out_closed, writes, wrong;
	volatile unsigned char strong, weak; /* the motors, as last sent */
	volatile long busy;             /* set by the test: a report stays on its way, 1 until it is taken back, 2 until this is 0 */
	unsigned long *volatile on_its_way; /* that one's record of the system's */
	volatile long taken_back;
};

/* a Switch Pro Controller of the stand-in's */
struct fake_switch_pad
{
	/* set by the test */
	volatile long here;
	volatile long wireless;        /* it has no cable: short reports at first, each for a change */
	volatile long mute;            /* it answers nothing */
	volatile long out_kept;        /* another program lets nobody write to it */
	volatile unsigned char keys[3]; /* the bytes of its full report */
	volatile unsigned short place[4]; /* the sticks: 12 bits each, right and up positive */
	volatile unsigned char makers[18], players[22]; /* what it was measured to be */
	/* kept by the library, but the test may set the first */
	volatile long full;            /* it sends full reports, by itself */
	volatile long greeted, line, stays, asked, motors_on, shortened;
	volatile long opened, closed, reads, out_opened, out_closed, writes, wrong, motor_reports;
	volatile long left_step, right_step; /* the motors: 0 to 100 */
	/* its own: the answer that waits, the next count, the short report last sent */
	volatile long answer;
	volatile unsigned char answers[64];
	volatile long turn;
	volatile unsigned char sent[12];
};

/* the library's button bits (gamepad_windows.c) */
enum
{
	FAKE_UP = 0x0001, FAKE_DOWN = 0x0002, FAKE_LEFT = 0x0004, FAKE_RIGHT = 0x0008,
	FAKE_START = 0x0010, FAKE_BACK = 0x0020, FAKE_LEFT_THUMB = 0x0040, FAKE_RIGHT_THUMB = 0x0080,
	FAKE_LEFT_BUMPER = 0x0100, FAKE_RIGHT_BUMPER = 0x0200,
	FAKE_A = 0x1000, FAKE_B = 0x2000, FAKE_X = 0x4000, FAKE_Y = 0x8000
};

#ifdef PORT_FAKE_GAMEPAD_LIBRARY

/* ---- the stand-in library ---- */

/* the state and the motor speeds as the system's library lays them out */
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

/* the system library's answer for a number with no gamepad */
#define FAKE_NOT_CONNECTED 1167

extern "C" {

fake_gamepad port_fake_gamepads[4];
/* set by the test in its "crash", "timed" and "overflow" ways: called
   after each motor speed the library is sent */
void (__cdecl *port_fake_motor_hook)(unsigned long number, unsigned short left, unsigned short right);
/* set by the test in its "taps" way: called where a library may take a
   while, before it says that a number has no gamepad (motors 0) and before
   it takes motor speeds (1) */
void (__cdecl *port_fake_slow_hook)(int motors);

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

/* the system's list of input devices, empty until the test asks for its
   parts, a bit each. 1: a mouse, a keyboard's volume keys, a gamepad that the
   gamepad library presents (its name says so), two that nobody knows, and
   one more of the first of these; 2: a DualSense; 4: a Switch Pro
   Controller; 8, 32, 64 and 128: four pads with reports of their own, the
   third a PlayStation 4 one and the fourth the wireless adapter for such a
   pad; 256 and 512: two Switch Pro Controllers with theirs; 1024: two pads of
   other makers and a wheel */
long port_fake_listed;
#define FAKE_REPORT_PADS 4
#define FAKE_FIRST_REPORT_PAD 8 /* their places in the list */
#define FAKE_FIRST_SWITCH 12
fake_report_pad port_fake_report_pads[FAKE_REPORT_PADS];
fake_switch_pad port_fake_switch_pads[2];
/* set by the test in its "playstation-crash" way: called after each report
   for a pad's motors */
void (__cdecl *port_fake_report_motor_hook)(int pad, int strong, int weak);
/* and in its "switch-crash" way: after each report a Switch pad was sent */
void (__cdecl *port_fake_switch_hook)(int pad);
/* the test's wait of a moment (this library has no calls of its own) */
void (__cdecl *port_fake_wait_hook)(void);

struct fake_device
{
	long part;
	unsigned long kind, maker, model;
	unsigned short page, use;
	const char *name;
};

static const fake_device port_fake_devices[] = {
	{1, 0, 0, 0, 0, 0, "\\\\?\\HID#VID_1234&PID_0001#1"},
	{1, 2, 0x1234, 0x0002, 12, 1, "\\\\?\\HID#VID_1234&PID_0002#2"},
	{1, 2, 0x045e, 0x028e, 1, 5, "\\\\?\\HID#VID_045E&PID_028E&IG_00#3"},
	{1, 2, 0x1234, 0x0003, 1, 5, "\\\\?\\HID#VID_1234&PID_0003&MI_03#4"},
	{1, 2, 0x1234, 0x0004, 1, 4, "\\\\?\\HID#VID_1234&PID_0004#5"},
	{1, 2, 0x1234, 0x0003, 1, 5, "\\\\?\\HID#VID_1234&PID_0003&MI_03#6"},
	{2, 2, 0x054c, 0x0ce6, 1, 5, "\\\\?\\HID#VID_054C&PID_0CE6&MI_03#7"},
	{4, 2, 0x057e, 0x2009, 1, 4, "\\\\?\\HID#VID_057E&PID_2009#8"},
	{8, 2, 0x054c, 0x0ce6, 1, 5, "\\\\?\\HID#VID_054C&PID_0CE6&MI_03#9"},
	{32, 2, 0x054c, 0x0ce6, 1, 5, "\\\\?\\HID#VID_054C&PID_0CE6&MI_03#10"},
	{64, 2, 0x054c, 0x09cc, 1, 5, "\\\\?\\HID#VID_054C&PID_09CC&MI_03#11"},
	{128, 2, 0x054c, 0x0ba0, 1, 5, "\\\\?\\HID#VID_054C&PID_0BA0&MI_03#12"},
	{256, 2, 0x057e, 0x2009, 1, 4, "\\\\?\\HID#VID_057E&PID_2009#13"},
	{512, 2, 0x057e, 0x2009, 1, 4, "\\\\?\\HID#VID_057E&PID_2009#14"},
	{1024, 2, 0x0f0d, 0x0066, 1, 5, "\\\\?\\HID#VID_0F0D&PID_0066#15"},
	{1024, 2, 0x0f0d, 0x0067, 1, 5, "\\\\?\\HID#VID_0F0D&PID_0067#16"},
	{1024, 2, 0x1234, 0x0005, 1, 4, "\\\\?\\HID#VID_1234&PID_0005#17"},
};

/* ---- the joystick calls ---- */

fake_joypad port_fake_joypads[16];
long port_fake_anew; /* how often the program had the system look anew */

struct fake_joy_caps
{
	unsigned short maker, model;
	char name[32];
	unsigned int ends[6], buttons, period[2], more_ends[6], has, counts[3];
	char texts[292];
};

unsigned int __stdcall port_fake_joy_caps(unsigned long id, fake_joy_caps *caps, unsigned int size)
{
	if (id >= 16 || !port_fake_joypads[id].plugged_in || size != sizeof(*caps) || size != 404)
		return 165;
	caps->maker = port_fake_joypads[id].maker;
	caps->model = port_fake_joypads[id].model;
	for (int i = 0; i < 6; i++)
		caps->ends[i] = caps->more_ends[i] = i & 1 ? 65535 : 0;
	caps->has = port_fake_joypads[id].has;
	caps->buttons = port_fake_joypads[id].count;
	return 0;
}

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

unsigned int __stdcall port_fake_joy_anew(unsigned long flags)
{
	port_fake_anew++;
	return flags ? 165 : 0;
}

struct fake_listed
{
	void *device;
	unsigned long kind;
};

unsigned int __stdcall port_fake_device_list(fake_listed *list, unsigned int *count, unsigned int size)
{
	const unsigned int all = sizeof(port_fake_devices) / sizeof(port_fake_devices[0]);
	const long listed = __atomic_load_n(&port_fake_listed, __ATOMIC_SEQ_CST);
	unsigned int have = 0, put = 0;
	for (unsigned int i = 0; i < all; i++)
		have += (port_fake_devices[i].part & listed) != 0;
	if (size != sizeof(fake_listed) || (list && *count < have))
	{
		*count = have;
		return (unsigned int)-1;
	}
	for (unsigned int i = 0; list && i < all; i++)
	{
		if (!(port_fake_devices[i].part & listed))
			continue;
		list[put].device = (void *)(0x100 + i);
		list[put++].kind = port_fake_devices[i].kind;
	}
	*count = have;
	return list ? have : 0;
}

unsigned int __stdcall port_fake_device_told(void *device, unsigned int what, void *data, unsigned int *size)
{
	const fake_device &one = port_fake_devices[(unsigned long)device - 0x100];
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

/* the system's calls for a device that describes its own reports, for the
   three pads: a path opens like a file, a read waits for the next report, and
   a value is found by its use. The report is laid out as a pad of this
   model on a cable has it: its number (1), the four stick values, the two
   triggers, a count, the direction pad with the buttons from the fifth bit
   on */
#define FAKE_OPEN ((unsigned long)0x200)
#define FAKE_OPEN_OUT ((unsigned long)0x280) /* for writing */
#define FAKE_TOLD ((unsigned long)0x300)
#define FAKE_SWITCH ((unsigned long)0x400)
#define FAKE_SWITCH_OUT ((unsigned long)0x480)
#define FAKE_SWITCH_TOLD ((unsigned long)0x500)

/* a report's length: 64 bytes on a cable; without one 78 for the PlayStation
   5 pads, and what the longest of a PlayStation 4 pad's many has */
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

/* the calling thread's last error, as the system's own calls leave it */
static int fake_fails(unsigned long error)
{
	__asm__ volatile("movl %0, %%fs:0x34" : : "r"(error));
	return 0;
}

/* ---- the Switch Pro Controllers ---- */

/* an answer to an order: the front of a full report, then whether it was
   done, the order again, and MORE */
static void fake_switch_answers(fake_switch_pad &pad, unsigned char order, const volatile unsigned char *more, int size)
{
	for (int i = 0; i < 64; i++)
		pad.answers[i] = 0;
	pad.answers[0] = 0x21;
	pad.answers[13] = 0x80;
	pad.answers[14] = order;
	for (int i = 0; i < size; i++)
		pad.answers[15 + i] = more[i];
	__atomic_store_n(&pad.answer, 1, __ATOMIC_SEQ_CST);
}

/* the four bytes for one side's motor: its step, or -1 when they are none.
   Both pitches' strengths have to be the same step's */
static long fake_switch_motor(const unsigned char *side)
{
	const long step = (side[1] - 1) / 2, low = (long)side[2] << 8 | side[3];
	return side[0] == 0 && side[1] % 2 == 1 && step <= 100 && low == (step % 2 ? 0xc040 : 0x4040) + step / 2 ? step : -1;
}

static int fake_switch_write(int which, const unsigned char *data, unsigned long size)
{
	fake_switch_pad &pad = port_fake_switch_pads[which];
	if (!pad.here)
		return fake_fails(31);
	__atomic_add_fetch(&pad.writes, 1, __ATOMIC_SEQ_CST);
	bool right = size == (pad.wireless ? 49u : 64u);
	int used = 0;
	if (data[0] == 0x80)
	{
		/* the words for a cable, in their order */
		used = 2;
		right = right && !pad.wireless && data[1] >= 2 && data[1] <= 4 && (data[1] == 2 || pad.greeted) && (data[1] != 4 || pad.greeted >= 2);
		if (!pad.mute)
		{
			pad.greeted += data[1] == 2;
			pad.line += data[1] == 3;
			pad.stays += data[1] == 4;
			if (data[1] != 4)
			{
				pad.answers[0] = 0x81;
				pad.answers[1] = data[1];
				__atomic_store_n(&pad.answer, 1, __ATOMIC_SEQ_CST);
			}
		}
	}
	else
	{
		const long left = fake_switch_motor(data + 2), weak = fake_switch_motor(data + 6);
		right = right && (data[0] == 0x01 || data[0] == 0x10) && data[1] == (pad.turn & 15) && left >= 0 && weak >= 0 &&
			(pad.wireless || pad.stays || pad.full);
		pad.turn++;
		pad.left_step = left;
		pad.right_step = weak;
		used = 10;
		if (data[0] == 0x10)
			pad.motor_reports++;
		else if (data[0] == 0x01)
		{
			const unsigned long at = data[11] | data[12] << 8 | (unsigned long)data[13] << 16 | (unsigned long)data[14] << 24;
			used = data[10] == 0x10 ? 16 : 12;
			pad.asked++;
			if (data[10] == 0x10)
			{
				/* (the answer says again where and how much) */
				unsigned char more[27];
				const bool makers = at == 0x603d && data[15] == 18, players = at == 0x8010 && data[15] == 22;
				right = right && (makers || players);
				for (int i = 0; i < 5; i++)
					more[i] = data[11 + i];
				for (int i = 0; i < 22; i++)
					more[5 + i] = players ? pad.players[i] : i < 18 ? pad.makers[i] : 0;
				if (!pad.mute)
					fake_switch_answers(pad, 0x10, more, 5 + data[15]);
			}
			else
			{
				right = right && ((data[10] == 0x48 && data[11] == 1) || (data[10] == 0x03 && data[11] == 0x30) ||
					(data[10] == 0x03 && data[11] == 0x3f && pad.wireless));
				if (!pad.mute)
				{
					pad.motors_on |= data[10] == 0x48;
					if (data[10] == 0x03)
						pad.full = data[11] == 0x30;
					pad.shortened += data[10] == 0x03 && data[11] == 0x3f;
					fake_switch_answers(pad, data[10], 0, 0);
				}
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

/* the pad's short report: the buttons by number, the direction pad, the
   sticks with 16 bits, down positive */
static void fake_switch_short(const fake_switch_pad &pad, unsigned char *report)
{
	static const unsigned char numbers[16] = {4, 8, 1, 2, 0, 0, 0x20, 0x80, 0, 0, 0, 0, 0, 0, 0x10, 0x40};
	static const unsigned char ways[16] = {8, 4, 0, 8, 2, 3, 1, 8, 6, 5, 7, 8, 8, 8, 8, 8};
	report[0] = 0x3f;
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

static int fake_switch_read(int which, unsigned char *to, unsigned long size, unsigned long *got)
{
	fake_switch_pad &pad = port_fake_switch_pads[which];
	for (;;)
	{
		port_fake_wait_hook();
		if (!pad.here || size != (pad.wireless ? 362u : 64u))
			return 0;
		if (__atomic_load_n(&pad.answer, __ATOMIC_SEQ_CST))
		{
			for (int i = 0; i < 64; i++)
				to[i] = pad.answers[i];
			*got = pad.wireless ? 49 : 64;
			__atomic_store_n(&pad.answer, 0, __ATOMIC_SEQ_CST);
			return 1;
		}
		if (pad.full)
			break;
		if (!pad.wireless)
			continue; /* not a word before it is asked */
		unsigned char report[12];
		bool same = true;
		fake_switch_short(pad, report);
		for (int i = 0; i < 12; i++)
			same = same && report[i] == pad.sent[i];
		if (same || !pad.sent[0])
		{
			/* (what it does as it comes is no change) */
			for (int i = 0; i < 12; i++)
				pad.sent[i] = report[i];
			continue;
		}
		for (int i = 0; i < 12; i++)
			to[i] = pad.sent[i] = report[i];
		*got = 12;
		__atomic_add_fetch(&pad.reads, 1, __ATOMIC_SEQ_CST);
		return 1;
	}
	*got = pad.wireless ? 49 : 64;
	to[0] = 0x30;
	to[1] = (unsigned char)pad.reads;
	to[2] = 0x8e;
	for (int i = 0; i < 3; i++)
		to[3 + i] = pad.keys[i];
	for (int i = 0; i < 2; i++)
	{
		const unsigned x = pad.place[2 * i], y = pad.place[2 * i + 1];
		to[6 + 3 * i] = (unsigned char)x;
		to[7 + 3 * i] = (unsigned char)(x >> 8 | (y & 15) << 4);
		to[8 + 3 * i] = (unsigned char)(y >> 4);
	}
	__atomic_add_fetch(&pad.reads, 1, __ATOMIC_SEQ_CST);
	return 1;
}

/* ---- the calls ---- */

void *__stdcall port_fake_open(const unsigned short *path, unsigned long access, unsigned long share, void *, unsigned long how,
	unsigned long flags, void *)
{
	/* (one for writing has to be opened so that no write waits) */
	if (flags != (access == 0x40000000ul ? 0x40000000ul : 0))
		return (void *)-1;
	for (int i = 0; i < 2; i++)
	{
		fake_switch_pad &pad = port_fake_switch_pads[i];
		if (!fake_same_path(path, port_fake_devices[FAKE_FIRST_SWITCH + i].name))
			continue;
		const bool out = access == 0x40000000ul;
		if (!pad.here || share != 3 || how != 3 || (!out && access != 0x80000000ul) || (out && pad.out_kept))
			return (void *)-1;
		__atomic_add_fetch(out ? &pad.out_opened : &pad.opened, 1, __ATOMIC_SEQ_CST);
		return (void *)((out ? FAKE_SWITCH_OUT : FAKE_SWITCH) + i);
	}
	for (int i = 0; i < FAKE_REPORT_PADS; i++)
	{
		if (!fake_same_path(path, port_fake_devices[FAKE_FIRST_REPORT_PAD + i].name))
			continue;
		if (access == 0x40000000ul && share == 3 && how == 3 && !port_fake_report_pads[i].out_kept && port_fake_report_pads[i].here)
		{
			__atomic_add_fetch(&port_fake_report_pads[i].out_opened, 1, __ATOMIC_SEQ_CST);
			return (void *)(FAKE_OPEN_OUT + i);
		}
		if (access != 0x80000000ul || share != 3 || how != 3 || port_fake_report_pads[i].kept || !port_fake_report_pads[i].here)
			return (void *)-1;
		__atomic_add_fetch(&port_fake_report_pads[i].opened, 1, __ATOMIC_SEQ_CST);
		return (void *)(FAKE_OPEN + i);
	}
	return (void *)-1;
}

int __stdcall port_fake_close(void *file)
{
	if ((unsigned long)file >= FAKE_SWITCH)
	{
		fake_switch_pad &pad = port_fake_switch_pads[(unsigned long)file & 1];
		__atomic_add_fetch((unsigned long)file >= FAKE_SWITCH_OUT ? &pad.out_closed : &pad.closed, 1, __ATOMIC_SEQ_CST);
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

int __stdcall port_fake_read(void *file, void *data, unsigned long size, unsigned long *got, void *)
{
	if ((unsigned long)file >= FAKE_SWITCH)
		return fake_switch_read((int)((unsigned long)file - FAKE_SWITCH), (unsigned char *)data, size, got);
	const int which = (int)((unsigned long)file - FAKE_OPEN);
	fake_report_pad &pad = port_fake_report_pads[which];
	unsigned char *to = (unsigned char *)data;
	do
	{
		port_fake_wait_hook();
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
		/* the same values in the maker's own form: a PlayStation 5 pad has
		   them in the order of the cable behind its number and one more
		   byte, a PlayStation 4 pad the buttons before the triggers, behind
		   two */
		static const unsigned char five[11] = {0x31, 0, 1, 2, 3, 4, 5, 6, 8, 9, 10};
		static const unsigned char four[12] = {0x11, 0xc0, 0, 1, 2, 3, 4, 8, 9, 10, 5, 6};
		*got = 78;
		to[0] = which >= 2 ? 0x11 : 0x31;
		if (which >= 2)
		{
			to[1] = pad.sound_only ? 0x40 : 0xc0;
			for (int i = 3; i < 12; i++)
				to[i] = pad.report[four[i]];
		}
		else
		{
			to[1] = 0x41;
			for (int i = 2; i < 8; i++)
				to[i] = pad.report[five[i]];
			to[8] = 0x77; /* a count */
			for (int i = 9; i < 12; i++)
				to[i] = pad.report[five[i - 1]];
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

/* the checksum of a report without a cable, worked out from the last bit to
   the first as a long division, and not as the backend does it */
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

/* the system takes a report back that a pad has not taken */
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
	/* where the weak motor's byte is, and what stands before it */
	const int five = which < 2, at = pad.wireless ? five ? 5 : 6 : five ? 3 : 4;
	const unsigned char marks[2][2][6] = {{{0x05, 1, 0, 0}, {0x11, 0xc4, 0, 1, 0, 0}},
		{{0x02, 3, 0}, {0x31, data[1], 0x10, 3, 0}}};
	bool right = size == fake_out_length(which);
	for (int i = 0; right && i < at; i++)
		right = data[i] == marks[five][pad.wireless != 0][i];
	if (right && pad.wireless)
	{
		const unsigned long sum = fake_sum(data, 74);
		for (int i = 0; i < 4; i++)
			right = right && data[74 + i] == (unsigned char)(sum >> 8 * i);
		/* (each report has the next number, in the upper half) */
		if (five)
			right = right && data[1] == (unsigned char)((pad.writes - 1) << 4);
	}
	for (unsigned long i = at + 2; right && i < size; i++)
		right = data[i] == 0 || (pad.wireless && i >= 74 && i < 78);
	if (!right)
		__atomic_add_fetch(&pad.wrong, 1, __ATOMIC_SEQ_CST);
	pad.weak = data[at];
	pad.strong = data[at + 1];
	pad.own_form = pad.wireless;
	*put = size;
	if (port_fake_report_motor_hook)
		port_fake_report_motor_hook(which, pad.strong, pad.weak);
	return 1;
}

unsigned char __stdcall port_fake_describe(void *file, void **told)
{
	*told = (void *)((unsigned long)file >= FAKE_SWITCH ? FAKE_SWITCH_TOLD + ((unsigned long)file - FAKE_SWITCH) :
		FAKE_TOLD + ((unsigned long)file - FAKE_OPEN));
	return 1;
}

unsigned char __stdcall port_fake_forget(void *) { return 1; }

long __stdcall port_fake_sizes(void *told, unsigned short *sizes)
{
	sizes[0] = 5;
	sizes[1] = 1;
	if ((unsigned long)told >= FAKE_SWITCH_TOLD)
	{
		const fake_switch_pad &pad = port_fake_switch_pads[(unsigned long)told - FAKE_SWITCH_TOLD];
		sizes[2] = pad.wireless ? 362 : 64;
		sizes[3] = pad.wireless ? 49 : 64;
		return 0x00110000;
	}
	sizes[2] = (unsigned short)fake_length((int)((unsigned long)told - FAKE_TOLD));
	sizes[3] = (unsigned short)fake_out_length((int)((unsigned long)told - FAKE_TOLD));
	return 0x00110000;
}

/* the system's answers for a report whose number the device has not told of,
   and for a call that is not made as it should be */
#define FAKE_OTHER_REPORT ((long)0xc011000a)
#define FAKE_WRONG ((long)0xc0110001)

long __stdcall port_fake_value(int kind, unsigned short page, unsigned short group, unsigned short use, unsigned long *value,
	void *told, const unsigned char *report, unsigned long length)
{
	static const unsigned char uses[7] = {0x30, 0x31, 0x32, 0x35, 0x33, 0x34, 0x39};
	if (kind || page != 1 || group || (unsigned long)told - FAKE_TOLD >= FAKE_REPORT_PADS ||
		length != fake_length((int)((unsigned long)told - FAKE_TOLD)))
		return FAKE_WRONG;
	if (report[0] != 1)
		return FAKE_OTHER_REPORT;
	for (int i = 0; i < 7; i++)
		if (uses[i] == use)
		{
			*value = i < 6 ? report[1 + i] : report[8] & 15;
			return 0x00110000;
		}
	return (long)0xc0110004;
}

long __stdcall port_fake_buttons(int kind, unsigned short page, unsigned short group, unsigned short *pressed, unsigned long *count,
	void *told, const unsigned char *report, unsigned long length)
{
	const unsigned long bits = (unsigned long)report[8] >> 4 | (unsigned long)report[9] << 4 | (unsigned long)(report[10] & 7) << 12;
	unsigned long have = 0;
	if (kind || page != 9 || group || (unsigned long)told - FAKE_TOLD >= FAKE_REPORT_PADS ||
		length != fake_length((int)((unsigned long)told - FAKE_TOLD)))
		return FAKE_WRONG;
	if (report[0] != 1)
		return FAKE_OTHER_REPORT;
	for (int i = 0; i < 15; i++)
		if (bits >> i & 1 && have < *count)
			pressed[have++] = (unsigned short)(i + 1);
	*count = have;
	return 0x00110000;
}

}

#else

/* ---- the test ---- */

#include "test.h"
#include "test_root.h"
#include "host_input.h"

/* the host's own calls (kernel32.dll and the C library; none is a name
   the game uses). The first two are imported as the backend imports them;
   the third is bound by its plain name, as test.py's import libraries
   give every call the runtime itself does not import. */
extern "C" __declspec(dllimport) void *__stdcall LoadLibraryA(const char *name);
extern "C" __declspec(dllimport) void *__stdcall GetProcAddress(void *library, const char *name);
extern "C" void *__stdcall GetModuleHandleA(const char *name) __asm__("_GetModuleHandleA");
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl _flushall(void);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" unsigned long __cdecl _beginthread(void (__cdecl *function)(void *), unsigned stack, void *data);

#define FAKE_LIBRARY "port_fake_gamepads.dll"

static fake_gamepad *g_fake;

static XDEVICE_PREALLOC_TYPE g_device_types[] =
{
	{ XDEVICE_TYPE_GAMEPAD, 4 },
	{ XDEVICE_TYPE_VOICE_MICROPHONE, 4 },
	{ XDEVICE_TYPE_VOICE_HEADPHONE, 4 }
};

/* gathers the insertions and removals the game would see until all of
   wanted_in and wanted_out have shown or the time is up */
static void wait_for_changes(DWORD wanted_in, DWORD wanted_out, DWORD milliseconds, DWORD *seen_in, DWORD *seen_out)
{
	DWORD start = GetTickCount();
	*seen_in = 0;
	*seen_out = 0;
	for (;;)
	{
		DWORD insertions = 0, removals = 0;
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
		{
			*seen_in |= insertions;
			*seen_out |= removals;
		}
		if (((*seen_in & wanted_in) == wanted_in && (*seen_out & wanted_out) == wanted_out && (wanted_in | wanted_out)) ||
			GetTickCount() - start >= milliseconds)
			return;
		Sleep(10);
	}
}

static XINPUT_STATE g_state;

static bool read_state(HANDLE pad)
{
	test_fill(&g_state, 0, sizeof(g_state));
	return SUCCEEDED(XInputGetState(pad, &g_state));
}

/* the state last read: the digital buttons, one analog button at a value
   and the others at 0 (index -1: all eight at 0) */
static bool buttons_are(unsigned short digital, int analog_index, BYTE analog_value)
{
	if (g_state.Gamepad.wButtons != digital)
		return false;
	for (int i = 0; i < 8; i++)
		if (g_state.Gamepad.bAnalogButtons[i] != (i == analog_index ? analog_value : 0))
			return false;
	return true;
}

static void set_buttons(int number, unsigned short buttons)
{
	g_fake[number].buttons = buttons;
}

static void rumble(HANDLE pad, WORD left, WORD right, XINPUT_FEEDBACK *feedback)
{
	test_fill(feedback, 0, sizeof(*feedback));
	feedback->Header.dwStatus = 0x12345678;
	feedback->Rumble.wLeftMotorSpeed = left;
	feedback->Rumble.wRightMotorSpeed = right;
	XInputSetState(pad, feedback);
}

/* waits until a stand-in gamepad's motors are at the speeds, at most a
   second */
static bool motors_reach(int number, WORD left, WORD right)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < 1000)
	{
		if (g_fake[number].motor_left == left && g_fake[number].motor_right == right)
			return true;
		Sleep(2);
	}
	return g_fake[number].motor_left == left && g_fake[number].motor_right == right;
}

/* ---- the ways without the stand-in's gamepads ---- */

/* no library may be in use: none loaded, no gamepads */
static int run_without_library(const char *what_loaded, const char *what_pads)
{
	DWORD seen_in, seen_out;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XInitDevices", "returns", true);
	wait_for_changes(0, 0, 1500, &seen_in, &seen_out);
	TEST_CHECK("port_windows_gamepad_library", what_loaded,
		port_windows_gamepad_library() == NULL && GetModuleHandleA(FAKE_LIBRARY) == NULL);
	TEST_CHECK("XGetDeviceChanges", what_pads, seen_in == 0 && seen_out == 0);
	TEST_CHECK("XInputOpen", "fails on every port",
		!XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL) && !XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with no backend", true);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* a script is set: its gamepad is in the first port, and the library is
   not loaded. test.py's script presses A early and has its next step long
   after the test has ended. The test waits for the press: that is the
   script reaching the game's read, and it also means the script's thread
   is past its start and asleep until that far step when the program
   ends. (A program that ended within a few milliseconds of starting the
   thread, while the thread was still in its first steps, ended once in
   about fifty runs under Wine with the status of a crash, every check
   passed.) */
static int run_with_script()
{
	DWORD seen_in, seen_out, start;
	HANDLE pad;
	bool pressed = false;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XInitDevices", "with a script set, the scripted gamepad is plugged into the first port", seen_in == 1);
	TEST_CHECK("port_windows_gamepad_library", "with a script set, no library is loaded",
		port_windows_gamepad_library() == NULL && GetModuleHandleA(FAKE_LIBRARY) == NULL);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "with a script set, opens the scripted gamepad", pad != NULL);
	start = GetTickCount();
	while (pad && !pressed && GetTickCount() - start < 3000)
	{
		pressed = read_state(pad) && buttons_are(0, 0, 0xff);
		if (!pressed)
			Sleep(5);
	}
	TEST_CHECK("XInputGetState", "with a script set, the script's press reaches the game's read", pressed);
	if (pad)
		XInputClose(pad);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* the system's own library: whatever gamepads the host has */
static int run_with_system_library()
{
	DWORD seen_in, seen_out;
	XInitDevices(3, g_device_types);
	const char *name = port_windows_gamepad_library();
	TEST_CHECK("XInitDevices", "returns with the system's library", true);
	TEST_CHECK("port_windows_gamepad_library", "names one of the system's three",
		name && (test_same(name, "xinput1_4.dll") || test_same(name, "xinput1_3.dll") || test_same(name, "xinput9_1_0.dll")));
	printf("NOTE the system's gamepad library: %s\n", name ? name : "none");
	wait_for_changes(0, 0, 2500, &seen_in, &seen_out);
	int found = 0;
	bool all_read = true;
	for (DWORD port = 0; port < 4; port++)
	{
		if (!(seen_in & (1u << port)) || (seen_out & (1u << port)))
			continue;
		found++;
		HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
		if (!pad || !read_state(pad))
			all_read = false;
		if (pad)
			XInputClose(pad);
	}
	printf("NOTE gamepads the system's library reports on this host: %d\n", found);
	TEST_CHECK("XGetDeviceChanges", "reports the host's gamepads on the four ports only (none on a host without one)",
		(seen_in & ~0xfu) == 0 && (seen_out & ~0xfu) == 0);
	TEST_CHECK("XInputGetState", "reads each gamepad the system's library reports", all_read);
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with the system's library", true);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* pads that Windows has and the gamepad library does not present: no port
   gets one, for longer than two searches take */
static int run_with_others(void *library, bool playing)
{
	DWORD seen_in, seen_out;
	long *listed = (long *)GetProcAddress(library, "port_fake_listed");
	TEST_CHECK("XInitDevices", "the stand-in library lists the input devices", listed != NULL);
	fake_report_pad *pads = (fake_report_pad *)GetProcAddress(library, "port_fake_report_pads");
	if (listed && pads)
	{
		*listed = 1 | 8 | 32;
		pads[0].kept = pads[1].kept = 1;
	}
	g_fake[0].plugged_in = playing;
	XInitDevices(3, g_device_types);
	wait_for_changes(0, 0, 3500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", playing ? "only the library's gamepad is in a port" :
		"a pad that the gamepad library does not present is in no port", seen_in == (playing ? 1u : 0u) && seen_out == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* ---- the pads of the joystick calls ---- */

/* the first 30 of a trigger's places are its rest (input.c) */
static int trigger_place(long place)
{
	return place > 30 ? (int)place : 0;
}

static fake_joypad *g_joypads;
static long *g_listed;

static void joypad_in(int id, unsigned short maker, unsigned short model, unsigned int has)
{
	fake_joypad &pad = g_joypads[id];
	pad.maker = maker;
	pad.model = model;
	pad.has = has;
	for (int i = 0; i < 6; i++)
		pad.axis[i] = 32768;
	if (maker == 0x054c)
		pad.axis[4] = pad.axis[5] = 0; /* its triggers, let go */
	pad.buttons = 0;
	pad.direction = 0xffff;
	pad.plugged_in = 1;
}

/* each button of a pad alone, by its number, as the game reads it: the
   digital bit, or the analog button of that index */
struct joypad_button
{
	int number;
	unsigned short digital;
	int analog;
};

static bool joypad_buttons(HANDLE pad, int id, const joypad_button *buttons, int count)
{
	static const struct { unsigned long angle; unsigned short digital; } directions[] = {
		{0, 1}, {4500, 1 | 8}, {9000, 8}, {13500, 8 | 2}, {18000, 2}, {22500, 2 | 4}, {27000, 4}, {31500, 4 | 1}};
	bool right = true;
	for (int i = 0; i < count; i++)
	{
		g_joypads[id].buttons = 1ul << buttons[i].number;
		if (read_state(pad) && buttons_are(buttons[i].digital, buttons[i].analog, 0xff))
			continue;
		printf("NOTE wrong for button %d: digital %04x\n", buttons[i].number, g_state.Gamepad.wButtons);
		right = false;
	}
	g_joypads[id].buttons = 0;
	for (int i = 0; i < 8; i++)
	{
		g_joypads[id].direction = directions[i].angle;
		if (read_state(pad) && buttons_are(directions[i].digital, -1, 0))
			continue;
		printf("NOTE wrong for the direction %lu: digital %04x\n", directions[i].angle, g_state.Gamepad.wButtons);
		right = false;
	}
	g_joypads[id].direction = 0xffff;
	return read_state(pad) && buttons_are(0, -1, 0) && right;
}

/* a pad's four stick axes, each alone at every 257th place, which is every
   step of an 8-bit one; the axes by their place in the calls' state */
static bool joypad_sticks(HANDLE pad, int id, const int axes[4])
{
	const short *const read[4] = {&g_state.Gamepad.sThumbLX, &g_state.Gamepad.sThumbLY, &g_state.Gamepad.sThumbRX, &g_state.Gamepad.sThumbRY};
	bool right = true;
	for (int i = 0; i < 4; i++)
	{
		for (long raw = 0; raw <= 65535; raw += 257)
		{
			/* down and left are the calls' low ends; the game's up is positive */
			const long want = i & 1 ? 32767 - raw : raw - 32768;
			g_joypads[id].axis[axes[i]] = raw;
			bool good = read_state(pad) && *read[i] == want;
			for (int k = 0; k < 4; k++)
				good = good && (k == i || *read[k] == 0 || *read[k] == -1);
			if (!good && right)
				printf("NOTE wrong for stick axis %d at %ld: %d %d %d %d\n", i, raw, *read[0], *read[1], *read[2], *read[3]);
			right = right && good;
		}
		g_joypads[id].axis[axes[i]] = 32768;
	}
	return right;
}

static bool joypads_there(void *library)
{
	g_joypads = (fake_joypad *)GetProcAddress(library, "port_fake_joypads");
	g_listed = (long *)GetProcAddress(library, "port_fake_listed");
	TEST_CHECK("XInitDevices", "the stand-in library has the joystick calls", g_joypads && g_listed);
	return g_joypads && g_listed;
}

static int run_with_joypads(void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	if (!joypads_there(library))
		return 1;
	const long *anew = (const long *)GetProcAddress(library, "port_fake_anew");
	joypad_in(3, 0x054c, 0x0ce6, 31);
	joypad_in(9, 0x1234, 0x0003, 31);
	*g_listed = 1 | 2;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a DualSense is plugged into the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	static const joypad_button sony[] = {{0, 0, 2}, {1, 0, 0}, {2, 0, 1}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {8, 0x20, -1}, {9, 0x10, -1},
		{10, 0x40, -1}, {11, 0x80, -1}, {6, 0, -1}, {7, 0, -1}, {12, 0, -1}, {13, 0, -1}};
	TEST_CHECK("XInputGetState", "each button of a DualSense and its direction pad", pad != NULL && joypad_buttons(pad, 3, sony, 14));
	static const int sony_sticks[] = {0, 1, 2, 3};
	TEST_CHECK("XInputGetState", "its sticks, at each of their 256 steps", joypad_sticks(pad, 3, sony_sticks));
	bool pulls = true;
	for (long raw = 0; raw <= 65535; raw += 257)
	{
		g_joypads[3].axis[4] = raw;
		g_joypads[3].axis[5] = 65535 - raw;
		pulls = pulls && read_state(pad) && g_state.Gamepad.bAnalogButtons[6] == trigger_place(raw / 257) &&
			g_state.Gamepad.bAnalogButtons[7] == trigger_place(255 - raw / 257);
	}
	g_joypads[3].axis[4] = g_joypads[3].axis[5] = 0;
	TEST_CHECK("XInputGetState", "its triggers, at each of their 256 steps", pulls);
	rumble(pad, 0x1234, 0xabcd, &feedback);
	TEST_CHECK("XInputSetState", "motor speeds for it are done at once, and no gamepad of the library's hears them",
		feedback.Header.dwStatus == ERROR_SUCCESS && g_fake[0].motor_calls + g_fake[1].motor_calls + g_fake[2].motor_calls == 0);

	/* the second kind, with four axes and triggers that are buttons */
	joypad_in(5, 0x057e, 0x2009, 4 | 8 | 16);
	const long looked = *anew;
	*g_listed = 1 | 2 | 4;
	wait_for_changes(2, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a Switch Pro Controller that comes later is in the second port, and the system was told to look anew",
		seen_in == 2 && seen_out == 0 && *anew > looked);
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	static const joypad_button nintendo[] = {{0, 0, 0}, {1, 0, 1}, {2, 0, 2}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {6, 0, 6}, {7, 0, 7},
		{8, 0x20, -1}, {9, 0x10, -1}, {10, 0x40, -1}, {11, 0x80, -1}, {12, 0, -1}, {13, 0, -1}};
	TEST_CHECK("XInputGetState", "each of its buttons, the triggers among them, and its direction pad",
		second != NULL && joypad_buttons(second, 5, nintendo, 14));
	static const int nintendo_sticks[] = {0, 1, 4, 5};
	TEST_CHECK("XInputGetState", "its sticks", joypad_sticks(second, 5, nintendo_sticks));

	/* pulled out, and put back under another number */
	g_joypads[3].plugged_in = 0;
	*g_listed = 1 | 4;
	wait_for_changes(0, 1, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the first pulled out is a removal", seen_out == 1 && seen_in == 0);
	XInputClose(pad);
	/* with its last three axes in another order: at rest it shows which of
	   them is the stick */
	joypad_in(11, 0x054c, 0x0ce6, 31);
	g_joypads[11].axis[3] = g_joypads[11].axis[4] = 0;
	g_joypads[11].axis[5] = 32768;
	*g_listed = 1 | 2 | 4;
	wait_for_changes(1, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "put back, it has its port again under another number", seen_in == 1 && seen_out == 0);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	static const int other_sticks[] = {0, 1, 2, 5};
	bool order = pad != NULL && joypad_sticks(pad, 11, other_sticks);
	g_joypads[11].axis[3] = 65535;
	order = order && read_state(pad) && buttons_are(0, 6, 0xff);
	g_joypads[11].axis[3] = 0;
	g_joypads[11].axis[4] = 65535;
	order = order && read_state(pad) && buttons_are(0, 7, 0xff);
	g_joypads[11].axis[4] = 0;
	TEST_CHECK("XInputGetState", "and its stick and triggers are right with the calls' last axes in another order", order);

	/* one of the library's beside them: in with a press of its own */
	g_fake[0].plugged_in = 1;
	wait_for_changes(0, 0, 1800, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad of the library's that comes while they play waits for a button", !seen_in && !seen_out);
	set_buttons(0, FAKE_A);
	wait_for_changes(4, 0, 2000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "which brings it into the third port", seen_in == 4 && !seen_out);
	HANDLE third = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "with that button down", third != NULL && read_state(third) && buttons_are(0, 0, 0xff));
	set_buttons(0, 0);
	g_fake[0].plugged_in = 0;
	wait_for_changes(0, 4, 2000, &seen_in, &seen_out);
	g_fake[0].plugged_in = 1;
	wait_for_changes(4, 0, 2000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "one that had a port and comes back does not wait", seen_in == 4);
	XInputClose(third);
	XInputClose(second);
	XInputClose(pad);
	port_gamepad_stop_rumble();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* pads of other makers that are known by their form */
static int run_with_forms(void *library)
{
	DWORD seen_in, seen_out;
	if (!joypads_there(library))
		return 1;
	joypad_in(3, 0x0f0d, 0x0066, 31);
	joypad_in(6, 0x0f0d, 0x0067, 31);
	joypad_in(9, 0x1234, 0x0005, 31);
	g_joypads[3].count = 14;
	g_joypads[6].count = g_joypads[9].count = 13;
	g_joypads[3].axis[4] = g_joypads[3].axis[5] = g_joypads[6].axis[5] = 0; /* the triggers, let go, but for one */
	g_joypads[6].axis[4] = 65535;
	for (int i = 1; i < 6; i++)
		g_joypads[9].axis[i] = 65535; /* the wheel's pedals */
	*g_listed = 1024;
	XInitDevices(3, g_device_types);
	wait_for_changes(3, 0, 3500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "of two pads with a PlayStation 4 pad's form and a wheel the pad that rests is in a port", seen_in == 1 && !seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	static const joypad_button numbers[] = {{0, 0, 2}, {1, 0, 0}, {2, 0, 1}, {3, 0, 3}, {4, 0, 5}, {5, 0, 4}, {8, 0x20, -1}, {9, 0x10, -1},
		{10, 0x40, -1}, {11, 0x80, -1}, {6, 0, -1}, {7, 0, -1}, {12, 0, -1}, {13, 0, -1}};
	TEST_CHECK("XInputGetState", "each of its buttons is where that pad's is", pad != NULL && joypad_buttons(pad, 3, numbers, 14));
	static const int sticks[] = {0, 1, 2, 3};
	TEST_CHECK("XInputGetState", "and its sticks", joypad_sticks(pad, 3, sticks));
	g_joypads[3].axis[4] = 65535;
	bool pulls = read_state(pad) && buttons_are(0, 6, 0xff);
	g_joypads[3].axis[4] = 0;
	g_joypads[3].axis[5] = 65535;
	pulls = pulls && read_state(pad) && buttons_are(0, 7, 0xff);
	g_joypads[3].axis[5] = 0;
	TEST_CHECK("XInputGetState", "and its triggers", pulls && read_state(pad) && buttons_are(0, -1, 0));
	g_joypads[6].axis[4] = 0;
	wait_for_changes(2, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the other one is in the next port once its trigger is let go", seen_in == 2 && !seen_out);
	XInputClose(pad);
	port_gamepad_stop_rumble();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* a press on both, the second a little later, as a program that shows a pad
   twice hands it on */
static void press_twins(unsigned short button, unsigned long joypad_button)
{
	g_joypads[3].buttons = joypad_button;
	Sleep(20);
	set_buttons(1, button);
	Sleep(120);
	g_joypads[3].buttons = 0;
	Sleep(20);
	set_buttons(1, 0);
	Sleep(300);
}

static int run_with_twins(void *library)
{
	DWORD seen_in, seen_out;
	if (!joypads_there(library))
		return 1;
	joypad_in(3, 0x054c, 0x0ce6, 31);
	*g_listed = 1 | 2;
	g_fake[1].plugged_in = 1;
	XInitDevices(3, g_device_types);
	wait_for_changes(3, 0, 2500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "one pad that Windows shows twice is in one port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	for (int i = 0; i < 4; i++)
		press_twins(FAKE_A, 2);
	wait_for_changes(0, 0, 200, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "its presses, which come from both, bring no second player", !seen_in && !seen_out);
	set_buttons(1, FAKE_B);
	TEST_CHECK("XInputGetState", "the game reads it as the library gives it", pad != NULL && read_state(pad) && buttons_are(0, 1, 0xff));
	set_buttons(1, 0);
	/* the program that showed it a second time ends */
	g_fake[1].plugged_in = 0;
	wait_for_changes(1, 1, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "when the program that shows it twice ends, the pad itself is in the port", seen_in == 1 && seen_out == 1);
	XInputClose(pad);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	g_joypads[3].buttons = 4;
	TEST_CHECK("XInputGetState", "and plays", pad != NULL && read_state(pad) && buttons_are(0, 1, 0xff));
	g_joypads[3].buttons = 0;
	XInputClose(pad);
	/* and starts again: the one that comes second is the library's now */
	g_fake[2].plugged_in = 1;
	for (int i = 0; i < 3; i++)
	{
		g_joypads[3].buttons = 2;
		Sleep(20);
		set_buttons(2, FAKE_A);
		Sleep(400);
		g_joypads[3].buttons = 0;
		set_buttons(2, 0);
		Sleep(300);
	}
	wait_for_changes(0, 0, 200, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "started again while the pad plays, it brings no second player either", !seen_in && !seen_out);
	port_gamepad_stop_rumble();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* the player's own lines (test.py sets them): one for the pad nobody knows,
   one that changes the DualSense's A and B, and the Switch pad left to
   another program */
static int run_with_maps(void *library)
{
	DWORD seen_in, seen_out;
	if (!joypads_there(library))
		return 1;
	joypad_in(0, 0x1234, 0x0003, 1 | 2 | 16);
	*g_listed = 1;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad with a line of the player's is in a port", seen_in == 1 && !seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	/* a:b6,b:b1,lefttrigger:+a2,righttrigger:-a2,leftx:a0,lefty:a1~,dpup:-a3,dpdown:+a3,back:h0.1 */
	g_joypads[0].buttons = 1 << 6;
	bool right = pad != NULL && read_state(pad) && buttons_are(0, 0, 0xff);
	g_joypads[0].buttons = 1 << 2;
	right = right && read_state(pad) && buttons_are(0, -1, 0);
	g_joypads[0].buttons = 0;
	TEST_CHECK("XInputGetState", "its buttons are the line's", right);
	g_joypads[0].axis[2] = 65535;
	right = read_state(pad) && buttons_are(0, 6, 0xff);
	g_joypads[0].axis[2] = 0;
	right = right && read_state(pad) && buttons_are(0, 7, 0xff);
	g_joypads[0].axis[2] = 32768;
	TEST_CHECK("XInputGetState", "two triggers on the halves of one axis", right && read_state(pad) && buttons_are(0, -1, 0));
	g_joypads[0].axis[3] = 0;
	right = read_state(pad) && buttons_are(1, -1, 0);
	g_joypads[0].axis[3] = 65535;
	right = right && read_state(pad) && buttons_are(2, -1, 0);
	g_joypads[0].axis[3] = 32768;
	g_joypads[0].direction = 0;
	right = right && read_state(pad) && buttons_are(0x20, -1, 0);
	g_joypads[0].direction = 0xffff;
	TEST_CHECK("XInputGetState", "a direction pad that is an axis, a button that is a direction", right);
	g_joypads[0].axis[1] = 0;
	TEST_CHECK("XInputGetState", "an axis turned round", read_state(pad) && g_state.Gamepad.sThumbLY == -32768);
	XInputClose(pad);
	joypad_in(1, 0x054c, 0x0ce6, 31);
	joypad_in(2, 0x057e, 0x2009, 4 | 8 | 16);
	*g_listed = 1 | 2 | 4;
	wait_for_changes(0, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad that another program keeps for itself is in none", seen_in == 2 && !seen_out);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	g_joypads[1].buttons = 1 << 2;
	TEST_CHECK("XInputGetState", "a line of the player's goes before the port's own", pad != NULL && read_state(pad) && buttons_are(0, 0, 0xff));
	XInputClose(pad);
	port_gamepad_stop_rumble();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* ---- PlayStation pads, which the gamepad library does not present ---- */

static fake_report_pad *g_report_pads;

static void __cdecl wait_a_moment(void) { Sleep(1); }

/* a report's nine bytes that say something; HAT 8: no direction */
static void set_report(int pad, int lx, int ly, int rx, int ry, int lt, int rt, int hat, unsigned buttons)
{
	const unsigned char bytes[11] = {1, (unsigned char)lx, (unsigned char)ly, (unsigned char)rx, (unsigned char)ry, (unsigned char)lt,
		(unsigned char)rt, 0, (unsigned char)(hat | (buttons & 15) << 4), (unsigned char)(buttons >> 4), (unsigned char)(buttons >> 12)};
	for (int i = 0; i < 11; i++)
		g_report_pads[pad].report[i] = bytes[i];
}

/* waits until two reports begun after now have gone to the game's side */
static void reports_pass(int pad)
{
	const long from = g_report_pads[pad].reads;
	DWORD start = GetTickCount();
	while (g_report_pads[pad].reads < from + 3 && GetTickCount() - start < 3000)
		Sleep(1);
}

static const long report_pad_part[4] = {8, 32, 64, 128}; /* their places in the stand-in's list */

static void report_pad_in(int pad)
{
	set_report(pad, 128, 128, 128, 128, 0, 0, 8, 0);
	g_report_pads[pad].here = 1;
	__atomic_or_fetch(g_listed, report_pad_part[pad], __ATOMIC_SEQ_CST);
}

static void report_pad_out(int pad)
{
	__atomic_and_fetch(g_listed, ~report_pad_part[pad], __ATOMIC_SEQ_CST);
	g_report_pads[pad].here = 0;
}

/* waits until a report pad's motors are at the speeds, at most a second */
static bool report_motors_reach(int pad, int strong, int weak)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < 1000 && (g_report_pads[pad].strong != strong || g_report_pads[pad].weak != weak))
		Sleep(2);
	return g_report_pads[pad].strong == strong && g_report_pads[pad].weak == weak;
}

static bool sticks_are(int lx, int ly, int rx, int ry)
{
	return g_state.Gamepad.sThumbLX == lx && g_state.Gamepad.sThumbLY == ly && g_state.Gamepad.sThumbRX == rx &&
		g_state.Gamepad.sThumbRY == ry;
}

/* presses a button of the pad for 60 ms (cross, the game's A), with the left
   stick at a place; COPY 0 to 3: that gamepad of the library does the same 20
   ms later, as a copy does; -1: none does */
static void press_report(int pad, int copy, int stick)
{
	set_report(pad, stick, 128, 128, 128, 0, 0, 8, 2);
	if (copy >= 0)
	{
		Sleep(20);
		g_fake[copy].left_x = (short)(stick * 257 - 32768);
		set_buttons(copy, FAKE_A);
	}
	Sleep(60);
	set_report(pad, stick, 128, 128, 128, 0, 0, 8, 0);
	if (copy >= 0)
	{
		Sleep(20);
		set_buttons(copy, 0);
	}
	Sleep(400);
}

/* a gamepad of the library beside the pads: the same one shown twice, or a
   friend's */
static int run_playstation_beside()
{
	DWORD seen_in, seen_out;
	/* the program that shows it twice was there first */
	g_fake[0].plugged_in = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	wait_for_changes(0, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "with both there from the start only the library's gamepad is in a port", seen_in == 1 && seen_out == 0);
	for (int i = 0; i < 6; i++)
		press_report(0, 0, i & 1 ? 128 : 220);
	wait_for_changes(0, 0, 300, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad whose presses the library's gamepad shares never gets a port", seen_in == 0 && seen_out == 0);
	/* another player's */
	report_pad_in(1);
	wait_for_changes(0, 0, 2500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a second one has no port before it is pressed", seen_in == 0 && seen_out == 0);
	press_report(1, -1, 128);
	wait_for_changes(2, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a press of its own puts it into the next port", seen_in == 2 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	set_report(1, 0, 128, 128, 128, 0, 0, 8, 8);
	reports_pass(1);
	TEST_CHECK("XInputGetState", "and it plays there", pad && read_state(pad) && buttons_are(0, 3, 0xff) && sticks_are(-32768, -129, 128, -129));
	set_report(1, 128, 128, 128, 128, 0, 0, 8, 0);
	report_pad_out(1);
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);
	if (pad)
		XInputClose(pad);
	report_pad_in(1);
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "put back it has its port with no press, since it is known", seen_in == 2 && seen_out == 0);
	/* a press at the same time as the library's, with the stick elsewhere */
	report_pad_out(1);
	g_fake[0].plugged_in = 0;
	wait_for_changes(1, 3, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "when the library's gamepad goes, the first one plays", seen_in == 1 && seen_out == 3);

	/* a friend's gamepad comes while it plays, and is pressed at once with it */
	g_fake[1].plugged_in = 1;
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad of the library that comes then takes a port of its own", seen_in == 2 && seen_out == 0);
	/* it goes and comes back while the friend's stays: no copy of it, which would have gone too */
	report_pad_out(0);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);
	report_pad_in(0);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "one that played before the friend's came is back in its port with no press", seen_in == 1 && seen_out == 0);
	/* and a gamepad of the library that came while it was away may be its copy */
	report_pad_out(0);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);
	g_fake[1].plugged_in = 0;
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);
	g_fake[1].plugged_in = 1;
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	report_pad_in(0);
	wait_for_changes(0, 0, 2500, &seen_in, &seen_out);
	const bool waited = seen_in == 0 && seen_out == 0;
	press_report(0, -1, 128);
	wait_for_changes(1, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "beside one that came while it was away it waits for a press of its own", waited && seen_in == 1 && seen_out == 0);
	for (int i = 0; i < 6; i++)
	{
		set_buttons(1, FAKE_B);
		press_report(0, -1, 250);
		set_buttons(1, 0);
	}
	wait_for_changes(0, 0, 300, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "pressed at the same time with the sticks elsewhere, both stay where they are", seen_in == 0 && seen_out == 0);
	/* both press the same button over and over, each at a pace of their own,
	   as two players who want a film to end; both run on besides now and then */
	unsigned long luck = 363;
	int next[2] = {0, 0}, down[2] = {0, 0}, presses[2] = {0, 0};
	for (int at = 0; at < 9000; at += 10)
	{
		for (int one = 0; one < 2; one++)
		{
			if (at < next[one])
				continue;
			luck = luck * 1103515245u + 12345u;
			down[one] = !down[one];
			presses[one] += down[one];
			next[one] = at + 50 + (int)(luck >> 16) % 90;
			if (one)
				set_buttons(1, (unsigned short)(down[1] ? FAKE_A : 0));
			else
				set_report(0, 128, at / 1500 & 1 ? 0 : 128, 128, 128, 0, 0, 8, down[0] ? 2 : 0);
			g_fake[1].left_y = (short)(at / 1500 & 1 ? 32767 : 0);
		}
		Sleep(10);
	}
	set_buttons(1, 0);
	set_report(0, 128, 128, 128, 128, 0, 0, 8, 0);
	g_fake[1].left_y = 0;
	printf("NOTE two players press A over and over for 9 s: %d and %d presses\n", presses[0], presses[1]);
	wait_for_changes(0, 0, 300, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "two players who press the same button over and over both stay", seen_in == 0 && seen_out == 0);
	/* and quite evenly, at one pace */
	for (int i = 0; i < 20; i++)
	{
		set_report(0, 128, 128, 128, 128, 0, 0, 8, 2);
		Sleep(60);
		set_buttons(1, FAKE_A);
		Sleep(60);
		set_report(0, 128, 128, 128, 128, 0, 0, 8, 0);
		Sleep(60);
		set_buttons(1, 0);
		Sleep(60);
	}
	wait_for_changes(0, 0, 300, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "also where both do so evenly at one pace, with their sticks at rest", seen_in == 0 && seen_out == 0);
	g_fake[1].plugged_in = 0;
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);

	/* the same pad, shown twice from now on */
	g_fake[2].left_x = g_fake[2].left_y = g_fake[2].right_x = g_fake[2].right_y = 0;
	g_fake[2].plugged_in = 1;
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	for (int i = 0; i < 8; i++)
		press_report(0, 2, i & 1 ? 200 : 128);
	wait_for_changes(0, 0, 200, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "eight shared presses change nothing yet", seen_in == 0 && seen_out == 0);
	/* (a busy host may hold one back so long that the count begins anew) */
	seen_in = seen_out = 0;
	for (int i = 0; i < 40 && !seen_in; i++)
	{
		press_report(0, 2, i & 1 ? 40 : 128);
		wait_for_changes(0, 0, 20, &seen_in, &seen_out);
	}
	TEST_CHECK("XGetDeviceChanges", "after more the library's gamepad has the player's port, and the other is empty",
		seen_in == 1 && seen_out == 3);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	set_buttons(2, FAKE_X);
	Sleep(50);
	TEST_CHECK("XInputGetState", "and plays there", pad && read_state(pad) && buttons_are(0, 2, 0xff));
	static XINPUT_FEEDBACK feedback;
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "with its motors", pad && motors_reach(2, 3000, 6000));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "stops them", motors_reach(2, 0, 0));
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* a pad without a cable, by its number in the stand-in: read in the form it
   begins with, then in the maker's own, into which its first motor report puts
   it */
static void run_wireless_pad(int number, int port)
{
	DWORD seen_in, seen_out;
	fake_report_pad &one = g_report_pads[number];
	static XINPUT_FEEDBACK feedback;
	report_pad_in(number);
	wait_for_changes(1u << port, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad without a cable goes into the next port", seen_in == 1u << port && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
	set_report(number, 0, 255, 128, 64, 90, 200, 3, 2 | 0x100);
	reports_pass(number);
	const bool before = pad && read_state(pad) && g_state.Gamepad.wButtons == (10 | 0x20) && g_state.Gamepad.bAnalogButtons[0] == 0xff &&
		g_state.Gamepad.bAnalogButtons[6] == 90 && g_state.Gamepad.bAnalogButtons[7] == 200 && sticks_are(-32768, -32768, 128, 16319);
	TEST_CHECK("XInputGetState", "it is read in the form it begins with, and has been sent nothing", before && one.writes == 0 &&
		one.out_opened == 0 && !one.own_form);
	if (!pad)
		return;
	rumble(pad, 0x5000, 0x20ff, &feedback);
	TEST_CHECK("XInputSetState", "its motors run: the strong one at the left speed, the weak one at the right, with a checksum",
		report_motors_reach(number, 0x50, 0x20) && one.wrong == 0 && one.out_opened == 1);
	reports_pass(number);
	TEST_CHECK("XInputGetState", "it reports in the maker's own form now, and is read as before", one.own_form && read_state(pad) &&
		g_state.Gamepad.wButtons == (10 | 0x20) && g_state.Gamepad.bAnalogButtons[0] == 0xff && g_state.Gamepad.bAnalogButtons[1] == 0 &&
		g_state.Gamepad.bAnalogButtons[6] == 90 && g_state.Gamepad.bAnalogButtons[7] == 200 && sticks_are(-32768, -32768, 128, 16319));
	/* each button there, and each direction */
	static const struct { unsigned short digital; int analog; } buttons[14] = {{0, 2}, {0, 0}, {0, 1}, {0, 3}, {0, 5}, {0, 4}, {0, -1},
		{0, -1}, {0x20, -1}, {0x10, -1}, {0x40, -1}, {0x80, -1}, {0, -1}, {0, -1}};
	static const unsigned short ways[9] = {1, 9, 8, 10, 2, 6, 4, 5, 0};
	bool good = true;
	for (int i = 0; i < 14; i++)
	{
		set_report(number, 128, 128, 128, 128, 0, 0, 8, 1u << i);
		reports_pass(number);
		good = read_state(pad) && buttons_are(buttons[i].digital, buttons[i].analog, 0xff) && good;
	}
	TEST_CHECK("XInputGetState", "each of its buttons alone, in that form", good);
	good = true;
	for (int i = 0; i < 9; i++)
	{
		set_report(number, 128, 128, 128, 128, 0, 0, i, 0);
		reports_pass(number);
		good = read_state(pad) && buttons_are(ways[i], -1, 0) && good;
	}
	TEST_CHECK("XInputGetState", "and each direction", good);
	good = true;
	for (int i = 0; i < 256; i += 5)
	{
		set_report(number, i, 255 - i, i ^ 0x55, i ^ 0xaa, i, i ^ 0xff, 8, 0);
		reports_pass(number);
		good = read_state(pad) && sticks_are(i * 257 - 32768, i * 257 - 32768, (i ^ 0x55) * 257 - 32768, 32767 - (i ^ 0xaa) * 257) &&
			g_state.Gamepad.bAnalogButtons[6] == (i > 30 ? i : 0) &&
			g_state.Gamepad.bAnalogButtons[7] == ((i ^ 0xff) > 30 ? i ^ 0xff : 0) && good;
	}
	TEST_CHECK("XInputGetState", "and its sticks and triggers from end to end", good);
	if (number == 2)
	{
		set_report(number, 128, 128, 128, 128, 0, 0, 8, 2);
		reports_pass(number);
		one.sound_only = 1;
		set_report(number, 128, 128, 128, 128, 0, 0, 8, 1);
		reports_pass(number);
		TEST_CHECK("XInputGetState", "a report that has sound alone changes nothing", read_state(pad) && buttons_are(0, 0, 0xff));
		one.sound_only = 0;
	}
	set_report(number, 128, 128, 128, 128, 0, 0, 8, 0);
	reports_pass(number);
	rumble(pad, 0, 0, &feedback);
	TEST_CHECK("XInputSetState", "its motors stop", report_motors_reach(number, 0, 0) && one.wrong == 0);
	XInputClose(pad);
}

/* the wireless adapter for a PlayStation 4 pad: it reports with nobody at its
   other end, sticks at the end of their way, and says so in a bit */
static int run_playstation_adapter()
{
	DWORD seen_in, seen_out;
	fake_report_pad &one = g_report_pads[3];
	set_report(3, 0, 0, 0, 0, 0, 0, 8, 0);
	one.report[31] = 4;
	one.here = 1;
	__atomic_or_fetch(g_listed, report_pad_part[3], __ATOMIC_SEQ_CST);
	XInitDevices(3, g_device_types);
	wait_for_changes(0, 0, 2500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "an adapter whose pad is off is in no port", seen_in == 0 && seen_out == 0 && one.opened == 1 && one.reads > 100);
	set_report(3, 128, 128, 128, 128, 0, 0, 8, 0);
	one.report[31] = 0;
	wait_for_changes(1, 0, 3000, &seen_in, &seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	set_report(3, 0, 255, 128, 64, 90, 200, 3, 2 | 0x100);
	reports_pass(3);
	TEST_CHECK("XInputGetState", "the pad switched on is in the first port, and plays", seen_in == 1 && pad && read_state(pad) &&
		g_state.Gamepad.wButtons == (10 | 0x20) && g_state.Gamepad.bAnalogButtons[0] == 0xff && g_state.Gamepad.bAnalogButtons[6] == 90 &&
		g_state.Gamepad.bAnalogButtons[7] == 200 && sticks_are(-32768, -32768, 128, 16319));
	if (!pad)
		return 1;
	static XINPUT_FEEDBACK feedback;
	rumble(pad, 0x5000, 0x20ff, &feedback);
	TEST_CHECK("XInputSetState", "its motors run, by the reports of a pad on a cable", report_motors_reach(3, 0x50, 0x20) && one.wrong == 0);
	XInputClose(pad);
	one.report[31] = 4;
	wait_for_changes(0, 1, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "switched off it leaves its port, while the adapter stays", seen_in == 0 && seen_out == 1 && one.closed == 0);
	/* another pad takes the first port meanwhile; back it has the next one, and then the first again */
	report_pad_in(0);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	one.report[31] = 0;
	wait_for_changes(2, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "switched on again it plays, in the next port where another pad has its own", seen_in == 2 && seen_out == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* a pad without a cable that goes out of reach keeps the report it is sent:
   nobody else waits for it */
static int run_playstation_busy()
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK first, second;
	fake_report_pad &one = g_report_pads[0], &two = g_report_pads[2];
	one.wireless = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	report_pad_in(2);
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	HANDLE a = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL), b = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	if (!a || !b)
		return 1;
	rumble(a, 0x5000, 0x2000, &first);
	rumble(b, 0x6000, 0x3000, &second);
	TEST_CHECK("XInputSetState", "two pads' motors run", report_motors_reach(0, 0x50, 0x20) && report_motors_reach(2, 0x60, 0x30));
	one.busy = 2;
	rumble(a, 0x7000, 0x7000, &first);
	Sleep(60);
	const long writes = one.writes;
	rumble(b, 0, 0, &second);
	DWORD start = GetTickCount();
	const bool stopped = report_motors_reach(2, 0, 0);
	printf("NOTE the other pad's motors stopped after %lu ms\n", GetTickCount() - start);
	TEST_CHECK("WriteFile", "while one pad keeps a report, the other's motors stop at once", stopped && one.on_its_way != NULL &&
		GetTickCount() - start < 500);
	report_pad_in(1);
	wait_for_changes(4, 0, 4000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a third one that is plugged in then plays", seen_in == 4 && seen_out == 0);
	TEST_CHECK("WriteFile", "the busy one is sent no more meanwhile", one.writes == writes && one.wrong == 0);
	one.busy = 0;
	rumble(a, 0x4000, 0x1000, &first);
	TEST_CHECK("WriteFile", "once it has taken the report it gets the newest speeds", report_motors_reach(0, 0x40, 0x10) && one.wrong == 0);
	/* one that never takes it: it is taken back after two seconds, three times */
	one.busy = 1;
	rumble(a, 0x8000, 0x8000, &first);
	start = GetTickCount();
	while (one.taken_back < 3 && GetTickCount() - start < 12000)
		Sleep(10);
	const DWORD took = GetTickCount() - start;
	const long after = one.writes;
	Sleep(2600); /* (longer than a held speed goes without being sent) */
	printf("NOTE three reports were taken back in %lu ms\n", took);
	TEST_CHECK("CancelIoEx", "a report that a pad never takes is taken back, and after three it is sent no more", one.taken_back == 3 && took > 5500 &&
		one.writes == after && one.wrong == 0);
	reports_pass(0);
	TEST_CHECK("XInputGetState", "it still plays", read_state(a));
	/* and the end does not wait for one that is busy */
	rumble(b, 0x6000, 0x3000, &second);
	report_motors_reach(2, 0x60, 0x30);
	two.busy = 2;
	rumble(b, 0x7000, 0x3000, &second);
	Sleep(60);
	start = GetTickCount();
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with a pad that keeps its report", GetTickCount() - start < 1000 && two.on_its_way != NULL);
	/* pulled out while it has one */
	report_pad_out(2);
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);
	TEST_CHECK("CloseHandle", "a pad that is pulled out with a report on its way leaves its port", seen_out == 2 && two.closed == 1 && two.out_closed == 1);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

static int run_playstation(void *library, bool beside, bool own_form, bool wireless, bool kept, bool adapter, bool busy)
{
	DWORD seen_in, seen_out;
	void (__cdecl **wait)(void) = (void (__cdecl **)(void))GetProcAddress(library, "port_fake_wait_hook");
	g_listed = (long *)GetProcAddress(library, "port_fake_listed");
	g_report_pads = (fake_report_pad *)GetProcAddress(library, "port_fake_report_pads");
	TEST_CHECK("XInitDevices", "the stand-in library has the calls for such pads", wait && g_listed && g_report_pads);
	if (!wait || !g_listed || !g_report_pads)
		return 1;
	*wait = wait_a_moment;
	*g_listed = 0; /* only the report pads are listed here */
	if (beside)
		return run_playstation_beside();
	if (adapter)
		return run_playstation_adapter();
	if (busy)
		return run_playstation_busy();
	if (wireless)
	{
		XInitDevices(3, g_device_types);
		g_report_pads[0].wireless = g_report_pads[2].wireless = 1;
		run_wireless_pad(0, 0);
		run_wireless_pad(2, 1);
		/* off and on, as its player does: the form it begins with again */
		report_pad_out(0);
		wait_for_changes(0, 1, 5000, &seen_in, &seen_out);
		TEST_CHECK("CloseHandle", "a pad that goes is closed both ways", seen_out == 1 && g_report_pads[0].closed == 1 &&
			g_report_pads[0].out_closed == 1);
		/* one that another program has put into the maker's own form before */
		g_report_pads[0].own_form = 1;
		g_report_pads[0].writes = 0;
		report_pad_in(0);
		wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
		TEST_CHECK("XGetDeviceChanges", "one that is in the maker's own form already plays at once", seen_in == 1 && seen_out == 0);
		printf("done %s\n", test_failures ? "with failures" : "ok");
		return test_failures != 0;
	}
	if (kept)
	{
		report_pad_in(0);
		report_pad_in(2);
		XInitDevices(3, g_device_types);
		wait_for_changes(0, 0, 3000, &seen_in, &seen_out);
		HANDLE other = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
		set_report(2, 128, 128, 128, 128, 0, 0, 8, 2);
		reports_pass(2);
		TEST_CHECK("XGetDeviceChanges", "a pad that a launcher keeps for itself is not even opened", seen_in == 1 && seen_out == 0 &&
			g_report_pads[0].opened == 0);
		TEST_CHECK("XInputGetState", "and the one it does not keep plays", other && read_state(other) && buttons_are(0, 0, 0xff));
		printf("done %s\n", test_failures ? "with failures" : "ok");
		return test_failures != 0;
	}
	g_report_pads[0].silent = 1;
	report_pad_in(0);
	if (own_form)
	{
		g_report_pads[0].silent = 0;
		g_report_pads[0].report[0] = 0x33;
	}
	XInitDevices(3, g_device_types);
	wait_for_changes(0, 0, 2500, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", own_form ? "a pad that reports in a form of its own is in no port" :
		"a pad that says nothing is in no port", seen_in == 0 && seen_out == 0 && g_report_pads[0].opened == 1);
	if (own_form)
	{
		report_pad_out(0);
		Sleep(100);
		report_pad_in(0);
		wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
		TEST_CHECK("XGetDeviceChanges", "switched off and on it is in the first port", seen_in == 1 && seen_out == 0);
		TEST_CHECK("CloseHandle", "the pad that went was closed", g_report_pads[0].closed == 1 && g_report_pads[0].opened == 2);
		printf("done %s\n", test_failures ? "with failures" : "ok");
		return test_failures != 0;
	}
	g_report_pads[0].silent = 0;
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "its first report puts it into the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens its port", pad != NULL);
	if (!pad)
		return 1;
	TEST_CHECK("XInputGetState", "at rest nothing is down and the sticks are in the middle",
		read_state(pad) && buttons_are(0, -1, 0) && sticks_are(128, -129, 128, -129));

	/* each button alone: its number from 1, the game's digital bit or analog
	   place; the last ones are none of the console's */
	static const struct { unsigned short digital; int analog; const char *what; } buttons[15] = {
		{0, 2, "square is X"}, {0, 0, "cross is A"}, {0, 1, "circle is B"}, {0, 3, "triangle is Y"},
		{0, 5, "the left bumper is white"}, {0, 4, "the right bumper is black"},
		{0, -1, "the left trigger's end alone is nothing"}, {0, -1, "the right trigger's end alone is nothing"},
		{0x20, -1, "the left small button is back"}, {0x10, -1, "the right small button is start"},
		{0x40, -1, "the left stick's press"}, {0x80, -1, "the right stick's press"},
		{0, -1, "the maker's button is nothing"}, {0, -1, "the touch pad's press is nothing"}, {0, -1, "the microphone's button is nothing"}};
	for (int i = 0; i < 15; i++)
	{
		set_report(0, 128, 128, 128, 128, 0, 0, 8, 1u << i);
		reports_pass(0);
		TEST_CHECK("XInputGetState", buttons[i].what, read_state(pad) && buttons_are(buttons[i].digital, buttons[i].analog, 0xff));
	}
	static const unsigned short ways[16] = {1, 9, 8, 10, 2, 6, 4, 5};
	bool good = true;
	for (int i = 0; i < 16; i++)
	{
		set_report(0, 128, 128, 128, 128, 0, 0, i, 0);
		reports_pass(0);
		good = read_state(pad) && buttons_are(ways[i], -1, 0) && good;
	}
	TEST_CHECK("XInputGetState", "the direction pad's eight ways, and none for the rest of its numbers", good);
	set_report(0, 128, 128, 128, 128, 0, 0, 8, 0x7fff);
	reports_pass(0);
	good = read_state(pad) && g_state.Gamepad.wButtons == 0xf0;
	for (int i = 0; i < 8; i++)
		good = good && g_state.Gamepad.bAnalogButtons[i] == (i < 6 ? 0xff : 0);
	TEST_CHECK("XInputGetState", "all buttons at once", good);
	g_report_pads[0].shorter = 40; /* as a pad without a cable */
	set_report(0, 0, 255, 128, 128, 7, 200, 3, 2);
	reports_pass(0);
	TEST_CHECK("XInputGetState", "a report shorter than the longest the pad has is read too", read_state(pad) &&
		g_state.Gamepad.wButtons == 10 && g_state.Gamepad.bAnalogButtons[0] == 0xff && g_state.Gamepad.bAnalogButtons[7] == 200 &&
		sticks_are(-32768, -32768, 128, -129));
	g_report_pads[0].shorter = 0;
	/* every step of the sticks and the triggers, each on a way of its own */
	bool sticks = true, triggers = true;
	for (int i = 0; i < 256; i++)
	{
		const int a = i, b = 255 - i, c = i ^ 0x55, d = i ^ 0xaa;
		set_report(0, a, b, c, d, i, i ^ 0xff, 8, 0);
		reports_pass(0);
		const bool read = read_state(pad);
		sticks = sticks && read && sticks_are(a * 257 - 32768, 32767 - b * 257, c * 257 - 32768, 32767 - d * 257);
		triggers = triggers && read && g_state.Gamepad.bAnalogButtons[6] == (i > 30 ? i : 0) &&
			g_state.Gamepad.bAnalogButtons[7] == ((i ^ 0xff) > 30 ? i ^ 0xff : 0);
	}
	TEST_CHECK("XInputGetState", "each of a stick's 256 steps, up and right positive, end to end", sticks);
	TEST_CHECK("XInputGetState", "each of a trigger's 256 steps", triggers);
	set_report(0, 128, 128, 128, 128, 0, 0, 8, 0);
	reports_pass(0);
	XInputClose(pad);

	/* a second pad, both out, and back the other way round */
	report_pad_in(1);
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a second one goes into the second port", seen_in == 2 && seen_out == 0);
	report_pad_out(0);
	report_pad_out(1);
	wait_for_changes(0, 3, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "both pulled out leave their ports", seen_in == 0 && seen_out == 3);
	report_pad_in(1);
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the second one back first has the second port again", seen_in == 2 && seen_out == 0);
	report_pad_in(0);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "and the first one the first", seen_in == 1 && seen_out == 0);
	report_pad_out(1);
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);

	/* the motors, on a cable */
	static XINPUT_FEEDBACK feedback;
	fake_report_pad &one = g_report_pads[0];
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputSetState", "a pad is sent nothing before the game asks for a rumble", pad && one.writes == 0 && one.out_opened == 0);
	if (!pad)
		return 1;
	rumble(pad, 0xffff, 0x4000, &feedback);
	TEST_CHECK("XInputSetState", "a rumble: the strong motor at the left speed and the weak one at the right, and nothing else of the pad",
		report_motors_reach(0, 0xff, 0x40) && one.wrong == 0 && one.out_opened == 1);
	Sleep(300);
	TEST_CHECK("XInputSetState", "speeds that stay the same are not sent at each look", one.writes == 1);
	Sleep(2200);
	TEST_CHECK("XInputSetState", "but again after two seconds", one.writes == 2 && one.strong == 0xff);
	port_gamepad_away(15);
	TEST_CHECK("port_gamepad_away", "with another program in front the motors stand still", report_motors_reach(0, 0, 0));
	port_gamepad_away(0);
	TEST_CHECK("port_gamepad_away", "and run again behind it", report_motors_reach(0, 0xff, 0x40));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "stops them before it returns", one.strong == 0 && one.weak == 0 && one.wrong == 0);
	/* a PlayStation 4 pad on a cable */
	report_pad_in(2);
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	HANDLE four = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "a PlayStation 4 pad is in the second port", seen_in == 2 && four);
	if (!four)
		return 1;
	static XINPUT_FEEDBACK more;
	rumble(four, 0x1200, 0x3400, &more);
	TEST_CHECK("XInputSetState", "its motors run, and the other pad's do not", report_motors_reach(2, 0x12, 0x34) &&
		g_report_pads[2].wrong == 0 && one.strong == 0 && one.weak == 0);
	/* one that takes nothing any more is left alone, and still plays */
	g_report_pads[2].refuses = 1;
	const long writes = g_report_pads[2].writes;
	rumble(four, 0x5600, 0x7800, &more);
	Sleep(400);
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 2);
	reports_pass(2);
	TEST_CHECK("XInputSetState", "a pad that refuses three reports is sent no more", g_report_pads[2].writes == writes + 3);
	TEST_CHECK("XInputGetState", "and plays on", read_state(four) && buttons_are(0, 0, 0xff));
	report_pad_out(2);
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);
	/* put back it is asked anew; now another program lets nobody write to it */
	g_report_pads[2].refuses = 0;
	g_report_pads[2].out_kept = 1;
	report_pad_in(2);
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	rumble(four, 0x100, 0x100, &more);
	Sleep(100);
	set_report(2, 128, 128, 128, 128, 0, 0, 8, 4);
	reports_pass(2);
	TEST_CHECK("XInputGetState", "one that another program lets nobody write to plays too, without its motors", seen_in == 2 &&
		g_report_pads[2].out_opened == 1 && read_state(four) && buttons_are(0, 1, 0xff));
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* ---- the Switch Pro Controller ---- */

static fake_switch_pad *g_switch_pads;

/* the measure of one stick in the pad's own packing: six numbers of 12 bits */
static void put_measure(volatile unsigned char *to, int a, int b, int c, int d, int e, int f)
{
	const int numbers[6] = {a, b, c, d, e, f};
	for (int i = 0; i < 6; i += 2)
	{
		*to++ = (unsigned char)numbers[i];
		*to++ = (unsigned char)(numbers[i] >> 8 | (numbers[i + 1] & 15) << 4);
		*to++ = (unsigned char)(numbers[i + 1] >> 4);
	}
}

/* what the stand-in's pads were measured to be: least, middle and most of
   each axis */
static const int switch_ends[4][3] = {{620, 2101, 3490}, {555, 1987, 3333}, {701, 2222, 3601}, {480, 1899, 3207}};
static const int switch_player[4][3] = {{420, 2040, 3700}, {433, 2060, 3650}, {410, 2011, 3777}, {401, 2077, 3696}};
static const int switch_common[4][3] = {{500, 2000, 3500}, {500, 2000, 3500}, {500, 2000, 3500}, {500, 2000, 3500}};

static void put_measures(volatile unsigned char *left, volatile unsigned char *right, const int ends[4][3])
{
	/* (the left stick: the way up, the middle, the way down; the right one:
	   the middle, the way down, the way up) */
	put_measure(left, ends[0][2] - ends[0][1], ends[1][2] - ends[1][1], ends[0][1], ends[1][1], ends[0][1] - ends[0][0], ends[1][1] - ends[1][0]);
	put_measure(right, ends[2][1], ends[3][1], ends[2][1] - ends[2][0], ends[3][1] - ends[3][0], ends[2][2] - ends[2][1], ends[3][2] - ends[3][1]);
}

static void switch_pad_in(int pad)
{
	fake_switch_pad &one = g_switch_pads[pad];
	put_measures(one.makers, one.makers + 9, switch_ends);
	for (int i = 0; i < 4; i++)
		one.place[i] = (unsigned short)switch_ends[i][1];
	for (int i = 0; i < 3; i++)
		one.keys[i] = 0;
	one.here = 1;
	__atomic_or_fetch(g_listed, pad ? 512 : 256, __ATOMIC_SEQ_CST);
}

static void switch_pad_out(int pad)
{
	__atomic_and_fetch(g_listed, pad ? ~512 : ~256, __ATOMIC_SEQ_CST);
	g_switch_pads[pad].here = 0;
}

static void switch_keys(int pad, unsigned keys)
{
	const long from = g_switch_pads[pad].reads;
	for (int i = 0; i < 3; i++)
		g_switch_pads[pad].keys[i] = (unsigned char)(keys >> 8 * i);
	DWORD start = GetTickCount();
	while (g_switch_pads[pad].reads < from + (g_switch_pads[pad].full ? 3 : 1) && GetTickCount() - start < 3000)
		Sleep(1);
	if (!g_switch_pads[pad].full)
		Sleep(5);
}

static bool switch_motors_reach(int pad, long left, long right)
{
	DWORD start = GetTickCount();
	while (GetTickCount() - start < 1000 && (g_switch_pads[pad].left_step != left || g_switch_pads[pad].right_step != right))
		Sleep(2);
	return g_switch_pads[pad].left_step == left && g_switch_pads[pad].right_step == right;
}

/* a stick's place as the kernel of a Linux PC gives it */
static int switch_place(int value, const int ends[3])
{
	const double far = value > ends[1] ? (double)(value - ends[1]) / (ends[2] - ends[1]) : -(double)(ends[1] - value) / (ends[1] - ends[0]);
	return far >= 1 ? 32767 : far <= -1 ? -32767 : (int)(far * 32767 + (far < 0 ? -1e-7 : 1e-7));
}

/* every key and direction of a pad as the game reads it. SHORTER: the short
   reports, which know no two directions that face each other */
static bool switch_buttons(HANDLE pad, int number, bool shorter)
{
	static const struct { unsigned key; unsigned short digital; int analog; } keys[] = {{0x000001, 0, 2}, {0x000002, 0, 3}, {0x000004, 0, 0},
		{0x000008, 0, 1}, {0x000040, 0, 4}, {0x000080, 0, 7}, {0x000100, 0x20, -1}, {0x000200, 0x10, -1}, {0x000400, 0x80, -1},
		{0x000800, 0x40, -1}, {0x001000, 0, -1}, {0x002000, 0, -1}, {0x010000, 2, -1}, {0x020000, 1, -1}, {0x040000, 8, -1},
		{0x080000, 4, -1}, {0x050000, 10, -1}, {0x060000, 9, -1}, {0x090000, 6, -1}, {0x0a0000, 5, -1}, {0x400000, 0, 5}, {0x800000, 0, 6},
		{0x000030, 0, -1}, {0x300000, 0, -1}, {0x030000, 0, -1}, {0x0c0000, 0, -1}, {0x070000, 8, -1}, {0x0f0000, 0, -1}};
	bool good = true;
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]) - (shorter ? 6 : 0); i++)
	{
		switch_keys(number, keys[i].key);
		if (read_state(pad) && buttons_are(keys[i].digital, keys[i].analog, 0xff))
			continue;
		printf("NOTE wrong for the keys %06x: digital %04x\n", keys[i].key, g_state.Gamepad.wButtons);
		good = false;
	}
	switch_keys(number, 0);
	return read_state(pad) && buttons_are(0, -1, 0) && good;
}

static bool switch_sticks(HANDLE pad, int number, const int ends[4][3])
{
	fake_switch_pad &one = g_switch_pads[number];
	bool good = true;
	for (int value = 0; value < 4096; value += 13)
	{
		const int places[4] = {value, 4095 - value, value ^ 0x555, value ^ 0xaaa};
		for (int i = 0; i < 4; i++)
			one.place[i] = (unsigned short)places[i];
		switch_keys(number, 0);
		if (read_state(pad) && sticks_are(switch_place(places[0], ends[0]), switch_place(places[1], ends[1]), switch_place(places[2], ends[2]),
			switch_place(places[3], ends[3])))
			continue;
		if (good)
			printf("NOTE wrong for the places %d %d %d %d: %d %d %d %d\n", places[0], places[1], places[2], places[3], g_state.Gamepad.sThumbLX,
				g_state.Gamepad.sThumbLY, g_state.Gamepad.sThumbRX, g_state.Gamepad.sThumbRY);
		good = false;
	}
	for (int i = 0; i < 4; i++)
		one.place[i] = (unsigned short)ends[i][1];
	switch_keys(number, 0);
	return good && read_state(pad) && sticks_are(0, 0, 0, 0);
}

static bool switch_pads_there(void *library)
{
	void (__cdecl **wait)(void) = (void (__cdecl **)(void))GetProcAddress(library, "port_fake_wait_hook");
	g_listed = (long *)GetProcAddress(library, "port_fake_listed");
	g_switch_pads = (fake_switch_pad *)GetProcAddress(library, "port_fake_switch_pads");
	TEST_CHECK("XInitDevices", "the stand-in library has the calls for a Switch Pro Controller", wait && g_listed && g_switch_pads);
	if (!wait || !g_listed || !g_switch_pads)
		return false;
	*wait = wait_a_moment;
	*g_listed = 0;
	return true;
}

static int run_switch(void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	if (!switch_pads_there(library))
		return 1;
	/* on a cable: it says nothing by itself */
	fake_switch_pad &one = g_switch_pads[0];
	switch_pad_in(0);
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 6000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a pad on a cable, which says nothing by itself, is in the first port", seen_in == 1 && seen_out == 0);
	TEST_CHECK("WriteFile", "it was greeted, told of the faster line and greeted again, told to stay, and asked for its measures, its motors "
		"and full reports, once each", one.greeted == 2 && one.line == 1 && one.stays == 1 && one.asked == 4 && one.motors_on &&
		one.full && one.wrong == 0 && one.out_opened == 1);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	if (!pad)
		return 1;
	TEST_CHECK("XInputGetState", "at rest nothing is down, and its sticks are in the middle that the pad tells of", read_state(pad) &&
		buttons_are(0, -1, 0) && sticks_are(0, 0, 0, 0));
	TEST_CHECK("XInputGetState", "each of its keys, by its place, and its direction pad", switch_buttons(pad, 0, false));
	TEST_CHECK("XInputGetState", "its sticks from end to end, by the measures the maker took", switch_sticks(pad, 0, switch_ends));
	Sleep(300);
	TEST_CHECK("XInputSetState", "it is sent nothing for its motors before the game asks for a rumble", one.motor_reports == 0 && one.asked == 4);
	rumble(pad, 0xffff, 0x4000, &feedback);
	TEST_CHECK("XInputSetState", "a rumble: the left motor at the left speed and the right one at the right", switch_motors_reach(0, 100, 37) &&
		one.wrong == 0);
	const long before = one.motor_reports;
	DWORD start = GetTickCount();
	Sleep(1500);
	const long times = one.motor_reports - before, most = (long)(GetTickCount() - start) / 50 + 1;
	printf("NOTE a held speed was sent %ld times in %lu ms\n", times, GetTickCount() - start);
	TEST_CHECK("XInputSetState", "held, it is sent again and again, 20 times a second at most", times >= 10 && times <= most);
	static const struct { WORD speed; long step; } steps[] = {{0x0100, 1}, {0x1000, 12}, {0x2000, 18}, {0x8000, 69}, {0xc000, 87}, {0x00ff, 0}};
	bool good = true;
	for (unsigned i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
	{
		rumble(pad, steps[i].speed, 0xffff, &feedback);
		good = switch_motors_reach(0, steps[i].step, 100) && good;
	}
	TEST_CHECK("XInputSetState", "a weaker one by the pad's own steps", good && one.wrong == 0);
	port_gamepad_away(15);
	TEST_CHECK("port_gamepad_away", "with another program in front the motors stand still", switch_motors_reach(0, 0, 0));
	port_gamepad_away(0);
	TEST_CHECK("port_gamepad_away", "and run again behind it", switch_motors_reach(0, 0, 100));
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "stops them before it returns", one.left_step == 0 && one.right_step == 0 && one.wrong == 0);
	Sleep(700);
	const long stops = one.motor_reports;
	Sleep(400);
	TEST_CHECK("XInputSetState", "a stop is sent a few times and no more", one.motor_reports == stops && one.asked == 4);

	/* without a cable, and its player has measured the right stick alone */
	fake_switch_pad &two = g_switch_pads[1];
	two.wireless = 1;
	put_measures(two.players + 2, two.players + 13, switch_player);
	two.players[11] = 0xb2;
	two.players[12] = 0xa1;
	switch_pad_in(1);
	wait_for_changes(2, 0, 6000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "one without a cable goes into the second port, with no button pressed", seen_in == 2 && seen_out == 0);
	TEST_CHECK("WriteFile", "it is not greeted, and asked for the rest", two.greeted + two.line + two.stays == 0 && two.asked == 4 &&
		two.motors_on && two.full && two.wrong == 0);
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	if (!second)
		return 1;
	const int ends[4][3] = {{620, 2101, 3490}, {555, 1987, 3333}, {410, 2011, 3777}, {401, 2077, 3696}};
	TEST_CHECK("XInputGetState", "its keys", switch_buttons(second, 1, false));
	TEST_CHECK("XInputGetState", "its left stick by the maker's measures and its right one by the player's", switch_sticks(second, 1, ends));
	static XINPUT_FEEDBACK more;
	rumble(second, 0x2000, 0x1000, &more);
	TEST_CHECK("XInputSetState", "its motors run, and the other pad's do not", switch_motors_reach(1, 18, 12) && two.wrong == 0 &&
		one.left_step == 0 && one.right_step == 0);
	/* switched off while they run, and on again */
	XInputClose(second);
	switch_pad_out(1);
	wait_for_changes(0, 2, 5000, &seen_in, &seen_out);
	TEST_CHECK("CloseHandle", "one that goes is closed both ways", seen_out == 2 && two.closed == 1 && two.out_closed == 1);
	two.full = two.motors_on = two.asked = two.turn = two.motor_reports = 0;
	two.left_step = two.right_step = 0;
	rumble(pad, 0, 0, &feedback);
	switch_pad_in(1);
	wait_for_changes(2, 0, 6000, &seen_in, &seen_out);
	Sleep(300);
	TEST_CHECK("XGetDeviceChanges", "back it is asked anew and has its port, and its motors stand still", seen_in == 2 && two.asked == 4 &&
		two.full && two.motors_on && two.wrong == 0 && two.motor_reports == 0);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	switch_pad_out(0);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);
	one.full = one.greeted = one.stays = one.turn = 0;
	switch_pad_in(0);
	wait_for_changes(1, 0, 6000, &seen_in, &seen_out);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "", 1);
	switch_keys(0, 1);
	TEST_CHECK("XInputGetState", "HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y for one that is plugged in then", read_state(pad) &&
		buttons_are(0, 3, 0xff) && one.wrong == 0);
	XInputClose(pad);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* pads that do not do as they are told */
static int run_switch_silent(void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	if (!switch_pads_there(library))
		return 1;
	fake_switch_pad &one = g_switch_pads[0], &two = g_switch_pads[1];
	one.mute = 1;
	switch_pad_in(0);
	XInitDevices(3, g_device_types);
	wait_for_changes(0, 0, 5000, &seen_in, &seen_out);
	printf("NOTE a pad that says nothing was sent %ld reports in 5 s\n", one.writes);
	TEST_CHECK("XGetDeviceChanges", "a pad on a cable that does not answer is in no port, and is greeted on", seen_in == 0 && seen_out == 0 &&
		one.writes >= 4 && one.writes <= 9 && one.asked == 0 && one.wrong == 0);
	one.mute = 0;
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "as soon as it answers it plays", seen_in == 1 && seen_out == 0 && one.greeted == 2 && one.wrong == 0);
	switch_pad_out(0);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);

	/* without a cable, and it knows no orders: its short reports do */
	two.wireless = two.mute = 1;
	switch_pad_in(1);
	wait_for_changes(0, 0, 5500, &seen_in, &seen_out);
	const long asked = two.asked;
	TEST_CHECK("WriteFile", "one without a cable that answers no order is asked three times for each", seen_in == 0 && asked == 12 && two.wrong == 0);
	switch_keys(1, 4);
	wait_for_changes(1, 0, 3000, &seen_in, &seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "its first press puts it into a port", seen_in == 1 && pad && read_state(pad) && buttons_are(0, 0, 0xff));
	if (!pad)
		return 1;
	TEST_CHECK("XInputGetState", "its keys, by the short reports", switch_buttons(pad, 1, true));
	bool good = true;
	for (int value = 0; value < 4096; value += 65)
	{
		const int places[4] = {value, 4095 - value, value ^ 0x555, value ^ 0xaaa};
		for (int i = 0; i < 4; i++)
			two.place[i] = (unsigned short)places[i];
		switch_keys(1, 0);
		good = read_state(pad) && sticks_are(places[0] * 16 - 32768, places[1] * 16 - 32768, places[2] * 16 - 32768, places[3] * 16 - 32768) && good;
	}
	TEST_CHECK("XInputGetState", "and its sticks, up and right positive", good);
	XInputClose(pad);
	switch_pad_out(1);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);

	/* on a cable, and another program has started it */
	one.full = 1;
	one.greeted = one.line = one.stays = one.asked = one.turn = 0;
	const long wrong = one.wrong;
	switch_pad_in(0);
	wait_for_changes(1, 0, 6000, &seen_in, &seen_out);
	TEST_CHECK("WriteFile", "one that reports already is not greeted", seen_in == 1 && one.greeted + one.line + one.stays == 0 && one.asked == 4 &&
		one.wrong == wrong);
	switch_pad_out(0);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);

	/* and nobody may write to it: a common pad's measures */
	one.out_kept = 1;
	one.asked = one.writes = 0;
	switch_pad_in(0);
	wait_for_changes(1, 0, 6000, &seen_in, &seen_out);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "one that nobody may write to plays by the measures of a common pad", seen_in == 1 && pad &&
		switch_sticks(pad, 0, switch_common) && one.writes == 0);
	if (pad)
		rumble(pad, 0x4000, 0x4000, &feedback);
	Sleep(100);
	TEST_CHECK("XInputSetState", "without its motors", one.writes == 0);
	/* a measure that cannot be: the common one too */
	switch_pad_out(0);
	wait_for_changes(0, 1, 5000, &seen_in, &seen_out);
	one.out_kept = 0;
	one.turn = 0;
	switch_pad_in(0);
	for (int i = 0; i < 18; i++)
		one.makers[i] = 0xff;
	wait_for_changes(1, 0, 6000, &seen_in, &seen_out);
	TEST_CHECK("XInputGetState", "and so does one that was never measured", seen_in == 1 && pad && switch_sticks(pad, 0, switch_common));
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* both kinds' motors running, and the program ends: through exit, or by a
   crash. The stand-in tells of each report it is sent */
static bool g_switch_crash;
static volatile long g_switch_over;

static void switch_end_checks()
{
	for (int i = 0; i < 2; i++)
		printf("NOTE pad %d: %ld reports, %ld wrong, %s, sent back to short reports %ld times\n", i, g_switch_pads[i].writes, g_switch_pads[i].wrong,
			g_switch_pads[i].full ? "full" : "short", g_switch_pads[i].shortened);
	const char *const call = g_switch_crash ? "port_windows_gamepads_motors_off" : "port_gamepad_stop_rumble";
	TEST_CHECK(call, g_switch_crash ? "the crash report stops a Switch pad's motors before the program ends" :
		"the program's end stops a Switch pad's motors", g_switch_pads[0].left_step == 0 && g_switch_pads[0].right_step == 0 &&
		g_switch_pads[1].left_step == 0 && g_switch_pads[1].right_step == 0);
	TEST_CHECK(call, "one without a cable is told to go back to its short reports, and nothing of what they were sent was wrong",
		g_switch_pads[1].shortened == 1 && !g_switch_pads[1].full && g_switch_pads[0].full && g_switch_pads[0].wrong == 0 && g_switch_pads[1].wrong == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

static void __cdecl switch_heard(int pad)
{
	/* (the last report of the two pads' is the second one's order) */
	if (pad == 1 && g_switch_pads[1].shortened && !g_switch_over)
	{
		g_switch_over = 1;
		switch_end_checks();
	}
}

static void __cdecl switch_exit_function(void)
{
	Sleep(200);
	switch_end_checks();
}

static int run_switch_end(void *library, bool crash)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK first, second;
	void (__cdecl **heard)(int) = (void (__cdecl **)(int))GetProcAddress(library, "port_fake_switch_hook");
	if (!switch_pads_there(library) || !heard)
		return 1;
	/* (registered before the runtime's stop, so it runs after it) */
	g_switch_crash = crash;
	if (!crash)
		atexit(switch_exit_function);
	g_switch_pads[1].wireless = 1;
	switch_pad_in(0);
	switch_pad_in(1);
	XInitDevices(3, g_device_types);
	wait_for_changes(3, 0, 6000, &seen_in, &seen_out);
	HANDLE pads[2] = {XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL), XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL)};
	if (pads[0] && pads[1])
	{
		rumble(pads[0], 0x8000, 0x8000, &first);
		rumble(pads[1], 0x8000, 0x8000, &second);
	}
	TEST_CHECK("XInputSetState", "both pads' motors run", pads[0] && pads[1] && switch_motors_reach(0, 69, 69) && switch_motors_reach(1, 69, 69));
	if (!crash)
		return 0;
	*heard = switch_heard;
	_flushall();
	*(volatile int *)16 = 1;
	return 1;
}

/* ---- the ways out with no exit-time function ---- */

typedef void (__cdecl *fake_motor_hook)(unsigned long number, unsigned short left, unsigned short right);

static const char *g_way_out;
/* the overflow ways: the threads that are not to stop the motors, the
   main one and the one that overflowed (their ids, from the thread
   information block) */
static bool g_overflow;
static unsigned long g_main_thread;
static volatile unsigned long g_overflowed_thread;

static unsigned long thread_id()
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

/* the stand-in library calls this after each motor speed it is sent, once
   the motors run: the start-up's stop is the only send left, and the
   program ends as soon as it returns */
static void __cdecl way_out_heard(unsigned long number, unsigned short left, unsigned short right)
{
	TEST_CHECK("port_windows_gamepads_motors_off", g_way_out, number == 2 && left == 0 && right == 0);
	if (g_overflow)
	{
		unsigned long me = thread_id();
		TEST_CHECK("port_windows_gamepads_motors_off", "after a stack overflow the stop comes from a fresh thread, "
			"neither the main thread nor the one that overflowed",
			g_overflowed_thread != 0 && me != g_overflowed_thread && me != g_main_thread);
	}
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

/* the same for a PlayStation pad, whose motors the stand-in tells of */
static void __cdecl report_way_out_heard(int number, int strong, int weak)
{
	TEST_CHECK("port_windows_gamepads_motors_off", "the crash report stops a PlayStation pad's motors before the program ends",
		number == 0 && strong == 0 && weak == 0 && g_report_pads[0].wrong == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

static int run_playstation_crash(void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	void (__cdecl **wait)(void) = (void (__cdecl **)(void))GetProcAddress(library, "port_fake_wait_hook");
	void (__cdecl **heard)(int, int, int) = (void (__cdecl **)(int, int, int))GetProcAddress(library, "port_fake_report_motor_hook");
	g_listed = (long *)GetProcAddress(library, "port_fake_listed");
	g_report_pads = (fake_report_pad *)GetProcAddress(library, "port_fake_report_pads");
	TEST_CHECK("XInitDevices", "the stand-in library has the calls for such pads", wait && heard && g_listed && g_report_pads);
	if (test_failures)
		return 1;
	*wait = wait_a_moment;
	*g_listed = 0;
	g_report_pads[0].wireless = 1;
	report_pad_in(0);
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	if (pad)
		rumble(pad, 0x3000, 0x6000, &feedback);
	TEST_CHECK("XInputSetState", "a PlayStation pad's motors run", pad && report_motors_reach(0, 0x30, 0x60));
	if (test_failures)
	{
		printf("done with failures\n");
		return 1;
	}
	*heard = report_way_out_heard;
	_flushall();
	*(volatile int *)16 = 1;
	return 1;
}

/* the room the start-up keeps at the bottom of a thread's stack for a
   stack overflow's report (windows/start.c, "A stack overflow"): the
   system's stack guarantee, and the page that far above the stack's
   bottom (the reservation holding it) a guard page, where that page is
   committed (Wine commits a thread's whole stack; Windows reserves it,
   and the guarantee does it alone). The host's own calls, names the game
   does not use */
extern "C" __declspec(dllimport) int __stdcall SetThreadStackGuarantee(unsigned long *size);
extern "C" __declspec(dllimport) long __stdcall NtQueryVirtualMemory(void *process, const void *address, int information,
	void *data, unsigned long size, unsigned long *written);
#define STACK_ROOM 0x4000ul

static void check_stack_room(const char *guarantee_what, const char *guard_what)
{
	/* the memory's place as the query gives it: its reservation at 1, its
	   state at 4 and its protection at 5 (0x1000 committed, 0x100 guard) */
	unsigned long place[7] = {0}, guarantee = 0;
	bool asked = SetThreadStackGuarantee(&guarantee) != 0;
	TEST_CHECK("port_windows_stack_room", guarantee_what, asked && guarantee == STACK_ROOM);
	bool found = NtQueryVirtualMemory((void *)-1, place, 0, place, sizeof(place), 0) >= 0;
	char *room = (char *)place[1] + STACK_ROOM;
	found = found && NtQueryVirtualMemory((void *)-1, room, 0, place, sizeof(place), 0) >= 0;
	TEST_CHECK("port_windows_stack_room", guard_what, found && (place[4] != 0x1000ul || (place[5] & 0x100ul) != 0));
	_flushall();
}

static volatile int g_overflow_never;
/* set by the main thread once its own check of the thread's start is
   written: until then the thread that overflows waits, or the
   program may end before the main thread has written it */
static volatile long g_overflow_go;

/* each call keeps 1,000 bytes of variables and uses its callee's result
   (no tail call), until the stack is gone */
static __attribute__((noinline)) int overflow_stack(int level)
{
	volatile char room[1000];
	room[0] = (char)level;
	room[999] = (char)level;
	if (g_overflow_never)
		return room[0];
	return overflow_stack(level + 1) + room[999];
}

/* a thread started as the game starts its own: it overflows its stack */
static DWORD __stdcall overflow_thread(void *unused)
{
	(void)unused;
	g_overflowed_thread = thread_id();
	check_stack_room("a thread the runtime starts keeps 16 KB at its stack's bottom for a stack overflow's report "
		"(its stack guarantee)", "a thread the runtime starts: where that place of its stack is committed, it is a "
		"guard page");
	while (!g_overflow_go)
		Sleep(1);
	return (DWORD)overflow_stack(0);
}

/* the stand-in's number 2 plugged in, its motors set going through the
   game's call, then the program ended by a crash, a stack overflow (of
   the main thread or of a thread of the game's) or left to the
   start-up's time limit */
static int run_way_out(const char *mode, void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	bool crash = test_same(mode, "crash");
	g_overflow = test_same(mode, "overflow") || test_same(mode, "overflow-thread");
	g_main_thread = thread_id();
	g_way_out = crash ? "the crash report stops the motors before the program ends"
		: !g_overflow ? "the time limit stops the motors before the program ends"
		: test_same(mode, "overflow") ? "the main thread's stack overflow stops the motors before the program ends"
		: "a game thread's stack overflow stops the motors before the program ends";
	TEST_CHECK("XInitDevices", "the stand-in library has its motor call's hook", hook != NULL);
	g_fake[2].plugged_in = 1;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the stand-in's gamepad is in the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", pad != NULL);
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", pad && motors_reach(2, 3000, 6000));
	if (test_failures || !hook)
	{
		printf("done with failures\n");
		return 1;
	}
	*hook = way_out_heard;
	_flushall();
	if (crash)
		*(volatile int *)16 = 1;
	if (test_same(mode, "overflow"))
	{
		g_overflowed_thread = g_main_thread;
		check_stack_room("the main thread keeps 16 KB at its stack's bottom for a stack overflow's report (its "
			"stack guarantee)", "the main thread: where that place of its stack is committed, it is a guard page");
		overflow_stack(0);
	}
	if (test_same(mode, "overflow-thread"))
	{
		HANDLE thread = CreateThread(NULL, 0x4000, overflow_thread, NULL, 0, NULL);
		TEST_CHECK("CreateThread", "starts the thread that overflows", thread != NULL);
		_flushall();
		g_overflow_go = 1;
	}
	Sleep(30000);
	TEST_CHECK("port_windows_gamepads_motors_off", "the program ends before the test does", false);
	printf("done with failures\n");
	return 1;
}

/* ---- short presses between two of the game's reads ---- */

/* what the stand-in library's slow answers take, in milliseconds: for a
   number with no gamepad, and for motor speeds */
static volatile long g_slow_empty, g_slow_motors;

static void __cdecl slow_library(int motors)
{
	long wait = motors ? g_slow_motors : g_slow_empty;
	if (wait)
		Sleep((DWORD)wait);
}

enum { TAPS = 20, TAP_NUMBER = 2 };

/* TAPS presses of 50 ms (start and A together), each between two reads
   some 300 ms apart, at another place in the search's second each time;
   how many the next read had, and the one after it no more */
static int taps_kept(HANDLE pad, bool rumbles)
{
	static XINPUT_FEEDBACK feedback;
	int kept = 0;
	for (int i = 0; i < TAPS; i++)
	{
		read_state(pad);
		if (rumbles)
			rumble(pad, (WORD)(1000 + i), (WORD)(2000 + i), &feedback);
		Sleep((DWORD)(30 + i * 37 % 100));
		set_buttons(TAP_NUMBER, FAKE_START | FAKE_A);
		Sleep(50);
		set_buttons(TAP_NUMBER, 0);
		Sleep((DWORD)(150 - i * 37 % 100));
		bool pressed = read_state(pad) && buttons_are(0x10, 0, 0xff);
		bool over = read_state(pad) && buttons_are(0, -1, 0);
		kept += pressed && over;
	}
	return kept;
}

static int run_taps(void *library)
{
	DWORD seen_in, seen_out, start = GetTickCount();
	static XINPUT_FEEDBACK feedback;
	typedef void (__cdecl *slow_hook)(int motors);
	slow_hook *slow = (slow_hook *)GetProcAddress(library, "port_fake_slow_hook");
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	TEST_CHECK("XInitDevices", "the stand-in library has its two hooks", slow != NULL && hook != NULL);
	if (!slow || !hook)
	{
		printf("done with failures\n");
		return 1;
	}
	*slow = slow_library;
	g_fake[TAP_NUMBER].plugged_in = 1;
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", seen_in == 1 && pad != NULL);

	/* quick frames: every read is the gamepad as it is at that moment, a
	   press neither longer nor shorter than it was */
	bool same = true;
	for (int i = 0; i < 200; i++)
	{
		bool down = i % 7 < 3;
		set_buttons(TAP_NUMBER, down ? FAKE_START | FAKE_A : 0);
		same = same && read_state(pad) && (down ? buttons_are(0x10, 0, 0xff) : buttons_are(0, -1, 0));
		Sleep(5);
	}
	set_buttons(TAP_NUMBER, 0);
	TEST_CHECK("XInputGetState", "with quick frames every read is the gamepad as it is at that moment", same);

	/* (a busy host may keep the backend's thread from running for a whole
	   press: one of the twenty may go) */
	int quick = taps_kept(pad, false);
	g_slow_empty = 100;
	int empty = taps_kept(pad, false);
	g_slow_empty = 0;
	g_slow_motors = 100;
	int motors = taps_kept(pad, true);
	g_slow_motors = 0;
	printf("NOTE presses of 50 ms between two reads, of %d: %d kept; %d with a library slow about empty numbers; "
		"%d with one slow about motors\n", (int)TAPS, quick, empty, motors);
	TEST_CHECK("XInputGetState", "a press that begins and ends between two reads is in the next one, once", quick >= TAPS - 1);
	TEST_CHECK("XInputGetState", "and so with a library that takes 100 ms to say a number has no gamepad", empty >= TAPS - 1);
	TEST_CHECK("XInputGetState", "and so with a library that takes 100 ms for motor speeds", motors >= TAPS - 1);

	long seconds = (long)((GetTickCount() - start) / 1000);
	long asks = 0;
	for (int i = 0; i < 4; i++)
		if (i != TAP_NUMBER && g_fake[i].state_calls > asks)
			asks = g_fake[i].state_calls;
	printf("NOTE in %ld s: %ld asks for an empty number\n", seconds, asks);
	TEST_CHECK("XGetDeviceChanges", "an empty number is asked about once a second at most through it all",
		asks >= 2 && asks <= seconds + 2);

	/* the end while the library is slow with both: main returns, and the
	   runtime's stop at exit is the library's last call */
	rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", motors_reach(TAP_NUMBER, 3000, 6000));
	g_slow_empty = 100;
	g_slow_motors = 100;
	Sleep(1100);
	g_way_out = "main returns while the library is slow: the stop at exit is heard";
	_flushall();
	*hook = way_out_heard;
	return test_failures != 0;
}

/* ---- the console's events: the start-up's handler stops the motors ---- */

/* "interrupt-twice" (Ctrl+C typed twice) or "close" (the console closed) */
static bool g_twice;
/* set by the test's exit-time function, the first to run */
static volatile long g_exit_begun;
static volatile long g_heard;

/* the stand-in library calls this after each motor speed it is sent once
   the motors run. Its first call is the start-up's stop; any later one is
   the runtime's own stop at exit (after the closing) */
static void __cdecl event_heard(unsigned long number, unsigned short left, unsigned short right)
{
	if (g_heard)
		return;
	g_heard = 1;
	TEST_CHECK("port_windows_gamepads_motors_off", g_twice
		? "a second Ctrl+C stops the motors before the program ends"
		: "the console's closing stops the motors before the program ends", number == 2 && left == 0 && right == 0);
	TEST_CHECK("port_windows_gamepads_motors_off", g_twice
		? "the stop comes after the first press's exit-time functions have begun (from the second press)"
		: "the stop comes before the exit-time functions begin", g_twice ? g_exit_begun != 0 : g_exit_begun == 0);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	_flushall();
}

/* the test's exit-time function: after the first Ctrl+C it never finishes
   (the second press ends the process), after the closing it returns */
static void __cdecl event_exit_function(void)
{
	g_exit_begun = 1;
	printf(g_twice ? "exit-time function begins and does not finish\n" : "exit-time function runs\n");
	_flushall();
	if (g_twice)
	{
		Sleep(30000);
		printf("exit-time function finished\n");
		_flushall();
	}
}

/* the system's routine for a console event (kernel32.dll's export, the
   code the system's event thread runs: it calls the program's handlers),
   with event 2, the console window closed */
static void __cdecl event_close(void *unused)
{
	static const char *const libraries[2] = {"kernel32.dll", "kernelbase.dll"};
	unsigned long (__stdcall *routine)(void *event) = 0;
	(void)unused;
	for (int i = 0; i < 2 && !routine; i++)
	{
		void *library = LoadLibraryA(libraries[i]);
		if (library)
			routine = (unsigned long (__stdcall *)(void *))GetProcAddress(library, "CtrlRoutine");
	}
	if (!routine)
	{
		printf("FAIL CtrlRoutine the system's routine for a console event was not found\n");
		printf("done with failures\n");
		_flushall();
		return;
	}
	routine((void *)2);
}

/* the stand-in's number 2 plugged in, its motors set going through the
   game's call, the test's exit-time function registered, then the event */
static int run_console_event(bool twice, void *library)
{
	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;
	fake_motor_hook *hook = (fake_motor_hook *)GetProcAddress(library, "port_fake_motor_hook");
	g_twice = twice;
	TEST_CHECK("XInitDevices", "the stand-in library has its motor call's hook", hook != NULL);
	g_fake[2].plugged_in = 1;
	/* the runtime registers its motor stop at exit here */
	XInitDevices(3, g_device_types);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "the stand-in's gamepad is in the first port", seen_in == 1 && seen_out == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", pad != NULL);
	if (pad)
		rumble(pad, 3000, 6000, &feedback);
	TEST_CHECK("XInputSetState", "the gamepad's motors run", pad && motors_reach(2, 3000, 6000));
	if (test_failures || !hook)
	{
		printf("done with failures\n");
		return 1;
	}
	TEST_CHECK("atexit", "takes the test's exit-time function", atexit(event_exit_function) == 0);
	*hook = event_heard;
	if (twice)
		printf("waiting for Ctrl+C\n");
	_flushall();
	if (!twice)
		_beginthread(event_close, 0, NULL);
	Sleep(30000);
	TEST_CHECK("port_windows_gamepads_motors_off", "the program ends before the test does", false);
	printf("done with failures\n");
	return 1;
}

/* ---- the stand-in library's gamepads ---- */


int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (mode && test_same(mode, "off"))
		return run_without_library("with HALO2_PORT_GAMEPADS=0 the library is never loaded", "no gamepads when turned off");
	if (mode && test_same(mode, "missing"))
		return run_without_library("a library that is not there is not in use", "no gamepads without a library");
	if (mode && test_same(mode, "script"))
		return run_with_script();
	if (mode && test_same(mode, "system"))
		return run_with_system_library();

	/* the test's own view of the stand-in: the same loaded library the
	   backend will get */
	void *library = LoadLibraryA(FAKE_LIBRARY);
	g_fake = library ? (fake_gamepad *)GetProcAddress(library, "port_fake_gamepads") : NULL;
	if (!g_fake)
	{
		printf("FAIL XInitDevices the stand-in library %s is not beside the test\n", FAKE_LIBRARY);
		printf("done with failures\n");
		return 1;
	}
	if (mode && (test_same(mode, "crash") || test_same(mode, "timed") || test_same(mode, "overflow") ||
		test_same(mode, "overflow-thread")))
		return run_way_out(mode, library);
	if (mode && test_same(mode, "taps"))
		return run_taps(library);
	if (mode && (test_same(mode, "others") || test_same(mode, "others-playing")))
		return run_with_others(library, test_same(mode, "others-playing"));
	if (mode && test_same(mode, "joypads"))
		return run_with_joypads(library);
	if (mode && test_same(mode, "joypads-twin"))
		return run_with_twins(library);
	if (mode && test_same(mode, "joypads-map"))
		return run_with_maps(library);
	if (mode && test_same(mode, "joypads-form"))
		return run_with_forms(library);
	if (mode && (test_same(mode, "playstation") || test_same(mode, "playstation-beside") || test_same(mode, "playstation-form") ||
		test_same(mode, "playstation-wireless") || test_same(mode, "playstation-kept") || test_same(mode, "playstation-adapter") || test_same(mode, "playstation-busy")))
		return run_playstation(library, test_same(mode, "playstation-beside"), test_same(mode, "playstation-form"),
			test_same(mode, "playstation-wireless"), test_same(mode, "playstation-kept"), test_same(mode, "playstation-adapter"),
			test_same(mode, "playstation-busy"));
	if (mode && test_same(mode, "playstation-crash"))
		return run_playstation_crash(library);
	if (mode && test_same(mode, "switch"))
		return run_switch(library);
	if (mode && test_same(mode, "switch-silent"))
		return run_switch_silent(library);
	if (mode && (test_same(mode, "switch-end") || test_same(mode, "switch-crash")))
		return run_switch_end(library, test_same(mode, "switch-crash"));
	if (mode && (test_same(mode, "interrupt-twice") || test_same(mode, "close")))
		return run_console_event(test_same(mode, "interrupt-twice"), library);

	DWORD seen_in, seen_out;
	static XINPUT_FEEDBACK feedback;

	/* a gamepad already plugged in when the game starts: the library's
	   number 1, with a trigger half down and its motors left running */
	g_fake[1].plugged_in = 1;
	g_fake[1].left_trigger = 77;
	g_fake[1].motor_left = 4000;
	g_fake[1].motor_right = 5000;
	XInitDevices(3, g_device_types);
	TEST_CHECK("XInitDevices", "returns", true);
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad plugged in before the start is an insertion on the first free port",
		seen_in == 1 && seen_out == 0);
	const char *name = port_windows_gamepad_library();
	TEST_CHECK("port_windows_gamepad_library", "names the library in use", name && test_same(name, FAKE_LIBRARY));
	TEST_CHECK("XInputSetState", "a gamepad's motors are stopped when it is plugged in",
		g_fake[1].motor_calls == 1 && g_fake[1].motor_left == 0 && g_fake[1].motor_right == 0);
	HANDLE first = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "opens the gamepad's port", first != NULL);
	XINPUT_CAPABILITIES capabilities;
	capabilities.SubType = 0;
	TEST_CHECK("XInputGetCapabilities", "a gamepad (sub-type 1)",
		XInputGetCapabilities(first, &capabilities) == ERROR_SUCCESS && capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD);
	TEST_CHECK("XInputGetState", "reads the state the gamepad had when found (a trigger at 77)",
		read_state(first) && buttons_are(0, 6, 77));

	/* every button alone: read at once, with no wait, so each check also
	   shows that the game reads the gamepad as it is at that moment */
	static const struct
	{
		unsigned short library_bit;
		unsigned short digital;
		int analog;
		const char *name;
	} buttons[] = {
		{FAKE_UP, 0x01, -1, "pad up"}, {FAKE_DOWN, 0x02, -1, "pad down"},
		{FAKE_LEFT, 0x04, -1, "pad left"}, {FAKE_RIGHT, 0x08, -1, "pad right"},
		{FAKE_START, 0x10, -1, "start"}, {FAKE_BACK, 0x20, -1, "back"},
		{FAKE_LEFT_THUMB, 0x40, -1, "left stick press"}, {FAKE_RIGHT_THUMB, 0x80, -1, "right stick press"},
		{FAKE_A, 0, 0, "A"}, {FAKE_B, 0, 1, "B"}, {FAKE_X, 0, 2, "X"}, {FAKE_Y, 0, 3, "Y"},
		{FAKE_RIGHT_BUMPER, 0, 4, "right bumper (black)"}, {FAKE_LEFT_BUMPER, 0, 5, "left bumper (white)"},
	};
	g_fake[1].left_trigger = 0;
	bool each_right = true;
	for (unsigned int i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
	{
		set_buttons(1, buttons[i].library_bit);
		if (!read_state(first) || !buttons_are(buttons[i].digital, buttons[i].analog, 0xff))
		{
			printf("NOTE wrong for %s: digital %04x, analog %d %d %d %d %d %d %d %d\n", buttons[i].name, g_state.Gamepad.wButtons,
				g_state.Gamepad.bAnalogButtons[0], g_state.Gamepad.bAnalogButtons[1], g_state.Gamepad.bAnalogButtons[2],
				g_state.Gamepad.bAnalogButtons[3], g_state.Gamepad.bAnalogButtons[4], g_state.Gamepad.bAnalogButtons[5],
				g_state.Gamepad.bAnalogButtons[6], g_state.Gamepad.bAnalogButtons[7]);
			each_right = false;
		}
	}
	TEST_CHECK("XInputGetState", "each of the 14 buttons alone is the game's bit or analog button, read at once", each_right);
	set_buttons(1, 0xf3ff);
	bool all_down = read_state(first) && g_state.Gamepad.wButtons == 0xff;
	for (int i = 0; i < 6; i++)
		all_down = all_down && g_state.Gamepad.bAnalogButtons[i] == 0xff;
	TEST_CHECK("XInputGetState", "all 14 buttons down together", all_down);
	set_buttons(1, 0);
	TEST_CHECK("XInputGetState", "all buttons up again", read_state(first) && buttons_are(0, -1, 0));

	/* triggers (past 30, input.c) and sticks go as they are (up and right positive) */
	g_fake[1].left_trigger = 31;
	g_fake[1].right_trigger = 254;
	g_fake[1].left_x = -32768;
	g_fake[1].left_y = 32767;
	g_fake[1].right_x = 1234;
	g_fake[1].right_y = -4321;
	TEST_CHECK("XInputGetState", "triggers past their rest and sticks as the library gives them",
		read_state(first) && g_state.Gamepad.bAnalogButtons[6] == 31 && g_state.Gamepad.bAnalogButtons[7] == 254 &&
		g_state.Gamepad.sThumbLX == -32768 && g_state.Gamepad.sThumbLY == 32767 &&
		g_state.Gamepad.sThumbRX == 1234 && g_state.Gamepad.sThumbRY == -4321);
	/* and so at every place past a trigger's rest: the console's pad has the same numbers */
	bool every = true;
	for (long value = -32768; value <= 32767 && every; value++)
	{
		g_fake[1].left_x = (short)value;
		g_fake[1].left_y = (short)(-1 - value);
		g_fake[1].right_x = (short)(value ^ 0x5555);
		g_fake[1].right_y = (short)(value ^ -0x5556);
		g_fake[1].left_trigger = (unsigned char)(value & 0xff);
		g_fake[1].right_trigger = (unsigned char)(255 - (value & 0xff));
		every = read_state(first) && g_state.Gamepad.sThumbLX == value && g_state.Gamepad.sThumbLY == -1 - value &&
			g_state.Gamepad.sThumbRX == (short)(value ^ 0x5555) && g_state.Gamepad.sThumbRY == (short)(value ^ -0x5556) &&
			g_state.Gamepad.bAnalogButtons[6] == trigger_place(value & 0xff) &&
			g_state.Gamepad.bAnalogButtons[7] == trigger_place(255 - (value & 0xff));
	}
	TEST_CHECK("XInputGetState", "every place of the sticks and, past their rest, of the triggers, one by one, is the library's number", every);
	g_fake[1].right_x = 1234;
	g_fake[1].left_trigger = 0;
	g_fake[1].right_trigger = 0;

	/* nothing is passed on while nothing changes (the state's first word
	   counts the changes), though the thread keeps reading; and an empty
	   number is asked about once a second, not at every step */
	read_state(first);
	DWORD changes_before = g_state.port_unknown00;
	long empty_before = g_fake[2].state_calls, plugged_before = g_fake[1].state_calls;
	Sleep(2100);
	long empty_asks = g_fake[2].state_calls - empty_before, plugged_asks = g_fake[1].state_calls - plugged_before;
	printf("NOTE in 2.1 s: %ld asks for the plugged-in gamepad, %ld for an empty number\n", plugged_asks, empty_asks);
	TEST_CHECK("XInputGetState", "an unchanged gamepad's state is not passed on again",
		read_state(first) && g_state.port_unknown00 == changes_before);
	TEST_CHECK("XGetDeviceChanges", "a plugged-in gamepad is read often, an empty number about once a second",
		plugged_asks >= 20 && empty_asks >= 1 && empty_asks <= 4);

	/* the motors: sent once when the game changes them, by the backend's
	   thread */
	long sends_before = g_fake[1].motor_calls;
	rumble(first, 0x1234, 0xabcd, &feedback);
	TEST_CHECK("XInputSetState", "the request is done at once (ERROR_SUCCESS, input_send_rumble)",
		feedback.Header.dwStatus == ERROR_SUCCESS);
	TEST_CHECK("XInputSetState", "the motor speeds reach the gamepad", motors_reach(1, 0x1234, 0xabcd));
	Sleep(150);
	TEST_CHECK("XInputSetState", "speeds are sent once, not at every step", g_fake[1].motor_calls == sends_before + 1);
	rumble(first, 0x1234, 0xabcd, &feedback);
	Sleep(150);
	TEST_CHECK("XInputSetState", "the same speeds again are not sent again", g_fake[1].motor_calls == sends_before + 1);
	rumble(first, 0xffff, 1, &feedback);
	TEST_CHECK("XInputSetState", "changed speeds are sent", motors_reach(1, 0xffff, 1));

	/* every motor off, before the call returns */
	port_gamepad_stop_rumble();
	WORD left = 9, right = 9;
	port_gamepad_rumble(0, &left, &right);
	TEST_CHECK("port_gamepad_stop_rumble", "the motors are off when it returns",
		g_fake[1].motor_left == 0 && g_fake[1].motor_right == 0 && left == 0 && right == 0);

	/* a second gamepad, plugged in later (the library's number 3): the
	   next free port, with a state of its own */
	g_fake[3].plugged_in = 1;
	g_fake[3].right_x = 111;
	wait_for_changes(2, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad plugged in later is an insertion on the next free port", seen_in == 2 && seen_out == 0);
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	set_buttons(3, FAKE_B);
	set_buttons(1, FAKE_A);
	bool second_right = second && read_state(second) && buttons_are(0, 1, 0xff) && g_state.Gamepad.sThumbRX == 111;
	TEST_CHECK("XInputGetState", "each gamepad has its own state",
		second_right && read_state(first) && buttons_are(0, 0, 0xff) && g_state.Gamepad.sThumbRX == 1234);
	rumble(second, 700, 800, &feedback);
	TEST_CHECK("XInputSetState", "each gamepad has its own motors",
		motors_reach(3, 700, 800) && g_fake[1].motor_left == 0 && g_fake[1].motor_right == 0);

	/* X and Y swapped for a gamepad plugged in while the variable is set */
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	g_fake[0].plugged_in = 1;
	wait_for_changes(4, 0, 5000, &seen_in, &seen_out);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "", 1);
	HANDLE third = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	set_buttons(0, FAKE_X);
	set_buttons(1, FAKE_X);
	bool swapped = seen_in == 4 && third && read_state(third) && buttons_are(0, 3, 0xff);
	set_buttons(0, FAKE_Y);
	swapped = swapped && read_state(third) && buttons_are(0, 2, 0xff);
	TEST_CHECK("XInputGetState", "HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y for a gamepad plugged in then, and for no other",
		swapped && read_state(first) && buttons_are(0, 2, 0xff));

	/* unplugged while the game reads it: the read fails at once, and the
	   port shows a removal */
	g_fake[1].plugged_in = 0;
	TEST_CHECK("XInputGetState", "fails at once when the gamepad is unplugged (not SUCCEEDED)", !read_state(first));
	wait_for_changes(0, 1, 2000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "an unplugged gamepad is a removal on its port", seen_out == 1 && seen_in == 0);
	XInputClose(first);
	/* unplugged while the game is not reading it: the thread finds out */
	g_fake[3].plugged_in = 0;
	wait_for_changes(0, 2, 2000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad the game is not reading is still taken out when unplugged", seen_out == 2 && seen_in == 0);
	XInputClose(second);

	/* plugged in again: the lowest free port, motors stopped again */
	long first_sends = g_fake[1].motor_calls;
	g_fake[1].motor_left = 123;
	g_fake[1].plugged_in = 1;
	wait_for_changes(1, 0, 5000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "plugged in again, it takes the lowest free port", seen_in == 1 && seen_out == 0);
	TEST_CHECK("XInputSetState", "and its motors are stopped again",
		g_fake[1].motor_calls == first_sends + 1 && g_fake[1].motor_left == 0);

	/* all four */
	g_fake[2].plugged_in = 1;
	g_fake[3].plugged_in = 1;
	wait_for_changes(2 | 8, 0, 5000, &seen_in, &seen_out);
	bool four = seen_in == (2 | 8);
	for (DWORD port = 0; port < 4; port++)
	{
		HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
		four = four && pad && read_state(pad);
		if (pad)
			XInputClose(pad);
	}
	TEST_CHECK("XInputOpen", "four gamepads fill the four ports", four);
	XInputClose(third);

	/* two go together and one comes back alone: the port it had, not the
	   other's (the library's number 1 is in the first port) */
	DWORD third_port = 4;
	g_fake[3].right_x = 31000;
	for (DWORD port = 0; port < 4; port++)
	{
		HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
		if (pad && read_state(pad) && g_state.Gamepad.sThumbRX == 31000)
			third_port = port;
		if (pad)
			XInputClose(pad);
	}
	DWORD third_bit = third_port < 4 ? 1u << third_port : 0;
	g_fake[1].plugged_in = 0;
	g_fake[3].plugged_in = 0;
	wait_for_changes(0, 1 | third_bit, 2000, &seen_in, &seen_out);
	bool both_out = third_port != 0 && third_port < 4 && seen_out == (1 | third_bit);
	g_fake[3].plugged_in = 1;
	wait_for_changes(third_bit, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "a gamepad that comes back while another is away gets its own port, not the other's",
		both_out && seen_in == third_bit);
	g_fake[1].plugged_in = 1;
	wait_for_changes(1, 0, 3000, &seen_in, &seen_out);
	TEST_CHECK("XGetDeviceChanges", "and the other its own", seen_in == 1);

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

#endif
