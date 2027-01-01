/* port/runtime/gamepad_twice_test.cpp: one gamepad that is there twice, as
   itself and as a device a program made, on the Linux backend
   (gamepad_evdev_twice.c). No real pad is needed. A stand-in's input events
   come through a socket, or it is a pseudo-terminal (pty) in the folder that the backend
   searches, and this test answers what the backend asks of it by ioctl
   (test.py has the linker's --wrap hand those calls over, HOST_IOCTL). The
   test sets each event's timestamp, so a busy PC cannot change the time
   between two presses in the event records. The test still gives the
   backend a limited time to report each change.

   Start at main for the order of the checks. The first run tests the
   device search, then uses timed presses to tell a copy from another
   player's pad. Some checks leave pads connected for the next check.
   The backend also remembers which ports the pads had.

   A second run ("taken", HALO2_PORT_TEST_MODE) has a program's pad beside the
   real one, which the program has closed to everybody else. test.py then looks
   that the log does not ask the player to mend that. If /dev/mem is missing
   or readable, the run skips the real pad and the log check. */

#include "test.h"
#include "test_root.h"
#include "test_event.h"
#include "host_input.h"

extern "C" int __cdecl close(int fd);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl mkdir(const char *path, unsigned int mode);
extern "C" int __cdecl unlink(const char *path);
extern "C" int __cdecl symlink(const char *target, const char *path);
extern "C" long __cdecl readlink(const char *path, char *buffer, unsigned long size);
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
#ifdef PORT_ARM64_32
typedef long long host_time;
#else
typedef long host_time;
#endif
extern "C" int __cdecl clock_gettime(int clock, host_time time[2]);
extern "C" int __cdecl creat(const char *path, unsigned int mode);
extern "C" int __cdecl access(const char *path, int mode);

enum { EV_SYN = 0, EV_KEY = 1, EV_ABS = 3, BTN_A = 0x130, BTN_B = 0x131, ABS_X = 0, ABS_HAT0Y = 0x11, WAITS = -2 };

/* A stand-in gamepad. One on a socket is known by FD, the backend's end,
   which is -1 before it is plugged in. One on a pty is known by FILE, the
   pty's path. */
struct stand_in
{
	int fd;
	int end; /* the test's end */
	char file[64];
	unsigned short vendor, product;
};
static stand_in g_pads[24];
static int g_pad_count;

static stand_in *pad_of(int fd)
{
	char path[32], file[64];
	snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
	long length = readlink(path, file, sizeof(file) - 1);
	file[length > 0 ? length : 0] = 0;
	for (int k = g_pad_count; k-- > 0;)
		if (g_pads[k].fd == fd || (g_pads[k].file[0] && test_same(g_pads[k].file, file)))
			return &g_pads[k];
	return 0;
}

#ifdef HOST_IOCTL
extern "C" int __cdecl HOST_IOCTL_ANSWER(int fd, unsigned long request, void *argument)
{
	const unsigned long number = request & 0xffff, size = (request >> 16) & 0x3fff;
	const stand_in *pad = pad_of(fd);
	if (!pad)
		return HOST_IOCTL_REAL(fd, request, argument);
	if (number == HOST_IOCTL_GET_ID)
	{
		unsigned short *id = (unsigned short *)argument;
		id[0] = HOST_BUS_USB, id[1] = pad->vendor, id[2] = pad->product, id[3] = 1;
		return 0;
	}
	if (number == HOST_IOCTL_SET_CLOCK) /* its events carry the steady clock */
		return 0;
	if (number == HOST_IOCTL_GET_KEYS_DOWN || number == HOST_IOCTL_GET_KEY_BITS || number == HOST_IOCTL_GET_ABS_BITS)
	{
		unsigned char *bytes = (unsigned char *)argument;
		test_fill(bytes, 0, size);
		if (number == HOST_IOCTL_GET_KEY_BITS)
			bytes[BTN_A / 8] = 0xff;
		if (number == HOST_IOCTL_GET_ABS_BITS)
			bytes[0] = 0xff, bytes[ABS_HAT0Y / 8] = 3;
		return (int)size;
	}
	return -1;
}
#endif

