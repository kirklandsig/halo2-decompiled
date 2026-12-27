/* port/runtime/gamepad_map_test.cpp: tests of the Linux event-device
   backend's maps (gamepad_evdev.c): pads that do not follow the kernel's
   layout, read through a line in the format of SDL's game controller
   mappings. No event device can be made without privileges, so the
   devices are stand-ins whose ioctl calls this test answers (test.py
   links it with the linker's --wrap for the ioctl name the backend's
   object calls, HOST_IOCTL):
   - the device search's: links named event0 to event3 in the search's
     folder ($HALO2_PORT_INPUT_DIR, which test.py makes empty) to /dev/ptmx,
     /dev/null, /dev/fuse and /dev/net/tun, character devices any user may
     open; the test knows each by the file its descriptor names
     (/proc/self/fd), and answers for it as a pad of its choosing. A pty
     master gives no events, so the one the search must plug in stays; a
     read of the other three ends at once (no data, or refused), so one
     plugged in by mistake is taken out again at once, and the game sees
     at least the removal;
   - port_evdev_attach's: one end of a socket pair carries the kernel's
     input events in, and its ioctl calls are answered as another pad's.
   The lines, the device lists and a condition's variable are set before
   XInitDevices, as the backend reads them once when it starts. Every line
   and pad name here is made up for the test. Pads with no line follow:
   the layouts the kernel's own drivers report beside the usual one (the
   right stick on ABS_Z and ABS_RZ, trigger keys beside trigger axes), what
   a re-read of the device gives, and the port a pad comes back to. Then a
   stream that never runs dry (/dev/zero) must not hold the backend's other
   pads up, the search must open each device that is no gamepad once,
   and last it must take two pads in number order (pty slaves stand in
   for them).

   Start at main for the order of the tests. When HALO2_PORT_TEST_MODE
   is set to a nonempty string, run_lines tests a mapping file or a pad
   with no matching line. In the main run, write_lines sets up the maps
   that the tests use. */

#include "test.h"
#include "test_root.h"
#include "host_input.h"

/* the host's own calls */
extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl close(int fd);
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl setenv(const char *name, const char *value, int overwrite);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl symlink(const char *target, const char *path);
extern "C" long __cdecl readlink(const char *path, char *buffer, unsigned long size);
extern "C" int __cdecl socketpair(int domain, int type, int protocol, int fds[2]);
extern "C" unsigned int __cdecl alarm(unsigned int seconds);
extern "C" int __cdecl unlink(const char *path);
extern "C" int __cdecl fcntl(int fd, int command, ...);
extern "C" int __cdecl unlockpt(int fd);
extern "C" int __cdecl ptsname_r(int fd, char *buffer, unsigned long size);
#define HOST_F_GETFL 3
#define HOST_O_RDWR 02
#define HOST_O_NOCTTY 0400
#define HOST_O_NONBLOCK 04000
#define HOST_AF_UNIX 1
#define HOST_SOCK_STREAM 1
#define HOST_O_WRONLY 01
#define HOST_O_CREAT 0100
#define HOST_O_TRUNC 01000

/* the kernel's input event, its device
   identity and an axis's information (linux/input.h), and the codes the
   test uses (linux/input-event-codes.h) */
#include "test_event.h"

struct host_input_id
{
	unsigned short bustype, vendor, product, version;
};

struct host_absinfo
{
	long value, minimum, maximum, fuzz, flat, resolution;
};

enum
{
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3,
	SYN_REPORT = 0, SYN_DROPPED = 3,
	KEY_BACK = 0x9e,
	BTN_TRIGGER = 0x120, BTN_THUMB, BTN_THUMB2, BTN_TOP, BTN_TOP2, BTN_PINKIE, BTN_BASE, BTN_BASE2, BTN_BASE3,
	BTN_BASE4, BTN_BASE5, BTN_BASE6,
	BTN_A = 0x130, BTN_B = 0x131, BTN_X = 0x133, BTN_Y = 0x134, BTN_TL = 0x136, BTN_TR = 0x137,
	BTN_TL2 = 0x138, BTN_TR2 = 0x139, BTN_SELECT = 0x13a, BTN_START = 0x13b,
	ABS_X = 0, ABS_Y = 1, ABS_Z = 2, ABS_RX = 3, ABS_RY = 4, ABS_RZ = 5, ABS_GAS = 9, ABS_BRAKE = 10,
	ABS_HAT0X = 0x10, ABS_HAT0Y = 0x11, ABS_HAT1X = 0x12, ABS_HAT1Y = 0x13, ABS_PRESSURE = 0x18,
	KEY_BYTES = 0x300 / 8, ABS_BYTES = 0x40 / 8, ABS_COUNT = 0x40
};

/* a stand-in pad: what the backend's ioctl calls read of it */
struct stand_in
{
	int fd;               /* a socket's end, or -1 */
	const char *file;     /* or the character device its descriptor names */
	host_input_id id;
	const char *name;
	const char *place;    /* where it is plugged in (EVIOCGPHYS), or NULL */
	const char *serial;   /* its own number (EVIOCGUNIQ), or NULL */
	unsigned char keys[KEY_BYTES];  /* the codes it reports */
	unsigned char axes[ABS_BYTES];
	unsigned char held[KEY_BYTES];  /* the keys down now (EVIOCGKEY) */
	host_absinfo abs[ABS_COUNT];
	int asked_keys;       /* EVIOCGKEY calls answered (at plug-in and after SYN_DROPPED) */
	bool could_block;     /* one of them came while a read of the stream could still wait */
};

static stand_in g_pads[64];
static int g_pad_count;
/* EVIOCGID calls on a stream that is no stand-in: each device the search
   opens and does not know gets one */
static volatile int g_strangers_asked;
/* the files of the first of them, in the order asked */
static char g_stranger_files[100][64];

static stand_in *new_pad(const char *file, unsigned short vendor, unsigned short product, unsigned short version,
	const char *name)
{
	stand_in *pad = &g_pads[g_pad_count++];
	test_fill(pad, 0, sizeof(*pad));
	pad->fd = -1;
	pad->file = file;
	pad->id.bustype = 3;
	pad->id.vendor = vendor;
	pad->id.product = product;
	pad->id.version = version;
	pad->name = name;
	return pad;
}

static void set_bit(unsigned char *bits, int n, bool on)
{
	if (on)
		bits[n / 8] = (unsigned char)(bits[n / 8] | 1 << (n % 8));
	else
		bits[n / 8] = (unsigned char)(bits[n / 8] & ~(1 << (n % 8)));
}

static void add_key(stand_in *pad, int code)
{
	set_bit(pad->keys, code, true);
}

static void add_axis(stand_in *pad, int code, long minimum, long maximum, long value)
{
	set_bit(pad->axes, code, true);
	pad->abs[code].minimum = minimum;
	pad->abs[code].maximum = maximum;
	pad->abs[code].value = value;
}

/* the file a descriptor names, in target (64 letters); false when none */
static bool file_of(int fd, char *target)
{
	char path[32] = "/proc/self/fd/";
	char digits[12];
	int n = 0, i = 14;
	do
		digits[n++] = (char)('0' + fd % 10);
	while ((fd /= 10) != 0);
	while (n)
		path[i++] = digits[--n];
	path[i] = 0;
	long length = readlink(path, target, 63);
	target[length > 0 ? length : 0] = 0;
	return length > 0;
}

/* the stand-in a descriptor is, or NULL */
static stand_in *pad_of(int fd)
{
	char target[64];
	if (fd < 0)
		return 0;
	for (int k = 0; k < g_pad_count; k++)
		if (g_pads[k].fd == fd)
			return &g_pads[k];
	if (!file_of(fd, target))
		return 0;
	/* A system with a private set of terminals has /dev/ptmx as a link.
	   The descriptor names the file the link led to. */
	if (test_same(target, "/dev/pts/ptmx"))
		test_copy(target, "/dev/ptmx");
	for (int k = 0; k < g_pad_count; k++)
		if (g_pads[k].fd < 0 && g_pads[k].file && test_same(g_pads[k].file, target))
			return &g_pads[k];
	return 0;
}

