/* port/runtime/gamepad_map_test.cpp: gamepads on Linux whose buttons and axes
   do not follow the kernel's layout, read by a line in the form of SDL's game
   controller mappings (gamepad_evdev_maps.c, gamepad_evdev_binds.c). Pads with
   no line follow: the layouts that the kernel's own drivers have beside the
   usual one, and what a second look at the device gives.

   The test answers ioctl calls for two kinds of stand-in (test_event.h).
   - The main run uses links named event0 to event3 in the search folder
     ($HALO2_PORT_INPUT_DIR, which test.py makes empty) to /dev/ptmx,
     /dev/null, /dev/zero and /dev/full. The other runs use only the
     first two. The test knows each by the file its descriptor names.
     The search skips missing or inaccessible devices. The terminal's
     master stays open without sending events.
   - Those for port_evdev_attach are one end of a socket pair, which carries
     the kernel's input events in.
   The lines, the device lists and a condition's variable are set before
   XInitDevices, as the backend reads them once when it starts. Every line
   and pad name here is made up for the test.

   Start at main for the order of the tests. When HALO2_PORT_TEST_MODE
   is set to a nonempty string, run_lines tests a mapping file or a pad
   with no matching line. In the main run, write_lines sets up the maps
   that the tests use. */

#include "test.h"
#include "test_root.h"
#include "test_event.h"
#include "test_gamepad_state.h"
#include "host_input.h"

/* the host's own calls */
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl close(int fd);
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl symlink(const char *target, const char *path);
extern "C" long __cdecl readlink(const char *path, char *buffer, unsigned long size);
extern "C" int __cdecl fcntl(int fd, int command, ...);
#define HOST_F_GETFL 3
#define HOST_O_NONBLOCK 04000
#define HOST_O_WRONLY 01
#define HOST_O_CREAT 0100
#define HOST_O_TRUNC 01000

/* The event codes used here come from linux/input-event-codes.h. */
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
	unsigned char keys[KEY_BYTES];  /* the codes it reports */
	unsigned char axes[ABS_BYTES];
	unsigned char held[KEY_BYTES];  /* the keys down now (EVIOCGKEY) */
	host_absinfo abs[ABS_COUNT];
	bool identified;      /* the scanner asked this device for its ID */
	int asked_keys;       /* EVIOCGKEY calls answered (at plug-in and after SYN_DROPPED) */
	bool could_block;     /* one of them came while a read of the stream could still wait */
};

static stand_in g_pads[64];
static int g_pad_count;
static stand_in *new_pad(const char *file, unsigned short vendor, unsigned short product, unsigned short version,
	const char *name)
{
	stand_in *pad = &g_pads[g_pad_count++];
	test_fill(pad, 0, sizeof(*pad));
	pad->fd = -1;
	pad->file = file;
	pad->id.bustype = HOST_BUS_USB;
	pad->id.vendor = vendor;
	pad->id.product = product;
	pad->id.version = version;
	pad->name = name;
	return pad;
}

static void set_bit(unsigned char *bits, int bit)
{
	bits[bit / 8] |= (unsigned char)(1u << (bit % 8));
}

static void add_key(stand_in *pad, int code)
{
	set_bit(pad->keys, code);
}

static void add_axis(stand_in *pad, int code, long minimum, long maximum, long value)
{
	set_bit(pad->axes, code);
	pad->abs[code].minimum = minimum;
	pad->abs[code].maximum = maximum;
	pad->abs[code].value = value;
}