/* Adds a stand-in that is not plugged in yet. Through plug, the backend takes
   28de:11ff, the numbers of the pad Steam makes, for a program's pad and any
   other numbers for a real one. For a pad in the searched folder the kernel's
   list counts too (lay_down). */
static stand_in *make(unsigned short vendor, unsigned short product)
{
	stand_in *pad = &g_pads[g_pad_count++];
	pad->fd = -1;
	pad->file[0] = 0;
	pad->vendor = vendor;
	pad->product = product;
	return pad;
}

/* Connects a stand-in through a socket and returns its port number.
   WAITS means the backend accepts the stream but has no port for it yet.
   The backend closes an accepted stream when it ends. Only -1 leaves
   the stream with the caller. */
static int plug(stand_in *pad)
{
	const int fd = open_event_stream(&pad->end);
	if (fd < 0)
		return -1;
	/* A new stream can reuse the descriptor of a disconnected pad. */
	for (int k = 0; k < g_pad_count; k++)
		if (g_pads[k].fd == fd)
			g_pads[k].fd = -1;
	pad->fd = fd;
	return port_evdev_attach(fd);
}

/* the steady clock in milliseconds */
static long now(void)
{
	host_time time[2];
	clock_gettime(1, time);
	return time[0] * 1000 + time[1] / 1000000;
}

/* one event and its report, at a time in milliseconds */
static void send(stand_in *pad, unsigned short type, unsigned short code, long value, long when)
{
	host_input_event events[2] = {{when / 1000, when % 1000 * 1000, type, code, value}, {when / 1000, when % 1000 * 1000, EV_SYN, 0, 0}};
	write(pad->end, events, sizeof(events));
}

/* Collects insertions in g_in and removals in g_out. Each poll counts
   as two milliseconds toward MOST. A mask has a bit for each port, the first port's the
   lowest. Returns true if both masks match WANT_IN and WANT_OUT
   exactly. Stops at the first match unless both wanted masks are zero.
   The caller can inspect both masks even when the result is false. */
static DWORD g_in, g_out;
static bool told(DWORD want_in, DWORD want_out, long most)
{
	g_in = g_out = 0;
	for (long i = 0; i < most; i += 2)
	{
		DWORD insertions, removals;
		if (XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
			g_in |= insertions, g_out |= removals;
		if (want_in | want_out && g_in == want_in && g_out == want_out)
			return true;
		Sleep(2);
	}
	return g_in == want_in && g_out == want_out;
}
/* whether the game is told of no insertions or removals in 75 polls */
static bool nothing_told(void)
{
	return told(0, 0, 150);
}

/* whether the game reads A as down (or up) in a port in up to 1,500 tries */
static bool a_in(int port, bool down)
{
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
	bool right = false;
	for (long i = 0; i < 1500 && pad && !right; i++)
	{
		XINPUT_STATE state;
		right = SUCCEEDED(XInputGetState(pad, &state)) && (state.Gamepad.bAnalogButtons[0] == 0xff) == down;
		if (!right)
			Sleep(2);
	}
	XInputClose(pad);
	return right;
}

/* Whether the game reads A down once in a port and then up. The press was
   over before the pad had the port. */
static bool one_press_in(int port)
{
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
	bool down = false;
	int presses = 0;
	/* The port can become visible before the backend queues the press. */
	for (int i = 0; pad && i < 100 && !(presses && !down); i++)
	{
		XINPUT_STATE state;
		if (!SUCCEEDED(XInputGetState(pad, &state)))
			break;
		const bool now_down = state.Gamepad.bAnalogButtons[0] == 0xff;
		presses += now_down && !down;
		down = now_down;
		if (!presses)
			Sleep(2);
	}
	if (pad)
		XInputClose(pad);
	return presses == 1 && !down;
}

static bool plays(int port)
{
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, port, XDEVICE_NO_SLOT, NULL);
	if (pad)
		XInputClose(pad);
	return pad != NULL;
}

/* a press of A on the real pad, and on the copy LATER milliseconds after it */
static void both(stand_in *pad, stand_in *copy, long when, long later)
{
	send(pad, EV_KEY, BTN_A, 1, when);
	send(copy, EV_KEY, BTN_A, 1, when + later);
	send(pad, EV_KEY, BTN_A, 0, when + 80);
	send(copy, EV_KEY, BTN_A, 0, when + 80 + later);
}