#ifdef HOST_IOCTL
#define TEST_PASTE2(a, b) a##b
#define TEST_PASTE(a, b) TEST_PASTE2(a, b)
extern "C" int __cdecl TEST_PASTE(__real_, HOST_IOCTL)(int fd, unsigned long request, void *argument);
extern "C" int __cdecl TEST_PASTE(__wrap_, HOST_IOCTL)(int fd, unsigned long request, void *argument)
{
	unsigned long number = request & 0xffff, size = (request >> 16) & 0x3fff;
	stand_in *pad = pad_of(fd);
	if (!pad)
	{
		if (number == 0x4502)
		{
			if (g_strangers_asked < 100)
				file_of(fd, g_stranger_files[g_strangers_asked]);
			g_strangers_asked = g_strangers_asked + 1;
		}
		return TEST_PASTE(__real_, HOST_IOCTL)(fd, request, argument);
	}
	unsigned char *bytes = (unsigned char *)argument;
	if (number == 0x4502) /* EVIOCGID */
	{
		*(host_input_id *)argument = pad->id;
		return 0;
	}
	if (number >= 0x4506 && number <= 0x4508) /* EVIOCGNAME, EVIOCGPHYS, EVIOCGUNIQ */
	{
		const char *text = number == 0x4506 ? pad->name : number == 0x4507 ? pad->place : pad->serial;
		if (!text)
			return -1; /* the kernel's ENOENT */
		unsigned long length = test_length(text);
		test_fill(bytes, 0, size);
		for (unsigned long i = 0; i < length && i + 1 < size; i++)
			bytes[i] = (unsigned char)text[i];
		return (int)(length + 1 < size ? length + 1 : size);
	}
	if (number == 0x4518 || number == 0x4521 || number == 0x4523) /* EVIOCGKEY, EVIOCGBIT(EV_KEY), (EV_ABS) */
	{
		const unsigned char *from = number == 0x4518 ? pad->held : number == 0x4521 ? pad->keys : pad->axes;
		unsigned long have = number == 0x4523 ? ABS_BYTES : KEY_BYTES;
		test_fill(bytes, 0, size);
		for (unsigned long i = 0; i < size && i < have; i++)
			bytes[i] = from[i];
		if (number == 0x4518)
		{
			pad->asked_keys++;
			if (!(fcntl(fd, HOST_F_GETFL) & HOST_O_NONBLOCK))
				pad->could_block = true;
		}
		return (int)size;
	}
	if (number >= 0x4540 && number < 0x4540 + ABS_COUNT) /* EVIOCGABS */
	{
		/* as the kernel does, an axis the device does not report is
		   answered too, with zeros (drivers/input/evdev.c) */
		*(host_absinfo *)argument = pad->abs[number - 0x4540];
		return 0;
	}
	return -1; /* no force feedback, nothing else */
}
#endif

static void send_event(int fd, unsigned short type, unsigned short code, long value)
{
	host_input_event event;
	test_fill(&event, 0, sizeof(event));
	event.type = type;
	event.code = code;
	event.value = value;
	write(fd, &event, sizeof(event));
}

static XINPUT_STATE g_state;

/* reads the gamepad until the change counter moves past what it was, at
   most two seconds */
static bool next_state(HANDLE pad, DWORD *counter)
{
	for (long i = 0; i < 2000; i++)
	{
		if (SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.port_change_count != *counter)
		{
			*counter = g_state.port_change_count;
			return true;
		}
		Sleep(1);
	}
	return false;
}

/* Sends SYN_REPORT to finish the events already sent. Returns true if
   the gamepad's change counter changes within 2000 tries. On success,
   g_state holds the new state and *counter holds its change counter. */
static bool report(int fd, HANDLE pad, DWORD *counter)
{
	send_event(fd, EV_SYN, SYN_REPORT, 0);
	return next_state(pad, counter);
}

static bool analog_only(BYTE a0, BYTE a1, BYTE a2, BYTE a3, BYTE a4, BYTE a5, BYTE a6, BYTE a7)
{
	const BYTE *b = g_state.Gamepad.bAnalogButtons;
	return b[0] == a0 && b[1] == a1 && b[2] == a2 && b[3] == a3 && b[4] == a4 && b[5] == a5 && b[6] == a6 && b[7] == a7;
}

/* waits for the game to see the next device change, at most two seconds */
static bool device_change(DWORD *insertions, DWORD *removals)
{
	for (long i = 0; i < 2000; i++)
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, insertions, removals))
			return true;
		Sleep(1);
	}
	return false;
}

/* a stand-in attached through port_evdev_attach on a socket's end; the
   port, -2 while waiting for one, or -1 on failure. *other is the test's end. */
static int attach(stand_in *pad, int *other)
{
	int pair[2];
	socketpair(HOST_AF_UNIX, HOST_SOCK_STREAM, 0, pair);
	/* the number may have been that of a pad taken out since */
	for (int k = 0; k < g_pad_count; k++)
		if (g_pads[k].fd == pair[0])
			g_pads[k].fd = -1;
	pad->fd = pair[0];
	*other = pair[1];
	return port_evdev_attach(pair[0]);
}

/* A alone is down among the analog buttons, within a second: what a new pad
   holds is read before the insertion and handed over just after it */
static bool a_alone_comes(HANDLE pad)
{
	for (long i = 0; i < 1000; i++)
	{
		if (SUCCEEDED(XInputGetState(pad, &g_state)) && analog_only(0xff, 0, 0, 0, 0, 0, 0, 0))
			return true;
		Sleep(1);
	}
	return false;
}

/* plugs a stand-in into port 3 with the key BTN_TRIGGER + held down, reads
   whether the game's A is down (the line bound 'a' to that button), and
   takes it out again */
static bool a_from(stand_in *pad, int held)
{
	DWORD insertions, removals;
	int other;
	for (int code = BTN_TRIGGER; code <= BTN_TOP; code++)
		add_key(pad, code);
	set_bit(pad->held, BTN_TRIGGER + held, true);
	bool plugged = attach(pad, &other) == 3;
	device_change(&insertions, &removals);
	HANDLE handle = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	g_state.Gamepad.bAnalogButtons[0] = 0;
	bool down = plugged && handle && SUCCEEDED(XInputGetState(handle, &g_state)) && g_state.Gamepad.bAnalogButtons[0] == 0xff;
	XInputClose(handle);
	close(other);
	bool removed = device_change(&insertions, &removals) && removals == 8;
	pad->fd = -1;
	return down && removed;
}

/* a pad with no line: BTN_A and the left stick, and what the caller adds */
static stand_in *plain_layout(unsigned short product, const char *name)
{
	stand_in *pad = new_pad(0, 0x7000, product, 0, name);
	add_key(pad, BTN_A);
	add_axis(pad, ABS_X, -32768, 32767, 0);
	add_axis(pad, ABS_Y, -32768, 32767, 0);
	return pad;
}

/* a pad plugged into port 3 for a few reports */
struct visit
{
	HANDLE handle;
	int other;
	DWORD counter;
	bool plugged;
};

static visit visit_begin(stand_in *pad)
{
	DWORD insertions, removals;
	visit v;
	v.plugged = attach(pad, &v.other) == 3;
	device_change(&insertions, &removals);
	v.handle = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	test_fill(&g_state, 0x55, sizeof(g_state));
	v.plugged = v.plugged && SUCCEEDED(XInputGetState(v.handle, &g_state));
	v.counter = g_state.port_change_count;
	return v;
}

static void visit_end(stand_in *pad, visit *v)
{
	DWORD insertions, removals;
	XInputClose(v->handle);
	close(v->other);
	device_change(&insertions, &removals);
	pad->fd = -1;
}

static bool triggers(BYTE left, BYTE right)
{
	return g_state.Gamepad.bAnalogButtons[6] == left && g_state.Gamepad.bAnalogButtons[7] == right;
}