/* the stand-in a descriptor is, or NULL */
static stand_in *pad_of(int fd)
{
	char path[32], target[64];
	if (fd < 0)
		return 0;
	for (int k = 0; k < g_pad_count; k++)
		if (g_pads[k].fd == fd)
			return &g_pads[k];
	snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
	const long length = readlink(path, target, sizeof(target) - 1);
	target[length > 0 ? length : 0] = 0;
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
extern "C" int __cdecl HOST_IOCTL_ANSWER(int fd, unsigned long request, void *argument)
{
	unsigned long number = request & 0xffff, size = (request >> 16) & 0x3fff;
	stand_in *pad = pad_of(fd);
	if (!pad)
		return HOST_IOCTL_REAL(fd, request, argument);
	unsigned char *bytes = (unsigned char *)argument;
	if (number == HOST_IOCTL_GET_ID)
	{
		__atomic_store_n(&pad->identified, true, __ATOMIC_RELAXED);
		*(host_input_id *)argument = pad->id;
		return 0;
	}
	if (number == HOST_IOCTL_GET_NAME)
		return snprintf((char *)argument, size, "%s", pad->name) + 1;
	if (number == HOST_IOCTL_GET_KEYS_DOWN || number == HOST_IOCTL_GET_KEY_BITS || number == HOST_IOCTL_GET_ABS_BITS)
	{
		const unsigned char *from = number == HOST_IOCTL_GET_KEYS_DOWN ? pad->held : number == HOST_IOCTL_GET_KEY_BITS ? pad->keys : pad->axes;
		unsigned long have = number == HOST_IOCTL_GET_ABS_BITS ? ABS_BYTES : KEY_BYTES;
		test_fill(bytes, 0, size);
		for (unsigned long i = 0; i < size && i < have; i++)
			bytes[i] = from[i];
		if (number == HOST_IOCTL_GET_KEYS_DOWN)
		{
			pad->asked_keys++;
			if (!(fcntl(fd, HOST_F_GETFL) & HOST_O_NONBLOCK))
				pad->could_block = true;
		}
		return (int)size;
	}
	if (number >= HOST_IOCTL_GET_ABS && number < HOST_IOCTL_GET_ABS + ABS_COUNT)
	{
		/* as the kernel does, an axis the device does not report is
		   answered too, with zeros (drivers/input/evdev.c) */
		*(host_absinfo *)argument = pad->abs[number - HOST_IOCTL_GET_ABS];
		return 0;
	}
	return -1; /* no force feedback, nothing else */
}
#endif

/* Sends SYN_REPORT to finish the events already sent. Returns true if
   the gamepad's change counter changes within 10000 tries. On success,
   g_state holds the new state and *counter holds its change counter. */
static bool report(int fd, HANDLE pad, DWORD *counter)
{
	send_event(fd, EV_SYN, SYN_REPORT, 0);
	return next_state(pad, counter);
}

/* Returns true when the game reports a device change and puts the port
   masks in *insertions and *removals. Tries up to 2000 times and sleeps
   one millisecond after each unsuccessful try. */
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
	const int fd = open_event_stream(other);
	if (fd < 0)
		return -1;
	/* the number may have been that of a pad taken out since */
	for (int k = 0; k < g_pad_count; k++)
		if (g_pads[k].fd == fd)
			g_pads[k].fd = -1;
	pad->fd = fd;
	return port_evdev_attach(fd);
}

/* Checks up to 1000 times for A alone among the analog buttons. The backend
   marks the insertion before it reads and publishes what a new pad holds. */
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

/* Checks whether the pad's line binds its button number HELD (the N of bN)
   to the game's A. The stand-in connects to port 3 with that button, the
   key BTN_TRIGGER + HELD, already down.
   The test disconnects it after the read. Returns true if the pad
   connects to port 3, A reads fully down and the game reports removal
   from that port alone. */
static bool a_from(stand_in *pad, int held)
{
	DWORD insertions, removals;
	int other;
	for (int code = BTN_TRIGGER; code <= BTN_TOP; code++)
		add_key(pad, code);
	set_bit(pad->held, BTN_TRIGGER + held);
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

/* Runs one mode of HALO2_PORT_TEST_MODE in place of main's tests. Returns the
   program's exit status, 0 if every check holds and 1 if not.
   The pad has no BTN_A, so it needs a line to get a port. In "editors" and
   "editors-16" the line is in a file as editors of Windows save one, with a
   UTF-8 mark or in UTF-16. In "no-line" no line is for the pad. test.py
   checks what the program says of the lines. */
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
	set_bit(pad->held, BTN_THUMB);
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
		Sleep(2500); /* No insertion should follow in two more searches. */
		changed |= XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) != 0;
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