static const char *const g_call = "port_evdev_attach";

/* Creates the device folders under ROOT and tells the backend to search
   ROOT/dev/input. ROOT/sys/class/input holds the kernel's list of devices. */
static void made_folders(const char *root)
{
	static const char *const folders[] = {"/dev", "/dev/input", "/sys", "/sys/class", "/sys/class/input"};
	char path[300];
	for (int k = 0; k < 5; k++)
	{
		snprintf(path, sizeof(path), "%s%s", root, folders[k]);
		mkdir(path, 0755);
	}
	snprintf(path, sizeof(path), "%s/dev/input", root);
	setenv("HALO2_PORT_INPUT_DIR", path, 1);
}

/* Puts a pad among the devices the backend searches. Links NAME in
   dev/input to a new pty, and NAME in the kernel's list to PLACE, by which
   the backend tells a program's pad from a real one. */
static void lay_down(const char *root, stand_in *pad, const char *name, const char *place)
{
	char path[300];
	pad->end = open_test_terminal(pad->file, sizeof(pad->file));
	snprintf(path, sizeof(path), "%s/sys/class/input/%s", root, name);
	symlink(place, path);
	snprintf(path, sizeof(path), "%s/dev/input/%s", root, name);
	symlink(pad->file, path);
}

/* Lays down three pads for the search to find: event3, which a program made,
   and event5 and event7, which are real, one with a cable and one without.
   The search has to take the program's pad after the real ones, though its
   number is the lowest. */
static void searched(const char *root)
{
	static const struct { const char *name, *place; } kinds[3] = {
		{"event3", "../../devices/virtual/input/input9/event3"},
		{"event5", "../../devices/pci0000:00/usb1/1-1/input/input5/event5"},
		{"event7", "../../devices/virtual/misc/uhid/0005:054C:0CE6.0001/input/input7/event7"},
	};
	made_folders(root);
	for (int k = 0; k < 3; k++)
		lay_down(root, make(0x045e, (unsigned short)(0x1000 + k)), kinds[k].name, kinds[k].place);
}

/* Sets up event5 as a gamepad this user cannot read. Returns false if
   /dev/mem is missing or this user can read it. Otherwise it writes the
   gamepad's capabilities, links event5 to /dev/mem and returns true.
   This test needs a real device even on ARM64. Only gamepad_test.cpp
   links the stat wrapper that makes a file look like one. */
static bool closed(const char *root)
{
	static const char *const parts[] = {"", "/device", "/device/capabilities"};
	/* the gamepad's buttons and axes as the kernel lists them: hexadecimal
	   words the size of the reader's long, the lowest codes in the last word
	   (port_evdev_told_bit) */
	static const struct { const char *name, *text; } told[2] = {
		{"key", sizeof(host_time) == 8 ? "7cdb000000000000 0 0 0 0\n" : "7cdb0000 0 0 0 0 0 0 0 0 0\n"}, {"abs", "3003f\n"}};
	char path[300];
	if (access("/dev/mem", 0) != 0 || access("/dev/mem", 4) == 0)
		return false;
	for (int k = 0; k < 3; k++)
	{
		snprintf(path, sizeof(path), "%s/sys/class/input/event5%s", root, parts[k]);
		mkdir(path, 0755);
	}
	for (int k = 0; k < 2; k++)
	{
		snprintf(path, sizeof(path), "%s/sys/class/input/event5/device/capabilities/%s", root, told[k].name);
		const int file = creat(path, 0644);
		write(file, told[k].text, (unsigned int)test_length(told[k].text));
		close(file);
	}
	snprintf(path, sizeof(path), "%s/dev/input/event5", root);
	symlink("/dev/mem", path);
	return true;
}