/* takes stand-ins out by closing the test's ends, and waits until the game
   has seen every one go (ports, a bit each) */
static bool unplug(stand_in *const *pads, const int *ends, int count, DWORD ports)
{
	DWORD insertions, removals, gone = 0;
	for (int i = 0; i < count; i++)
		close(ends[i]);
	for (long i = 0; i < 2000 && gone != ports; i++)
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
			gone |= removals;
		else
			Sleep(1);
	}
	for (int i = 0; i < count; i++)
		pads[i]->fd = -1;
	return gone == ports;
}

/* waits until the search has asked this many devices who they are, at most
   four seconds (it searches once a second) */
static void wait_for_strangers(int count)
{
	for (long i = 0; i < 4000 && g_strangers_asked < count; i++)
		Sleep(1);
}

static void write_file(const char *path, const char *text)
{
	int fd = open(path, HOST_O_WRONLY | HOST_O_CREAT | HOST_O_TRUNC, 0644);
	write(fd, text, (unsigned int)test_length(text));
	close(fd);
}

/* a path in a folder, in buffer */
static const char *join(char *buffer, const char *folder, const char *name)
{
	test_copy(buffer, folder);
	unsigned long length = test_length(buffer);
	buffer[length] = '/';
	test_copy(buffer + length + 1, name);
	return buffer;
}

/* Writes one mapping line with a byte order mark and a Windows line ending.
   With wide set, it writes the little-endian UTF-16 mark and adds a zero
   after each byte of the line. This widens the two UTF-8 bytes in the
   pad's name separately. Otherwise it writes the UTF-8 mark and the line
   as it stands. */
static void write_as_an_editor(const char *path, bool wide)
{
	static const char line[] = "03000000777700000100000000000000,Pad \xc3\xa9,a:b1,b:b0,platform:Linux,\r\n";
	char text[512];
	int length = 0;
	for (const char *mark = wide ? "\xff\xfe" : "\xef\xbb\xbf"; *mark; mark++)
		text[length++] = *mark;
	for (const char *letter = line; *letter; letter++)
	{
		text[length++] = *letter;
		if (wide)
			text[length++] = 0;
	}
	int file = open(path, HOST_O_WRONLY | HOST_O_CREAT | HOST_O_TRUNC, 0644);
	write(file, text, (unsigned int)length);
	close(file);
}

/* a pad with no BTN_A and the lines a player gives it; what the program says
   of them is test.py's to check. "editors" and "editors-16": in a file as
   editors of Windows save one; "no-line": nothing in them is for it */
static int run_lines(const char *mode)
{
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	DWORD insertions = 0, removals = 0;
	char path[512];
	const bool wide = test_same(mode, "editors-16"), none = test_same(mode, "no-line");
	stand_in *pad = new_pad("/dev/ptmx", 0x7777, 0x0001, 0, "Pad"), *mouse = new_pad("/dev/null", 0x7777, 0x0002, 0, "Mouse");
	for (int code = BTN_TRIGGER; code <= BTN_TOP; code++)
		add_key(pad, code);
	add_axis(pad, ABS_X, 0, 255, 0);
	add_axis(pad, ABS_Y, 0, 255, 0);
	set_bit(pad->held, BTN_THUMB, true);
	add_key(mouse, 0x110);
	add_axis(mouse, ABS_X, 0, 255, 0);
	add_axis(mouse, ABS_Y, 0, 255, 0);
	symlink("/dev/ptmx", join(path, getenv("HALO2_PORT_INPUT_DIR"), "event0"));
	symlink("/dev/null", join(path, getenv("HALO2_PORT_INPUT_DIR"), "event1"));
	if (!none)
	{
		write_as_an_editor(join(path, getenv("HALO2_PORT_ROOT"), "maps.txt"), wide);
		setenv("HALO2_PORT_GAMEPAD_MAP_FILE", path, 1);
	}
	XInitDevices(1, device_types);
	bool changed = device_change(&insertions, &removals);
	if (none)
	{
		Sleep(2500); /* two more searches */
		TEST_CHECK("XGetDeviceChanges", "a pad with no BTN_A and no line is in no port", !changed);
	}
	else
	{
		HANDLE first = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
		TEST_CHECK("XGetDeviceChanges", wide ? "a file of lines in 16-bit letters is read" : "a file of lines with a mark in front is read",
			changed && insertions == 1 && first && a_alone_comes(first));
		XInputClose(first);
	}
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* the lines, from the four places in the order the backend reads them: the library's file, the library's
   variable, the port's file, the port's variable (of equal lines for a pad the last read wins) */
static void write_lines(const char *root)
{
	char path[512];
	write_file(join(path, root, "sdl-maps.txt"),
		"# the library's file\n"
		"03000000333300000100000000000000,Order pad 1,a:b0,platform:Linux,\n"
		/* the file ends behind the check of a name, which is no pad's here */
		"03000000343300000100000000000000,Order pad 2,a:b0,platform:Linux,crc:beef");
	setenv("SDL_GAMECONTROLLERCONFIG_FILE", path, 1);
	setenv("SDL_GAMECONTROLLERCONFIG",
		"03000000333300000100000000000000,Order pad 1,a:b1,platform:Linux,\n"
		"03000000343300000100000000000000,Order pad 2,a:b1,platform:Linux,", 1);
	write_file(join(path, root, "port-maps.txt"),
		"03000000333300000100000000000000,Order pad 1,a:b2,platform:Linux,\r\n"
		"03000000343300000100000000000000,Order pad 2,a:b2,platform:Linux,\r\n"
		"  # a comment, and an empty line\n"
		"\n"
		/* the file ends behind the condition's number */
		"03000000705500000100000000000000,Last pad,a:b1,platform:Linux,hint:HALO2_TEST_NO_HINT:=1");
	setenv("HALO2_PORT_GAMEPAD_MAP_FILE", path, 1);
	setenv("HALO2_PORT_GAMEPAD_MAP",
		/* the search's pad: a plain HID pad with no BTN_A */
		"03000000790000000600000010010000,Search pad,a:b2,platform:Linux,\n"
		/* the full map of a plain HID pad (attach) */
		"03000000790000000700000010010000,Plain pad,a:b2,b:b1,x:b3,y:b0,back:b8,start:b9,leftshoulder:b4,"
		"rightshoulder:b5,lefttrigger:b6,righttrigger:b7,leftstick:b10,rightstick:b11,leftx:a0,lefty:a1,"
		"rightx:a3,righty:a2,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,platform:Linux,\n"
		/* halves, reversal, an axis as buttons, buttons as an axis, a key
		   below BTN_JOYSTICK, an axis past the hats' codes, hat 1 as the
		   first hat, an element the game has not, and a pad that follows
		   the kernel's layout */
		"03000000111100000100000000010000,Halves pad,a:b1,b:b0,x:b3,y:b2,back:b8,start:b7,guide:b6,"
		"lefttrigger:-a2,righttrigger:+a2,leftx:a0,lefty:a1~,+rightx:b4,-rightx:b5,righty:a6,"
		"dpup:h0.1,dpdown:h0.4,dpleft:-a5,dpright:+a5,leftshoulder:+a3,platform:Linux,\n"
		/* ranks: the version, the order read, the name's check */
		"03000000222200000100000000010000,Version pad,a:b1,platform:Linux,\n"
		"03000000222200000100000000000000,Version pad,a:b0,platform:Linux,\n"
		"03000000333300000100000000000000,Order pad 1,a:b3,platform:Linux,\n"
		"0300626e666600000100000000000000,Check pad,a:b1,platform:Linux,\n"
		"0300efbe666600000100000000000000,Check pad,a:b2,platform:Linux,\n"
		/* platforms, conditions, a GUID that is not one, a name's GUID */
		"03000000444400000100000000000000,Platform pad,a:b0,platform:Linux,\n"
		"03000000444400000100000000000000,Platform pad,a:b1,platform:Windows,\n"
		"03000000555500000100000000000000,Hint pad,a:b1,hint:SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,platform:Linux,\n"
		"03000000555500000100000000000000,Hint pad,a:b0,hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,platform:Linux,\n"
		"03000000565500000100000000000000,Hint pad 2,a:b2,hint:HALO2_TEST_HINT:=0,platform:Linux,\n"
		"03000000565500000100000000000000,Hint pad 2,a:b3,hint:!HALO2_TEST_HINT:=0,platform:Linux,\n"
		"03000000575500000100000000000000,No platform pad,a:b2,\n"
		"0300000058550000010000000000000,Short GUID pad,a:b1,platform:Linux,\n"
		"03000000585500000100000000000000,Short GUID pad,a:b3,platform:Linux,\n"
		"030000004e6f496473506164000000,Bad name pad,a:b2,platform:Linux,\n"
		"030000004e6f49647350616400000000,Name pad,a:b1,platform:Linux,\n"
		"03000000595500000100000000000000,Bus pad,a:b2,platform:Linux,\n"
		"05000000595500000100000000000000,Bus pad,a:b1,platform:Linux,\n"
		/* an axis whose device sends values far outside its range */
		"030000005a5500000100000000000000,Range pad,leftx:a0,platform:Linux,\n", 1);
	setenv("HALO2_TEST_HINT", "1", 1);
	/* the library's device lists: one left out, every other but three */
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES", "0x1234/0x0001", 1);
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "0x0079/0x0006, 0x1234/0x0001,0x7777/0x0001", 1);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
}