/* Sets up the lines and settings of the main run, with the files in the folder ROOT. The lines are in the four
   places the backend reads, in its order: the library's file, the library's variable, the port's file, the port's
   variable. Of equal lines for a pad the last read wins. The library is SDL. */
static void write_lines(const char *root)
{
	char path[512];
	write_file(join(path, root, "sdl-maps.txt"),
		"# the library's file\n"
		"03000000333300000100000000000000,Order pad 1,a:b0,platform:Linux,\n"
		/* The file ends with a name checksum that matches none of these pads. */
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
		/* The file ends immediately after the condition's number. */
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
	/* one ignored model also appears among the three on the allow list.
	   A start script that adds to a list that is not there leaves an empty place in front */
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES", ",0x1234/0x0001", 1);
	setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT", ",0x0079/0x0006,, 0x1234/0x0001,0x7777/0x0001", 1);
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
}

/* Checks that the search accepts the pad with a mapping line even though
   it lacks BTN_A. It skips a pad on the ignore list, one missing from the
   list of allowed devices and one with neither BTN_A nor a mapping line. */
static void test_search(const char *input)
{
	DWORD insertions, removals;
	char path[512];
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	stand_in *searched = new_pad("/dev/ptmx", 0x0079, 0x0006, 0x0110, "Search pad");
	for (int code = BTN_TRIGGER; code <= BTN_TOP; code++)
		add_key(searched, code);
	set_bit(searched->held, BTN_THUMB2);
	stand_in *ignored = new_pad("/dev/null", 0x1234, 0x0001, 0, "Ignored pad");
	add_key(ignored, BTN_A);
	add_axis(ignored, ABS_X, 0, 255, 0);
	stand_in *unlisted = new_pad("/dev/zero", 0x7778, 0x0001, 0, "Unlisted pad");
	add_key(unlisted, BTN_A);
	add_axis(unlisted, ABS_X, 0, 255, 0);
	stand_in *unmapped = new_pad("/dev/full", 0x7777, 0x0001, 0, "Unmapped pad");
	add_key(unmapped, BTN_TRIGGER);
	add_key(unmapped, BTN_THUMB);
	symlink("/dev/ptmx", join(path, input, "event0"));
	symlink("/dev/null", join(path, input, "event1"));
	symlink("/dev/zero", join(path, input, "event2"));
	symlink("/dev/full", join(path, input, "event3"));

	XInitDevices(1, device_types);
	bool changed = device_change(&insertions, &removals);
	TEST_CHECK("XGetDeviceChanges", "the search plugs in a pad with no BTN_A that has a line (port 0)",
		changed && insertions == 1 && removals == 0);
	Sleep(1500); /* Watch for an unwanted insertion across the next search. */
	TEST_CHECK("XGetDeviceChanges", "the scanner saw all three rejected devices",
		__atomic_load_n(&ignored->identified, __ATOMIC_RELAXED) && __atomic_load_n(&unlisted->identified, __ATOMIC_RELAXED) &&
		__atomic_load_n(&unmapped->identified, __ATOMIC_RELAXED));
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
	TEST_CHECK("port_evdev_attach", "b3 presses X while Y stays up",
		report(plain_end, pad, counter) && analog_only(0xff, 0xff, 0xff, 0, 0, 0, 0, 0));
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
	TEST_CHECK("port_evdev_attach", "the hat centered clears the pad", g_state.Gamepad.wButtons == 0);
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
	set_bit(plain->held, BTN_THUMB2);
	plain->abs[ABS_X].value = 0;
	plain->abs[ABS_Z].value = 255; /* (as the last event said) */
	int asked = plain->asked_keys;
	send_event(plain_end, EV_SYN, SYN_DROPPED, 0);
	send_event(plain_end, EV_KEY, BTN_THUMB, 1);
	report(plain_end, pad, counter);
	TEST_CHECK("port_evdev_attach", "after SYN_DROPPED a mapped pad reads its device again through its line (b2 down: A; a0 at 0: left)",
		plain->asked_keys == asked + 1 && analog_only(0xff, 0, 0, 0, 0, 0, 0, 0) && g_state.Gamepad.sThumbLX == -32768);
}

/* Checks that a button does not stay down when the kernel forgot the end of its press. The kernel's queue overflowed while
   the program was stopped. One read returns the events after the gap, including the start of a press whose release the
   kernel discards when queried for the keys. All goes in one write so the backend can read these events together.
   BTN_THUMB2, the game's A, is still held from plain_dropped. */
static void plain_dropped_in_the_middle(int plain_end, HANDLE pad, DWORD *counter)
{
	static const struct { unsigned short type, code; int value; } sent[] = {
		{EV_SYN, SYN_DROPPED, 0}, {EV_SYN, SYN_REPORT, 0}, {EV_KEY, BTN_THUMB, 1}, {EV_SYN, SYN_REPORT, 0}};
	enum { SENT = sizeof(sent) / sizeof(sent[0]) };
	host_input_event events[SENT] = {};
	for (int i = 0; i < SENT; i++)
	{
		events[i].type = sent[i].type;
		events[i].code = sent[i].code;
		events[i].value = sent[i].value;
	}
	/* Each report publishes a state, then the second query for the keys
	   publishes the correction. The reader can run between any two.
	   A tap already sampled on the way is allowed for one read only. */
	const DWORD before = *counter;
	bool complete = write(plain_end, events, sizeof(events)) == sizeof(events);
	while (complete && *counter - before < 3)
		complete = next_state(pad, counter);
	TEST_CHECK("port_evdev_attach", "an event older than the keys that the kernel gave after a gap holds no button down",
		complete && SUCCEEDED(XInputGetState(pad, &g_state)) && analog_only(0xff, 0, 0, 0, 0, 0, 0, 0));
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
	plain_dropped_in_the_middle(*plain_end, pad, &counter);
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

/* Checks how the mapping splits one axis between the two triggers.
   It also presses BTN_B, KEY_BACK and the button mapped to Guide together.
   It checks that Back is the only digital button down, A is fully pressed
   and B is released. */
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
		triggers(255, 0));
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
		triggers(127, 0));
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
	/* a thumb that rolls from one button to the other has both down for a moment */
	send_event(halves_end, EV_KEY, BTN_TL, 1);
	report(halves_end, second, second_counter);
	send_event(halves_end, EV_KEY, BTN_TR, 0);
	report(halves_end, second, second_counter);
	TEST_CHECK("port_evdev_attach", "one of two buttons for a stick let go: the other, still held, pushes it", g_state.Gamepad.sThumbRX == 32767);
}