static int run_taken(const char *root)
{
	made_folders(root);
	lay_down(root, make(0x045e, 0x1000), "event3", "../../devices/virtual/input/input9/event3");
	if (!closed(root))
		printf("NOTE unreadable: not tried, the host has no device that this user may not read\n");
	XInitDevices(0, NULL);
	TEST_CHECK(g_call, "a program's pad plays beside the real one that it has closed", told(1, 0, 6000));
	Sleep(5000); /* No warning should appear even after the three-second grace period. */
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* what the search finds: two real pads and one of a program's */
static void check_search(void)
{
	searched(getenv("HALO2_PORT_ROOT"));
	XInitDevices(0, NULL);
	TEST_CHECK(g_call, "of three pads the search finds, the two real ones play, a wired one and one without a cable", told(3, 0, 6000));
	TEST_CHECK(g_call, "and the one a program made waits, though its number is the lowest", nothing_told() && !plays(2));
	for (int k = 0; k < 3; k++) /* (another program may be given the same ptys next) */
	{
		char path[300];
		snprintf(path, sizeof(path), "%s/event%d", getenv("HALO2_PORT_INPUT_DIR"), 3 + 2 * k);
		unlink(path);
		close(g_pads[k].end);
	}
	told(0, 3, 6000);
}

/* Checks that Steam's copy, known by its numbers, gets no port beside its
   real pad as long as the real pad shares its presses. Both stay plugged in
   for check_another_pad. */
static void check_copy(stand_in *pad, stand_in *copy)
{
	const int port = plug(pad), waits = plug(copy);
	TEST_CHECK(g_call, "a pad plays, and its copy has no port", port == 0 && waits == WAITS && told(1, 0, 3000));
	long t = now() + 3000; /* (three seconds ahead to allow for pauses in this test) */
	for (int i = 0; i < 20; i++)
		both(pad, copy, t + i * 200, 4 + i % 3);
	TEST_CHECK(g_call, "twenty presses that both have bring no second player", a_in(0, false) && nothing_told());
	/* Wait long enough after each press for the backend to give the copy
	   a port if it finds no matching input from the real pad. */
	t = now() + 1000;
	send(copy, EV_KEY, BTN_A, 1, t);
	send(pad, EV_KEY, BTN_A, 1, t + 20);
	TEST_CHECK(g_call, "nor does one that is read from the copy first", a_in(0, true) && told(0, 0, 1600));
	t = now() + 1000;
	send(pad, EV_KEY, BTN_A, 0, t - 400);
	send(copy, EV_KEY, BTN_A, 0, t - 396);
	send(pad, EV_ABS, ABS_X, 32767, t);
	send(copy, EV_KEY, BTN_B, 1, t + 4);
	TEST_CHECK(g_call, "nor one that the program made of a stick's push", told(0, 0, 1600));
	send(copy, EV_KEY, BTN_B, 0, now());
	send(pad, EV_ABS, ABS_X, 0, now());
	t = now() - 1000;
	send(pad, EV_KEY, BTN_A, 1, t);
	send(pad, EV_KEY, BTN_A, 0, t + 100);
	send(pad, EV_KEY, BTN_B, 1, t + 400); /* (the program has no use for this one) */
	send(pad, EV_KEY, BTN_B, 0, t + 500);
	const bool quiet = nothing_told();
	send(copy, EV_KEY, BTN_A, 1, t + 5);
	send(copy, EV_KEY, BTN_A, 0, t + 105);
	TEST_CHECK(g_call, "nor one that is read late, after another press of the pad's", quiet && told(0, 0, 500));
}

/* the same two, where the program's turns out to be another pad */
static void check_another_pad(stand_in *pad, stand_in *copy)
{
	send(copy, EV_KEY, BTN_A, 1, now() - 20000); /* (a time when the real pad had none) */
	TEST_CHECK(g_call, "a press that the real pad has not: it is another pad, and plays", told(2, 0, 3000));
	TEST_CHECK(g_call, "from that press on", a_in(1, true) && a_in(0, false));
	send(copy, EV_KEY, BTN_A, 0, now());
	for (int i = 0; i < 30; i++)
		both(pad, copy, now() - 9000 + i * 200, 5);
	TEST_CHECK(g_call, "and stays, whatever they press together", a_in(1, false) && nothing_told());
	close(copy->end);
	told(0, 2, 3000);
	close(pad->end);
	told(0, 1, 3000);
}

/* Send one matching press and collect any port changes before the next.
   The copy keeps only one press waiting for a match. */
static void matching_press(stand_in *pad, stand_in *copy, long start, int round, DWORD &in, DWORD &out)
{
	both(pad, copy, start + round * 200, 6 + round % 4);
	told(0, 0, 8);
	in |= g_in;
	out |= g_out;
}

/* Checks how the backend tells two players from one player with a copy.
   Both pads start with ports. Varying delays between presses keep them
   separate. A steady delay identifies the copy. The real pad then takes
   the copy's port so the player keeps playing there. */
static void check_distances(stand_in *pad, stand_in *copy)
{
	const long t = now() + 3000; /* (three seconds ahead to allow for pauses in this test) */
	/* Stay within the 150 ms matching window but vary the delay by
	   more than the 40 ms spread allowed for a copy. */
	enum { delay_range_ms = 140 };
	for (int i = 0; i < 30; i++)
		both(pad, copy, t + i * 200, i * 37 % delay_range_ms);
	TEST_CHECK(g_call, "two players who press together, now closer and now further apart, stay two", a_in(0, false) && nothing_told());
	DWORD in = 0, out = 0;
	for (int i = 0; i < 200 && !(in == 2 && out == 3); i++)
		matching_press(pad, copy, t + 10000, i, in, out);
	TEST_CHECK(g_call, "but many presses in a row at one distance: it is the same pad, which goes on in the player's port", in == 2 && out == 3);
	send(pad, EV_KEY, BTN_A, 1, now());
	TEST_CHECK(g_call, "and is read there", a_in(1, true) && !plays(0));
	close(pad->end);
	close(copy->end);
	told(0, 2, 3000);
}

/* Checks a program's pad with no real one there, then a real one that comes
   before and one that comes after the program's has been pressed. Each comes
   back to the port it had: the program's to the second, the real one to the
   first. Ends with check_distances on the two. */
static void check_program_first(void)
{
	stand_in *copy = make(0x28de, 0x11ff), *pad = make(0x045e, 0x02ea);
	int port = plug(copy);
	TEST_CHECK(g_call, "with no real pad there a program's plays at once", port == 1 && told(2, 0, 3000));
	port = plug(pad);
	TEST_CHECK(g_call, "a real pad that comes before anybody has pressed it takes its place", port == 0 && told(1, 2, 3000));
	close(pad->end);
	told(0, 1, 3000);
	send(copy, EV_KEY, BTN_A, 1, now() - 1000);
	send(copy, EV_KEY, BTN_A, 0, now() - 900);
	TEST_CHECK(g_call, "it plays again with its next press once the real one is gone", told(2, 0, 3000));
	TEST_CHECK(g_call, "and the game has that press too, though it is over by then", one_press_in(1));
	pad = make(0x045e, 0x02ea);
	port = plug(pad);
	TEST_CHECK(g_call, "a real pad that comes later has a port of its own, so a friend does not take the player's", port == 0 && told(1, 0, 3000));
	check_distances(pad, copy);
}

/* Checks that a silent pad makes room for a program's pad and gets another
   port on its own first press. KEPT is the silent pad, as one is that a
   program keeps for itself, and SHOWN is the program's pad. IN_PORT records
   which pad has each port at the end. */
static void check_kept(stand_in *in_port[4])
{
	stand_in *kept = make(0x045e, 0x02ea), *shown = make(0x28de, 0x11ff);
	in_port[0] = make(0x045e, 0x02ea);
	in_port[1] = make(0x045e, 0x02ea);
	const bool ports = plug(in_port[0]) == 0 && plug(in_port[1]) == 1 && plug(kept) == 2 && plug(shown) == WAITS && told(7, 0, 3000);
	send(shown, EV_KEY, BTN_A, 1, now() - 1000);
	TEST_CHECK(g_call, "a real pad that has never said anything makes room for the program's, whose press nobody shares",
		ports && told(4, 4, 3000) && a_in(2, true) && !plays(3));
	send(kept, EV_KEY, BTN_A, 1, now() - 500);
	TEST_CHECK(g_call, "and plays in the next port from its own first press on", told(8, 0, 3000) && a_in(3, true));
	in_port[2] = shown;
	in_port[3] = kept;
}

/* one more of a program's pads while four play. It has the second port at the end */
static void check_full(stand_in *in_port[4])
{
	stand_in *fifth = make(0x28de, 0x11ff);
	const bool waits = plug(fifth) == WAITS;
	send(fifth, EV_KEY, BTN_A, 1, now() - 20000); /* (a time when no other pad had a press) */
	send(fifth, EV_KEY, BTN_A, 0, now() - 19900);
	TEST_CHECK(g_call, "a program's pad that is pressed while four play has no port", waits && told(0, 0, 500));
	close(in_port[1]->end);
	const bool gone = told(0, 2, 3000);
	send(fifth, EV_KEY, BTN_A, 1, now() - 19000);
	TEST_CHECK(g_call, "and plays with its next press once one of them is gone", gone && told(2, 0, 3000) && a_in(1, true));
	in_port[1] = fifth;
}

/* Checks that a new pad counts as silent in a port where a pad of another
   model has played, so it makes room for a program's pad too. KEPT and SHOWN
   are as in check_kept. Unplugs the four pads in IN_PORT first. */
static void check_kept_after_another(stand_in *in_port[4])
{
	send(in_port[0], EV_KEY, BTN_A, 1, now());
	const bool played = a_in(0, true);
	for (int k = 0; k < 4; k++)
		close(in_port[k]->end);
	const bool empty = told(0, 15, 3000);
	stand_in *kept = make(0x045e, 0x0b12), *shown = make(0x28de, 0x11ff);
	const bool ports = plug(kept) == 0 && plug(shown) == WAITS && told(1, 0, 3000);
	send(shown, EV_KEY, BTN_A, 1, now() - 20000);
	TEST_CHECK(g_call, "what one pad said in a port does not count for the next one there: that one makes room too",
		played && empty && ports && told(1, 1, 3000) && a_in(0, true) && !plays(1));
	close(kept->end);
	close(shown->end);
	told(0, 1, 3000);
}

/* Checks that the real pad takes its copy's port and the friend's pad
   keeps its own. Once the first real pad leaves, the copy gets a port.
   The friend's pad connects next, then the real pad. The friend's press
   comes 3 ms after the player's in rounds 9 to 13, counted from 0, if
   reached. The backend needs twelve matches in a row with the same pad
   (PORT_EVDEV_COPY_SHARES). */
static void check_friend(void)
{
	stand_in *asleep = make(0x045e, 0x0b20), *copy = make(0x28de, 0x11ff), *friends = make(0x045e, 0x0b13), *pad = make(0x045e, 0x0b20);
	bool ready = plug(asleep) == 0 && plug(copy) == WAITS && told(1, 0, 3000);
	close(asleep->end);
	ready = ready && told(0, 1, 3000);
	send(copy, EV_KEY, BTN_A, 1, now() - 1000);
	send(copy, EV_KEY, BTN_A, 0, now() - 900);
	g_in = 0;
	for (int i = 0; i < 300 && !g_in; i++) /* (it has a port once its press was looked at) */
		told(0, 0, 10);
	const DWORD copy_mask = g_in;
	const int friend_port = plug(friends), real_port = plug(pad);
	ready = ready && copy_mask && friend_port >= 0 && real_port >= 0 && told(1u << friend_port | 1u << real_port, 0, 3000);
	const long t = now() + 3000; /* (three seconds ahead to allow for pauses in this test) */
	DWORD in = 0, out = 0;
	for (int i = 0; i < 200 && !(in && out); i++)
	{
		if (i >= 9 && i < 14)
		{
			send(friends, EV_KEY, BTN_A, 1, t + i * 200 + 3);
			send(friends, EV_KEY, BTN_A, 0, t + i * 200 + 83);
		}
		matching_press(pad, copy, t, i, in, out);
	}
	TEST_CHECK(g_call, "a friend who presses just then too keeps the port, and the player's own pad has the player's",
		ready && in == copy_mask && out == (copy_mask | 1u << real_port) && plays(friend_port));
}

int main()
{
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	test_own_root();
	if (mode && test_same(mode, "taken"))
		return run_taken(getenv("HALO2_PORT_ROOT"));
	check_search();
	stand_in *pad = make(0x045e, 0x02ea), *copy = make(0x28de, 0x11ff);
	check_copy(pad, copy);
	check_another_pad(pad, copy);
	check_program_first();
	stand_in *in_port[4];
	check_kept(in_port);
	check_full(in_port);
	check_kept_after_another(in_port);
	check_friend();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