/* the search's four devices */
static void test_search(const char *input)
{
	DWORD insertions, removals;
	char path[512];
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	stand_in *searched = new_pad("/dev/ptmx", 0x0079, 0x0006, 0x0110, "Search pad");
	for (int code = BTN_TRIGGER; code <= BTN_TOP; code++)
		add_key(searched, code);
	set_bit(searched->held, BTN_THUMB2, true);
	stand_in *ignored = new_pad("/dev/null", 0x1234, 0x0001, 0, "Ignored pad");
	add_key(ignored, BTN_A);
	stand_in *unlisted = new_pad("/dev/fuse", 0x7778, 0x0001, 0, "Unlisted pad");
	add_key(unlisted, BTN_A);
	stand_in *unmapped = new_pad("/dev/net/tun", 0x7777, 0x0001, 0, "Unmapped pad");
	add_key(unmapped, BTN_TRIGGER);
	add_key(unmapped, BTN_THUMB);
	symlink("/dev/ptmx", join(path, input, "event0"));
	symlink("/dev/null", join(path, input, "event1"));
	symlink("/dev/fuse", join(path, input, "event2"));
	symlink("/dev/net/tun", join(path, input, "event3"));

	XInitDevices(1, device_types);
	bool changed = device_change(&insertions, &removals);
	TEST_CHECK("XGetDeviceChanges", "the search plugs in a pad with no BTN_A that has a line (port 0)",
		changed && insertions == 1 && removals == 0);
	Sleep(1500);
	TEST_CHECK("XGetDeviceChanges",
		"and no other: not one the library's list leaves out, not one its except list does not name, not one with "
		"neither BTN_A nor a line",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));
	HANDLE first = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "the searched pad follows its line: its button 2 (BTN_THUMB2), held, is A",
		first && SUCCEEDED(XInputGetState(first, &g_state)) && analog_only(0xff, 0, 0, 0, 0, 0, 0, 0));
	XInputClose(first);
}

static void plain_buttons(int plain_end, HANDLE pad, DWORD *counter)
{
	send_event(plain_end, EV_KEY, BTN_THUMB2, 1);
	send_event(plain_end, EV_KEY, BTN_THUMB, 1);
	send_event(plain_end, EV_KEY, BTN_TOP, 1);
	send_event(plain_end, EV_KEY, BTN_TRIGGER, 1);
	bool seen = report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "b2, b1, b3, b0 are A, B, X, Y as the line says (and HALO2_PORT_GAMEPAD_SWAP_XY does not swap them)",
		seen && analog_only(0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0));
	send_event(plain_end, EV_KEY, BTN_THUMB2, 0);
	send_event(plain_end, EV_KEY, BTN_THUMB, 0);
	send_event(plain_end, EV_KEY, BTN_TOP, 0);
	send_event(plain_end, EV_KEY, BTN_TRIGGER, 0);
	send_event(plain_end, EV_KEY, BTN_TOP2, 1);
	send_event(plain_end, EV_KEY, BTN_PINKIE, 1);
	send_event(plain_end, EV_KEY, BTN_BASE, 1);
	send_event(plain_end, EV_KEY, BTN_BASE2, 1);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "leftshoulder is white and rightshoulder black; buttons bound to the triggers press them fully",
		analog_only(0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff));
}

/* Checks Back, Start, both stick buttons and the four directions of the
   hat. The shoulder and trigger buttons from plain_buttons are still down
   when this test starts. */
static void plain_hat(int plain_end, HANDLE pad, DWORD *counter)
{
	send_event(plain_end, EV_KEY, BTN_TOP2, 0);
	send_event(plain_end, EV_KEY, BTN_PINKIE, 0);
	send_event(plain_end, EV_KEY, BTN_BASE, 0);
	send_event(plain_end, EV_KEY, BTN_BASE2, 0);
	send_event(plain_end, EV_KEY, BTN_BASE3, 1);
	send_event(plain_end, EV_KEY, BTN_BASE4, 1);
	send_event(plain_end, EV_KEY, BTN_BASE5, 1);
	send_event(plain_end, EV_KEY, BTN_BASE6, 1);
	send_event(plain_end, EV_ABS, ABS_HAT0Y, -1);
	send_event(plain_end, EV_ABS, ABS_HAT0X, 1);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "back, start, the thumbs, and the hat up and right as the pad (0x20 0x10 0x40 0x80 0x01 0x08)",
		g_state.Gamepad.wButtons == (0x20 | 0x10 | 0x40 | 0x80 | 0x01 | 0x08) && analog_only(0, 0, 0, 0, 0, 0, 0, 0));
	send_event(plain_end, EV_KEY, BTN_BASE3, 0);
	send_event(plain_end, EV_KEY, BTN_BASE4, 0);
	send_event(plain_end, EV_KEY, BTN_BASE5, 0);
	send_event(plain_end, EV_KEY, BTN_BASE6, 0);
	send_event(plain_end, EV_ABS, ABS_HAT0Y, 1);
	send_event(plain_end, EV_ABS, ABS_HAT0X, -1);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "the hat down and left (0x02 0x04), the rest released", g_state.Gamepad.wButtons == 0x06);
}

static void plain_sticks(int plain_end, HANDLE pad, DWORD *counter)
{
	send_event(plain_end, EV_ABS, ABS_HAT0Y, 0);
	send_event(plain_end, EV_ABS, ABS_HAT0X, 0);
	send_event(plain_end, EV_ABS, ABS_X, 255);
	send_event(plain_end, EV_ABS, ABS_Y, 0);
	send_event(plain_end, EV_ABS, ABS_RZ, 0);
	send_event(plain_end, EV_ABS, ABS_Z, 255);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "the hat centred clears the pad", g_state.Gamepad.wButtons == 0);
	TEST_CHECK("port_evdev_attach", "a0 right and a1 up (0 of 0-255) are the left stick's +x and +y",
		g_state.Gamepad.sThumbLX == 32767 && g_state.Gamepad.sThumbLY == 32767);
	TEST_CHECK("port_evdev_attach", "a3 (ABS_RZ) is the right stick's x, a2 (ABS_Z) its y: left and down",
		g_state.Gamepad.sThumbRX == -32768 && g_state.Gamepad.sThumbRY == -32768);
	send_event(plain_end, EV_KEY, BTN_A, 1);
	send_event(plain_end, EV_ABS, ABS_RX, 255);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "codes the line does not bind do nothing (BTN_A, ABS_RX)",
		analog_only(0, 0, 0, 0, 0, 0, 0, 0) && g_state.Gamepad.wButtons == 0 && g_state.Gamepad.sThumbLX == 32767);
}