/* the second hat, axes as buttons, and an axis past the hats' codes */
static void halves_buttons(int halves_end, HANDLE second, DWORD *second_counter)
{
	send_event(halves_end, EV_KEY, BTN_TL, 0);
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

/* Checks which of several lines a pad gets. The lines for one pad in write_lines bind A to different buttons. Each pad
   is plugged into port 3 with one button down (a_from), so A is pressed only if the expected line was chosen. */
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
	TEST_CHECK("port_evdev_attach", "the last line is read even without a final newline",
		a_from(new_pad(0, 0x5570, 0x0001, 0, "Last pad"), 1));
	TEST_CHECK("port_evdev_attach", "a line with no platform counts", a_from(new_pad(0, 0x5557, 0x0001, 0, "No platform pad"), 2));
	TEST_CHECK("port_evdev_attach", "a GUID of 31 digits is no line", a_from(new_pad(0, 0x5558, 0x0001, 0, "Short GUID pad"), 3));
	TEST_CHECK("port_evdev_attach", "a device with no vendor and product: its name in the GUID (11 bytes)",
		a_from(new_pad(0, 0, 0, 0, "NoIdsPad"), 1));
	TEST_CHECK("port_evdev_attach", "the bus must agree (a line for another bus read later is not taken)", a_from(new_pad(0, 0x5559, 0x0001, 0, "Bus pad"), 2));
}