/* the kernel dropped events: what follows up to the next report is skipped, then the device's keys and axes are
   read again */
static void plain_dropped(stand_in *plain, int plain_end, HANDLE pad, DWORD *counter)
{
	set_bit(plain->held, BTN_THUMB2, true);
	plain->abs[ABS_X].value = 0;
	plain->abs[ABS_Z].value = 255; /* (as the last event said) */
	int asked = plain->asked_keys;
	send_event(plain_end, EV_SYN, SYN_DROPPED, 0);
	send_event(plain_end, EV_KEY, BTN_THUMB, 1);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "after SYN_DROPPED a mapped pad reads its device again through its line (b2 down: A; a0 at 0: left)",
		plain->asked_keys == asked + 1 && analog_only(0xff, 0, 0, 0, 0, 0, 0, 0) && g_state.Gamepad.sThumbLX == -32768);
}

/* a plain HID pad: twelve buttons from BTN_TRIGGER, four axes 0-255, a hat. *plain_end: its other end, which stays open */
static void test_plain_pad(int *plain_end)
{
	DWORD insertions, removals, counter;
	stand_in *plain = new_pad(0, 0x0079, 0x0007, 0x0110, "Plain pad");
	for (int code = BTN_TRIGGER; code <= BTN_BASE6; code++)
		add_key(plain, code);
	add_axis(plain, ABS_X, 0, 255, 0);
	add_axis(plain, ABS_Y, 0, 255, 0);
	add_axis(plain, ABS_Z, 0, 255, 0);
	add_axis(plain, ABS_RZ, 0, 255, 0);
	add_axis(plain, ABS_HAT0X, -1, 1, 0);
	add_axis(plain, ABS_HAT0Y, -1, 1, 0);
	TEST_CHECK("port_evdev_attach", "a stream whose device has a line plugs in (port 1)", attach(plain, plain_end) == 1);
	device_change(&insertions, &removals);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	XInputGetState(pad, &g_state);
	counter = g_state.port_change_count;
	plain_buttons(*plain_end, pad, &counter);
	plain_hat(*plain_end, pad, &counter);
	plain_sticks(*plain_end, pad, &counter);
	plain_dropped(plain, *plain_end, pad, &counter);
	XInputClose(pad);
}

/* a pad that follows the kernel's layout: keys KEY_BACK, BTN_A, B, X, Y, TL, TR, SELECT, START (the library's b0 to b7
   from BTN_A, then b8 KEY_BACK); axes X, Y, Z, RX, RY, GAS (a0 to a5), the second hat only (h0) and PRESSURE, past the
   hats' codes (a6, the hats not counted) */
static stand_in * halves_pad()
{
	stand_in *halves = new_pad(0, 0x1111, 0x0001, 0x0100, "Halves pad");
	add_key(halves, KEY_BACK);
	add_key(halves, BTN_A);
	add_key(halves, BTN_B);
	add_key(halves, BTN_X);
	add_key(halves, BTN_Y);
	add_key(halves, BTN_TL);
	add_key(halves, BTN_TR);
	add_key(halves, BTN_SELECT);
	add_key(halves, BTN_START);
	add_axis(halves, ABS_X, -32768, 32767, 0);
	add_axis(halves, ABS_Y, -32768, 32767, 0);
	add_axis(halves, ABS_Z, -32768, 32767, 0);
	add_axis(halves, ABS_RX, -32768, 32767, 0);
	add_axis(halves, ABS_RY, -32768, 32767, 0);
	add_axis(halves, ABS_GAS, -32768, 32767, 0);
	add_axis(halves, ABS_HAT1X, -1, 1, 0);
	add_axis(halves, ABS_HAT1Y, -1, 1, 0);
	add_axis(halves, ABS_PRESSURE, 0, 1023, 512);
	return halves;
}

/* one axis as both triggers */
static void halves_triggers(int halves_end, HANDLE second, DWORD *second_counter)
{
	send_event(halves_end, EV_KEY, BTN_B, 1);
	send_event(halves_end, EV_KEY, KEY_BACK, 1);
	send_event(halves_end, EV_KEY, BTN_SELECT, 1);
	send_event(halves_end, EV_ABS, ABS_Z, -32768);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "the line rules a kernel-layout pad: BTN_B (b1) is A; KEY_BACK, below BTN_JOYSTICK, is b8 (back); guide is nothing",
		g_state.Gamepad.wButtons == 0x20 && g_state.Gamepad.bAnalogButtons[0] == 0xff && g_state.Gamepad.bAnalogButtons[1] == 0);
	TEST_CHECK("port_evdev_attach", "-a2 at its end is the left trigger fully pressed, the right at rest",
		g_state.Gamepad.bAnalogButtons[6] == 255 && g_state.Gamepad.bAnalogButtons[7] == 0);
	send_event(halves_end, EV_KEY, BTN_B, 0);
	send_event(halves_end, EV_KEY, KEY_BACK, 0);
	send_event(halves_end, EV_KEY, BTN_SELECT, 0);
	send_event(halves_end, EV_ABS, ABS_Z, 32767);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "+a2 at its end: the right trigger, and the left one put back at rest",
		analog_only(0, 0, 0, 0, 0, 0, 0, 255) && g_state.Gamepad.wButtons == 0);
	send_event(halves_end, EV_ABS, ABS_Z, -16384);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "-a2 halfway: the left trigger half pressed (127), the right at rest",
		g_state.Gamepad.bAnalogButtons[6] == 127 && g_state.Gamepad.bAnalogButtons[7] == 0);
}

/* an axis turned round, and buttons as an axis */
static void halves_sticks(int halves_end, HANDLE second, DWORD *second_counter)
{
	send_event(halves_end, EV_ABS, ABS_Z, 0);
	send_event(halves_end, EV_ABS, ABS_Y, 32767);
	send_event(halves_end, EV_KEY, BTN_TL, 1);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "a1~ reverses the axis: the device's down is the game's down reversed (up, +32767)",
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[6] == 0);
	TEST_CHECK("port_evdev_attach", "+rightx:b4: the button gives the half's end (+32767)", g_state.Gamepad.sThumbRX == 32767);
	send_event(halves_end, EV_KEY, BTN_TL, 0);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "released, the half's other end (0)", g_state.Gamepad.sThumbRX == 0);
	send_event(halves_end, EV_KEY, BTN_TR, 1);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "-rightx:b5: -32768", g_state.Gamepad.sThumbRX == -32768);
}

/* the second hat, axes as buttons, and an axis past the hats' codes */
static void halves_buttons(int halves_end, HANDLE second, DWORD *second_counter)
{
	send_event(halves_end, EV_KEY, BTN_TR, 0);
	send_event(halves_end, EV_ABS, ABS_HAT1Y, -1);
	send_event(halves_end, EV_ABS, ABS_GAS, -32768);
	send_event(halves_end, EV_ABS, ABS_RX, 32767);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "the second hat is h0 (up); -a5 at its end is dpleft; +a3 at its end is leftshoulder (white)",
		g_state.Gamepad.wButtons == (0x01 | 0x04) && g_state.Gamepad.bAnalogButtons[5] == 0xff);
	send_event(halves_end, EV_ABS, ABS_HAT1Y, 0);
	send_event(halves_end, EV_ABS, ABS_GAS, -8192);
	send_event(halves_end, EV_ABS, ABS_RX, -32768);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "an axis bound to a button is up short of its half's middle (-8192), and up outside its half",
		g_state.Gamepad.wButtons == 0 && g_state.Gamepad.bAnalogButtons[5] == 0);
	send_event(halves_end, EV_ABS, ABS_GAS, 20000);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "+a5 past its middle is dpright", g_state.Gamepad.wButtons == 0x08);
	send_event(halves_end, EV_ABS, ABS_PRESSURE, 1023);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "a6 is ABS_PRESSURE, the hats' codes not counted (0-1023 at its end: the right stick down)",
		g_state.Gamepad.sThumbRY == -32768);
}

/* Checks how the map splits an axis between triggers, reverses an axis
   and maps buttons to axes and axes to buttons. It also checks how the
   map numbers the hat and the axes after it. *halves_end receives the
   test's end of the socket pair, which stays open. */
static void test_halves_pad(int *halves_end)
{
	DWORD insertions, removals, second_counter;
	TEST_CHECK("port_evdev_attach", "a pad that follows the kernel's layout and has a line plugs in (port 2)",
		attach(halves_pad(), halves_end) == 2);
	device_change(&insertions, &removals);
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	XInputGetState(second, &g_state);
	second_counter = g_state.port_change_count;
	halves_triggers(*halves_end, second, &second_counter);
	halves_sticks(*halves_end, second, &second_counter);
	halves_buttons(*halves_end, second, &second_counter);
	XInputClose(second);
}

/* which line a pad gets: plugged into port 3 with one key down, whose bN the line read for it binds to a */
static void test_which_line()
{
	TEST_CHECK("port_evdev_attach", "a line whose version agrees ranks before one read later whose version does not",
		a_from(new_pad(0, 0x2222, 0x0001, 0x0100, "Version pad"), 1));
	TEST_CHECK("port_evdev_attach", "with no version agreeing, the line read last",
		a_from(new_pad(0, 0x2222, 0x0001, 0x0200, "Version pad"), 0));
	TEST_CHECK("port_evdev_attach", "the order read: the port's variable over its file over the library's variable over the library's file",
		a_from(new_pad(0, 0x3333, 0x0001, 0, "Order pad 1"), 3));
	TEST_CHECK("port_evdev_attach", "the port's file over the library's variable and file",
		a_from(new_pad(0, 0x3334, 0x0001, 0, "Order pad 2"), 2));
	TEST_CHECK("port_evdev_attach", "a line whose check is the CRC-16 of the device's name ranks before one read later whose check is another",
		a_from(new_pad(0, 0x6666, 0x0001, 0, "Test pad name"), 1));
	TEST_CHECK("port_evdev_attach", "a line for another platform is left out", a_from(new_pad(0, 0x4444, 0x0001, 0, "Platform pad"), 0));
	TEST_CHECK("port_evdev_attach", "hint:NAME:=1 holds when NAME is not set; hint:!NAME:=1 does not",
		a_from(new_pad(0, 0x5555, 0x0001, 0, "Hint pad"), 1));
	TEST_CHECK("port_evdev_attach", "hint:NAME:=0 holds when NAME is 1; hint:!NAME:=0 does not",
		a_from(new_pad(0, 0x5556, 0x0001, 0, "Hint pad 2"), 2));
	TEST_CHECK("port_evdev_attach", "a file's last line counts with no line end behind it",
		a_from(new_pad(0, 0x5570, 0x0001, 0, "Last pad"), 1));
	TEST_CHECK("port_evdev_attach", "a line with no platform counts", a_from(new_pad(0, 0x5557, 0x0001, 0, "No platform pad"), 2));
	TEST_CHECK("port_evdev_attach", "a GUID of 31 digits is no line", a_from(new_pad(0, 0x5558, 0x0001, 0, "Short GUID pad"), 3));
	TEST_CHECK("port_evdev_attach", "a device with no vendor and product: its name in the GUID (11 bytes)",
		a_from(new_pad(0, 0, 0, 0, "NoIdsPad"), 1));
	TEST_CHECK("port_evdev_attach", "the bus must agree (a line for another bus read later is not taken)", a_from(new_pad(0, 0x5559, 0x0001, 0, "Bus pad"), 2));
}

static void test_no_line()
{
	DWORD insertions, removals;
	stand_in *none = new_pad(0, 0x555c, 0x0001, 0, "No line pad");
	add_key(none, BTN_A);
	add_key(none, BTN_TRIGGER);
	int other;
	bool plugged = attach(none, &other) == 3;
	device_change(&insertions, &removals);
	HANDLE handle = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	send_event(other, EV_KEY, BTN_A, 1);
	DWORD none_counter = 0;
	XInputGetState(handle, &g_state);
	none_counter = g_state.port_change_count;
	bool seen_a = report(other, handle, &none_counter) && g_state.Gamepad.bAnalogButtons[0] == 0xff;
	TEST_CHECK("port_evdev_attach", "a pad with no line keeps the kernel's layout: its BTN_A event is the game's A", plugged && seen_a);
	XInputClose(handle);
	close(other);
	device_change(&insertions, &removals);
}

/* The layouts of the kernel's drivers beside the usual one, on pads with no line: a pad over Bluetooth on the kernel's
   general driver, the right stick on ABS_Z and ABS_RZ, the triggers on ABS_BRAKE and ABS_GAS */
static void test_radio_pad()
{
	stand_in *radio = plain_layout(1, "Radio pad");
	add_key(radio, BTN_TL2);
	add_key(radio, BTN_TR2);
	add_axis(radio, ABS_Z, 0, 65535, 32768);
	add_axis(radio, ABS_RZ, 0, 65535, 32768);
	add_axis(radio, ABS_BRAKE, 0, 1023, 0);
	add_axis(radio, ABS_GAS, 0, 1023, 0);
	visit v = visit_begin(radio);
	TEST_CHECK("port_evdev_attach", "ABS_Z and ABS_RZ beside ABS_BRAKE and ABS_GAS, with no ABS_RX: at rest no trigger is pressed",
		v.plugged && triggers(0, 0) && g_state.Gamepad.sThumbRX == 0 && g_state.Gamepad.sThumbRY == -1);
	send_event(v.other, EV_ABS, ABS_Z, 65535);
	send_event(v.other, EV_ABS, ABS_RZ, 0);
	send_event(v.other, EV_ABS, ABS_BRAKE, 512);
	send_event(v.other, EV_ABS, ABS_GAS, 1023);
	report(v.other, v.handle, &v.counter);
	TEST_CHECK("port_evdev_attach", "and they are the right stick (right and up), the triggers BRAKE and GAS",
		g_state.Gamepad.sThumbRX == 32767 && g_state.Gamepad.sThumbRY == 32767 && triggers(128, 255));
	visit_end(radio, &v);
}

/* the same stick beside trigger keys alone */
static void test_keyed_pad()
{
	stand_in *keyed = plain_layout(2, "Keyed pad");
	add_key(keyed, BTN_TL2);
	add_key(keyed, BTN_TR2);
	add_axis(keyed, ABS_Z, 0, 255, 128);
	add_axis(keyed, ABS_RZ, 0, 255, 128);
	visit v = visit_begin(keyed);
	bool rest = v.plugged && triggers(0, 0);
	send_event(v.other, EV_KEY, BTN_TL2, 1);
	send_event(v.other, EV_ABS, ABS_Z, 0);
	report(v.other, v.handle, &v.counter);
	TEST_CHECK("port_evdev_attach", "ABS_Z and ABS_RZ beside trigger keys, with no ABS_RX: the right stick too, the keys the triggers",
		rest && triggers(0xff, 0) && g_state.Gamepad.sThumbRX == -32768);
	visit_end(keyed, &v);
}

/* Checks that the left trigger's axis determines how far it is pressed even
   when its key follows in the same report, and again after events are lost. */
static void test_both_pad()
{
	stand_in *both = plain_layout(3, "Both pad");
	add_key(both, BTN_TL2);
	add_key(both, BTN_TR2);
	add_axis(both, ABS_RX, 0, 255, 128);
	add_axis(both, ABS_RY, 0, 255, 128);
	add_axis(both, ABS_Z, 0, 255, 0);
	add_axis(both, ABS_RZ, 0, 255, 0);
	visit v = visit_begin(both);
	send_event(v.other, EV_ABS, ABS_Z, 40);
	send_event(v.other, EV_KEY, BTN_TL2, 1);
	report(v.other, v.handle, &v.counter);
	TEST_CHECK("port_evdev_attach", "a trigger's key beside its axis does not press it further than the axis says (40 of 255)",
		v.plugged && triggers(40, 0));
	/* events dropped with the trigger held: the device is read again */
	both->abs[ABS_Z].value = 200;
	set_bit(both->held, BTN_TL2, true);
	send_event(v.other, EV_SYN, SYN_DROPPED, 0);
	report(v.other, v.handle, &v.counter);
	TEST_CHECK("port_evdev_attach", "after SYN_DROPPED a held trigger stays where its axis is (200), though the kernel "
		"answers 0 for the ABS_BRAKE the pad has not", triggers(200, 0));
	visit_end(both, &v);
}