static void test_no_line()
{
	stand_in *none = new_pad(0, 0x555c, 0x0001, 0, "No line pad");
	add_key(none, BTN_A);
	add_key(none, BTN_TRIGGER);
	visit v = visit_begin(none);
	send_event(v.other, EV_KEY, BTN_A, 1);
	const bool seen_a = report(v.other, v.handle, &v.counter) && g_state.Gamepad.bAnalogButtons[0] == 0xff;
	TEST_CHECK("port_evdev_attach", "a pad with no line keeps the kernel's layout: its BTN_A event is the game's A", v.plugged && seen_a);
	visit_end(none, &v);
}

/* Checks how the backend reads a pad with no mapping line and the layout
   of the kernel's general Bluetooth driver. The right stick uses ABS_Z
   and ABS_RZ. The triggers use ABS_BRAKE and ABS_GAS. The stand-in
   reports USB as its bus. */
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

/* Checks a pad with no line that has trigger keys and no trigger axes. ABS_Z and ABS_RZ are its right stick, as in
   test_radio_pad, and the keys are the triggers. */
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
	set_bit(both->held, BTN_TL2);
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
	set_bit(digital->held, BTN_TR2);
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

/* whether X, or with Y_HELD Y, is the only analog button held in the report just read, and held all the way */
static bool only_x_or_y(bool y_held)
{
	return y_held ? analog_only(0, 0, 0, 0xff, 0, 0, 0, 0) : analog_only(0, 0, 0xff, 0, 0, 0, 0, 0);
}

/* By default BTN_Y (0x134) gives the game's X on Sony and Nintendo pads and Y on Xbox pads.
   The setting still rules. */
static void test_buttons_by_position()
{
	static const struct { unsigned short vendor, product; const char *swap; bool swap_xy; const char *name; } kinds[] = {
		{0x054c, 0x0ce6, NULL, true, "a PlayStation pad's left button is X and its upper one Y"},
		{0x057e, 0x2009, NULL, true, "a Nintendo pad's left button is X and its upper one Y"},
		{0x045e, 0x02ea, NULL, false, "an Xbox pad's X is X and its Y is Y"},
		{0x054c, 0x0ce6, "0", false, "HALO2_PORT_GAMEPAD_SWAP_XY=0 leaves a PlayStation pad as its driver names it"},
		{0x045e, 0x02ea, "1", true, "HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps an Xbox pad's"},
	};
	for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
	{
		stand_in *kind = new_pad(0, kinds[k].vendor, kinds[k].product, 1, "Position pad");
		static const int face[] = {BTN_A, BTN_B, BTN_X, BTN_Y};
		for (int f = 0; f < 4; f++)
			add_key(kind, face[f]);
		setenv("HALO2_PORT_GAMEPAD_SWAP_XY", kinds[k].swap ? kinds[k].swap : "", 1);
		visit v = visit_begin(kind);
		bool right = v.plugged;
		send_event(v.other, EV_KEY, BTN_Y, 1);
		right = right && report(v.other, v.handle, &v.counter) && only_x_or_y(!kinds[k].swap_xy);
		send_event(v.other, EV_KEY, BTN_Y, 0);
		send_event(v.other, EV_KEY, BTN_X, 1);
		right = right && report(v.other, v.handle, &v.counter) && only_x_or_y(kinds[k].swap_xy);
		TEST_CHECK("port_evdev_attach", kinds[k].name, right);
		visit_end(kind, &v);
	}
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (mode && *mode)
		return run_lines(mode);
	const char *input = getenv("HALO2_PORT_INPUT_DIR"), *root = getenv("HALO2_PORT_ROOT");
	int plain_end, halves_end;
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
	test_buttons_by_position();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