/* a pad with trigger keys and no trigger axis, plugged in with one held */
static void test_digital_pad()
{
	stand_in *digital = plain_layout(4, "Digital pad");
	add_key(digital, BTN_TL2);
	add_key(digital, BTN_TR2);
	add_axis(digital, ABS_RX, -32768, 32767, 0);
	add_axis(digital, ABS_RY, -32768, 32767, 0);
	set_bit(digital->held, BTN_TR2, true);
	visit v = visit_begin(digital);
	TEST_CHECK("port_evdev_attach", "a trigger key held at the plug-in, on a pad with no trigger axis, is pressed",
		v.plugged && triggers(0, 0xff));
	TEST_CHECK("port_evdev_attach", "no read of a stream can wait once the backend's thread may read it",
		digital->asked_keys == 1 && !digital->could_block);
	visit_end(digital, &v);
}

static void test_wild_pad()
{
	stand_in *wild = new_pad(0, 0x555a, 0x0001, 0, "Range pad");
	add_axis(wild, ABS_X, 0, 1, 0);
	visit v = visit_begin(wild);
	send_event(v.other, EV_ABS, ABS_X, 40000);
	report(v.other, v.handle, &v.counter);
	TEST_CHECK("port_evdev_attach", "a mapped axis far past its range's end reads as that end, not the other",
		v.plugged && g_state.Gamepad.sThumbLX == 32767);
	visit_end(wild, &v);
}

/* waits until the pads of these ports are gone from the game, at most two seconds */
static bool take_out(DWORD ports)
{
	DWORD insertions, removals;
	DWORD gone = 0;
	for (long i = 0; i < 2000 && gone != ports; i++)
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
			gone |= removals;
		else
			Sleep(1);
	}
	return gone == ports;
}

/* the port a pad comes back to: ports 1, 2 and 3 are free */
static void test_twins_come_back()
{
	DWORD insertions, removals;
	stand_in *one = plain_layout(5, "Twin pad"), *two = plain_layout(5, "Twin pad"), *new_one = plain_layout(5, "Twin pad");
	one->serial = "00:00:5e:00:53:01";
	two->serial = "00:00:5e:00:53:02";
	new_one->serial = "00:00:5e:00:53:03";
	one->place = two->place = new_one->place = "the same radio";
	stand_in *pads[3] = { one, two, new_one };
	int ends[3];
	bool order = attach(one, &ends[0]) == 1 && attach(two, &ends[1]) == 2;
	device_change(&insertions, &removals);
	bool gone_both = unplug(pads, ends, 2, 6);
	int two_port = attach(two, &ends[1]), one_port = attach(one, &ends[0]);
	device_change(&insertions, &removals);
	TEST_CHECK("port_evdev_attach", "two pads of one kind that go together and come back in the other order keep their ports",
		order && gone_both && two_port == 2 && one_port == 1);
	bool gone_one = unplug(&pads[0], &ends[0], 1, 1u << (one_port & 3));
	bool gone_two = unplug(&pads[1], &ends[1], 1, 1u << (two_port & 3));
	two_port = attach(two, &ends[1]);
	device_change(&insertions, &removals);
	TEST_CHECK("port_evdev_attach", "the second player's pad comes back to the second player's port while the first's is away",
		gone_one && gone_two && two_port == 2);
	int new_port = attach(new_one, &ends[2]);
	one_port = attach(one, &ends[0]);
	device_change(&insertions, &removals);
	TEST_CHECK("port_evdev_attach", "a pad not seen before takes the lowest free port, and one whose port is taken the next",
		new_port == 1 && one_port == 3);
	unplug(pads, ends, 3, 14);
}

/* pads of the kernel's layout whose drivers name X and Y by position: the left button (0x134) is X there; the setting
   still rules */
static void test_buttons_by_position()
{
	static const struct { unsigned short vendor, product; const char *swap; bool left_is_x; const char *name; } kinds[] = {
		{0x054c, 0x0ce6, NULL, true, "a PlayStation pad's left button is X and its upper one Y"},
		{0x057e, 0x2009, NULL, true, "a Nintendo pad's left button is X and its upper one Y"},
		{0x045e, 0x02ea, NULL, false, "an Xbox pad's X is X and its Y is Y"},
		{0x054c, 0x0ce6, "0", false, "HALO2_PORT_GAMEPAD_SWAP_XY=0 leaves a PlayStation pad as its driver names it"},
		{0x045e, 0x02ea, "1", true, "HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps an Xbox pad's"},
	};
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", "", 1);
	for (int k = 0; k < 5; k++)
	{
		stand_in *kind = new_pad(0, kinds[k].vendor, kinds[k].product, 1, "Position pad");
		static const int face[] = {BTN_A, BTN_B, BTN_X, BTN_Y};
		for (int f = 0; f < 4; f++)
			add_key(kind, face[f]);
		setenv("HALO2_PORT_GAMEPAD_SWAP_XY", kinds[k].swap ? kinds[k].swap : "", 1);
		int end, port = attach(kind, &end);
		DWORD count = 0;
		HANDLE handle = port >= 0 ? XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL) : 0;
		bool right = handle && SUCCEEDED(XInputGetState(handle, &g_state));
		count = g_state.port_change_count;
		send_event(end, EV_KEY, BTN_Y, 1);
		right = right && report(end, handle, &count) &&
			(kinds[k].left_is_x ? analog_only(0, 0, 0xff, 0, 0, 0, 0, 0) : analog_only(0, 0, 0, 0xff, 0, 0, 0, 0));
		send_event(end, EV_KEY, BTN_Y, 0);
		send_event(end, EV_KEY, BTN_X, 1);
		right = right && report(end, handle, &count) &&
			(kinds[k].left_is_x ? analog_only(0, 0, 0, 0xff, 0, 0, 0, 0) : analog_only(0, 0, 0xff, 0, 0, 0, 0, 0));
		TEST_CHECK("port_evdev_attach", kinds[k].name, right);
		XInputClose(handle);
		stand_in *const gone[1] = {kind};
		unplug(gone, &end, 1, 1u << (port & 3));
	}
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
}

/* no number of their own: told apart by where they are plugged in */
static void test_wired_pads()
{
	DWORD insertions, removals;
	stand_in *left = plain_layout(6, "Wired pad"), *right = plain_layout(6, "Wired pad");
	left->place = "usb-1/input0";
	right->place = "usb-2/input0";
	right->serial = ""; /* some drivers give an empty one */
	stand_in *wired[2] = { left, right };
	int ends[2];
	bool order = attach(left, &ends[0]) == 1 && attach(right, &ends[1]) == 2;
	device_change(&insertions, &removals);
	bool gone_both = unplug(wired, ends, 2, 6);
	int right_port = attach(right, &ends[1]), left_port = attach(left, &ends[0]);
	device_change(&insertions, &removals);
	TEST_CHECK("port_evdev_attach", "two wired pads with no number of their own keep their ports by where they are plugged in",
		order && gone_both && right_port == 2 && left_port == 1);
	unplug(wired, ends, 2, 6);
}

/* pads whose maker gave each one the same number */
static void test_same_numbers()
{
	DWORD insertions, removals;
	stand_in *first = plain_layout(7, "Same number pad"), *second = plain_layout(7, "Same number pad");
	first->place = "usb-1/input0";
	second->place = "usb-2/input0";
	first->serial = second->serial = "0000000001";
	stand_in *same[2] = { first, second };
	int ends[2];
	bool order = attach(first, &ends[0]) == 1 && attach(second, &ends[1]) == 2;
	device_change(&insertions, &removals);
	bool gone_both = unplug(same, ends, 2, 6);
	int second_port = attach(second, &ends[1]), first_port = attach(first, &ends[0]);
	device_change(&insertions, &removals);
	TEST_CHECK("port_evdev_attach", "two pads with one and the same number keep their ports by where they are plugged in",
		order && gone_both && second_port == 2 && first_port == 1);
	gone_both = unplug(same, ends, 2, 6);
	stand_in *one = plain_layout(5, "Twin pad");
	one->serial = "00:00:5e:00:53:04";
	one->place = "usb-1/input0";
	order = attach(first, &ends[0]) == 1 && attach(one, &ends[1]) == 2;
	device_change(&insertions, &removals);
	stand_in *pads[2] = { first, one };
	gone_both = gone_both && unplug(pads, ends, 2, 6);
	one->place = "usb-3/input0";
	int one_port = attach(one, &ends[1]);
	device_change(&insertions, &removals);
	TEST_CHECK("port_evdev_attach", "a pad with a number of its own keeps its port in another socket too",
		order && gone_both && one_port == 2);
	unplug(&pads[1], &ends[1], 1, 4);
}

/* a stream that never runs dry (/dev/zero: an empty report, again and again) must not hold the backend up: another pad
   plugs in beside it and is read, and the stop of the motors returns. *after_end: that pad's other end, which stays open */
static void test_flood(bool gone, int *after_end)
{
	DWORD insertions, removals;
	int flood_port = port_evdev_attach(open("/dev/zero", 0));
	stand_in *after = new_pad(0, 0x555b, 0x0001, 0, "After the flood");
	add_key(after, BTN_A);
	int after_port = attach(after, after_end);
	TEST_CHECK("port_evdev_attach", "beside a stream that never runs dry (/dev/zero, port 1), another pad plugs in (port 2)",
		gone && flood_port == 1 && after_port == 2);
	device_change(&insertions, &removals);
	HANDLE late = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2, XDEVICE_NO_SLOT, NULL);
	DWORD late_counter = 0;
	XInputGetState(late, &g_state);
	late_counter = g_state.port_change_count;
	send_event(*after_end, EV_KEY, BTN_A, 1);
	TEST_CHECK("port_evdev_attach", "and is read: its BTN_A reaches the game",
		report(*after_end, late, &late_counter) && g_state.Gamepad.bAnalogButtons[0] == 0xff);
	port_gamepad_stop_rumble();
	TEST_CHECK("port_gamepad_stop_rumble", "returns with such a stream plugged in (it needs the backend's lock)", true);
	XInputClose(late);
}

/* Checks that the search opens 70 devices that are not gamepads once
   each, in number order. It must check a device again when its entry
   disappears and comes back. */
static void test_strangers(const char *input)
{
	char path[512];
	enum { STRANGERS = 70 };
	char name[16] = "event100", slave[64];
	static char slaves[STRANGERS][64];
	int made = 0, asked_before = g_strangers_asked, in_order = 0;
	for (int i = 0; i < STRANGERS; i++)
	{
		int master = open("/dev/ptmx", HOST_O_RDWR | HOST_O_NOCTTY);
		name[6] = (char)('0' + i / 10);
		name[7] = (char)('0' + i % 10);
		if (master >= 0 && unlockpt(master) == 0 && ptsname_r(master, slave, sizeof(slave)) == 0 &&
			symlink(slave, join(path, input, name)) == 0)
			made++;
		test_copy(slaves[i], slave);
	}
	wait_for_strangers(asked_before + STRANGERS);
	Sleep(100);
	int first_look = g_strangers_asked;
	Sleep(2400); /* at least one search more */
	int later = g_strangers_asked;
	printf("strangers: %d made, %d opened at first, %d after\n", made, first_look, later - first_look);
	TEST_CHECK("port_evdev_attach", "the search opens each of 70 devices that are no gamepads once, not every second",
		made == STRANGERS && first_look >= STRANGERS && later == first_look);
	for (int i = 0; i < STRANGERS && asked_before + i < 100; i++)
		in_order += test_same(g_stranger_files[asked_before + i], slaves[i]);
	TEST_CHECK("port_evdev_attach", "and takes them by their numbers, so of two pads there at the start the one plugged in first "
		"gets the lower port", in_order == STRANGERS);
	for (int i = 0; i < STRANGERS; i++)
	{
		name[6] = (char)('0' + i / 10);
		name[7] = (char)('0' + i % 10);
		unlink(join(path, input, name));
	}
	Sleep(1500);
	name[6] = name[7] = '0';
	symlink(slave, join(path, input, name));
	wait_for_strangers(later + 1);
	TEST_CHECK("port_evdev_attach", "a device that went and came again is looked at again (its number may be another's now)",
		g_strangers_asked == later + 1);
	unlink(join(path, input, name));
}

/* two pads the search finds at once, whose names' letters sort the other way: event9 gets the lower of the two ports still
   free (2 and 3). Pty slaves again, whose masters are open, so nothing is read of them */
static void test_two_found_together(const char *input)
{
	DWORD insertions, removals;
	char path[512];
	static const char *const names[2] = {"event9", "event10"};
	static char slaves[2][64];
	bool right = device_change(&insertions, &removals) && removals == 4;
	for (int k = 0; k < 2; k++)
	{
		int master = open("/dev/ptmx", HOST_O_RDWR | HOST_O_NOCTTY);
		right = right && master >= 0 && unlockpt(master) == 0 && ptsname_r(master, slaves[k], sizeof(slaves[k])) == 0;
		stand_in *pad = new_pad(slaves[k], 0x7777, 0x0001, 0, "Pair pad");
		add_key(pad, BTN_A);
		add_axis(pad, ABS_RX, -32768, 32767, 1000 + k);
	}
	for (int k = 0; k < 2; k++)
		symlink(slaves[k], join(path, input, names[k]));
	DWORD in = 0;
	for (long i = 0; i < 4000 && in != 12; i++)
	{
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
			in |= insertions;
		else
			Sleep(1);
	}
	for (int k = 0; k < 2; k++)
	{
		HANDLE handle = XInputOpen(XDEVICE_TYPE_GAMEPAD, 2 + k, XDEVICE_NO_SLOT, NULL);
		DWORD first_state = 0; /* the plug-in's own state follows the insertion */
		right = right && handle && next_state(handle, &first_state) && g_state.Gamepad.sThumbRX == 1000 + k;
		XInputClose(handle);
	}
	TEST_CHECK("port_evdev_attach", "two pads found together: event9 gets the lower port, event10 the next", right && in == 12);
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (mode && *mode)
		return run_lines(mode);
	const char *input = getenv("HALO2_PORT_INPUT_DIR"), *root = getenv("HALO2_PORT_ROOT");
	int plain_end, halves_end, after_end;
	/* a backend that keeps its lock (a fault) would hold this test up for
	   good: the host's alarm ends it after two minutes (it takes seconds) */
	alarm(120);
	if (!input || !root)
	{
		printf("FAIL port_evdev_attach test.py sets HALO2_PORT_INPUT_DIR and HALO2_PORT_ROOT\n");
		return 1;
	}
#ifndef HOST_IOCTL
	TEST_CHECK("port_evdev_attach", "test.py names the backend's ioctl (HOST_IOCTL), so the stand-ins answer", false);
#endif
	write_lines(root);
	test_search(input);
	test_plain_pad(&plain_end);
	test_halves_pad(&halves_end);
	test_which_line();
	test_no_line();
	test_radio_pad();
	test_keyed_pad();
	test_both_pad();
	test_digital_pad();
	test_wild_pad();
	close(plain_end);
	close(halves_end);
	bool gone = take_out(6);
	test_twins_come_back();
	test_buttons_by_position();
	test_wired_pads();
	test_same_numbers();
	test_flood(gone, &after_end);
	test_strangers(input);
	close(after_end);
	test_two_found_together(input);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
