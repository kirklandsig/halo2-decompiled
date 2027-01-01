/* port/runtime/gamepad_test.cpp: tests of the Linux event-device backend
   (gamepad_evdev.c) through the calls the game makes. A pipe carries the
   kernel's input events in (port_evdev_attach), and the rumble goes to the
   stand-in device of test_rumble.h. test.py names an empty folder for the
   search (HALO2_PORT_INPUT_DIR), so that it finds nothing of the PC's own.

   A second run ("unreadable", HALO2_PORT_TEST_MODE) checks which unreadable
   devices the backend names in the log. It sets up paths for a gamepad, a
   keyboard that also claims a gamepad button, and forty other devices. On
   ARM64 these are files with mode 000. Elsewhere the check needs /dev/mem
   and /dev/port present and unreadable. The runner checks that the warning
   names the gamepad once and none of the others unless the test skips it.

   A third ("no-files") starts the backend while the program can open no more
   files. test.py reads that the log says why no gamepad plays.

   Start at main for the three runs. In the ordinary run, check_attached
   opens the first stream. The checks that follow use its state in order
   until check_end_of_stream closes it. check_rumble uses the fourth port. */

#include "test.h"
#include "test_root.h"
#include "test_rumble.h"
#include "test_gamepad_state.h"
#include "host_input.h"

/* the host's own calls */
extern "C" int __cdecl ioctl(int fd, unsigned long request, ...);
extern "C" int __cdecl pipe(int fds[2]);
extern "C" int __cdecl dup(int fd);
extern "C" int __cdecl dup2(int from, int to);
extern "C" int __cdecl read(int fd, void *buffer, unsigned int size);
extern "C" char *__cdecl strstr(const char *text, const char *part);
enum { BYTES_WAITING = 0x541b }; /* Linux FIONREAD */
extern "C" int __cdecl mkdir(const char *path, unsigned int mode);
extern "C" int __cdecl symlink(const char *target, const char *path);
extern "C" int __cdecl creat(const char *path, unsigned int mode);

/* The event codes used here come from linux/input-event-codes.h. */
enum
{
	EV_SYN = 0, EV_KEY = 1, EV_ABS = 3,
	SYN_REPORT = 0, SYN_DROPPED = 3,
	BTN_A = 0x130, BTN_B = 0x131, BTN_X = 0x133, BTN_Y = 0x134, BTN_TL = 0x136, BTN_TR = 0x137,
	BTN_TL2 = 0x138, BTN_SELECT = 0x13a, BTN_START = 0x13b, BTN_THUMBL = 0x13d, BTN_THUMBR = 0x13e,
	BTN_DPAD_UP = 0x220, BTN_DPAD_DOWN = 0x221, BTN_DPAD_LEFT = 0x222, BTN_DPAD_RIGHT = 0x223,
	ABS_X = 0, ABS_Y = 1, ABS_Z = 2, ABS_RX = 3, ABS_RY = 4, ABS_RZ = 5, ABS_GAS = 9, ABS_BRAKE = 10,
	ABS_HAT0X = 0x10, ABS_HAT0Y = 0x11
};

/* End the current group of input events so the game sees them together. */
static void report(int fd)
{
	send_event(fd, EV_SYN, SYN_REPORT, 0);
}

/* Print the completion line test.py expects and return the exit status. */
static int finish_gamepad_test()
{
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}

/* ---- a gamepad the user may not read ---- */

/* Creates the folders in NAMES (such as "dev/input") under ROOT, each in the
   one before it, and leaves the path of the last one in PATH. They belong to
   a made-up system. */
static void make_device_folders(char *path, const char *root, const char *names)
{
	test_copy(path, root);
	char *end = path + test_length(path);
	while (*names)
	{
		*end++ = '/';
		while (*names && *names != '/')
			*end++ = *names++;
		*end = 0;
		mkdir(path, 0755);
		names += *names == '/';
	}
}

/* Creates a file with TEXT in the folder PATH. NAME starts with a slash. It
   is added to PATH for the call, and PATH names the folder again afterward. */
static void make_capability_file(char *path, const char *name, const char *text)
{
	char *const end = path + test_length(path);
	test_copy(end, name);
	int file = creat(path, 0644);
	write(file, text, (unsigned int)test_length(text));
	close(file);
	*end = 0;
}

/* Creates at PATH a device that the user may not read. On ARM64 it is a file
   with mode 000. The permission check there is real, and the stat wrapper
   (port/compat/not_x86/gamepad_test_host.c) supplies only the type and
   device number. Other hosts need a real device, so PATH is a link to
   TARGET. */
static void make_unreadable_device(const char *path, const char *target)
{
#ifdef PORT_ARM64_32
	close(creat(path, 0));
#else
	symlink(target, path);
#endif
}

/* Creates an unreadable device named EVENT and writes its KEYS and AXES
   in the folder NAMES. */
static void make_input_device(const char *root, const char *names, const char *target, const char *event, const char *keys, const char *axes)
{
	char path[1024];
	make_device_folders(path, root, "dev/input");
	test_copy(path + test_length(path), event);
	make_unreadable_device(path, target);
	make_device_folders(path, root, names);
	make_capability_file(path, "/key", keys);
	make_capability_file(path, "/abs", axes);
}

/* Adds forty other event paths. Outside ARM64 these link to
   /dev/tty10 through /dev/tty49, which need not exist. */
static void make_other_devices(const char *input)
{
	char path[1024], target[] = "/dev/tty00";
	test_copy(path, input);
	char *name = path + test_length(path);
	test_copy(name, "/event000");
	for (int i = 10; i < 50; i++)
	{
		name[7] = target[8] = (char)('0' + i / 10);
		name[8] = target[9] = (char)('0' + i % 10);
		make_unreadable_device(path, target);
	}
}

/* The first search starts a three-second grace period. Wait for the
   warning itself, then leave stderr with the runner for the rest of
   the test. The runner checks the full log, including any repeats. */
static bool wait_for_warning(int input, int log)
{
	static char text[4096]; /* (a local one of a page would ask for a stack probe, which the test does not link) */
	unsigned used = 0;
	for (DWORD start = GetTickCount(); GetTickCount() - start < 30000 && used < sizeof(text) - 1;)
	{
		int waiting;
		if (ioctl(input, BYTES_WAITING, &waiting) < 0)
			break;
		if (!waiting)
		{
			Sleep(10);
			continue;
		}
		int count = read(input, text + used, sizeof(text) - 1 - used);
		if (count <= 0 || write(log, text + used, count) != count)
			break;
		used += count;
		text[used] = 0;
		if (strstr(text, "(event7) that your account may not read"))
			return true;
	}
	return false;
}

/* Checks that an unreadable gamepad gets no port. The key masks give
   the gamepad its buttons and the keyboard its typing keys and BTN_A.
   The shared button tests whether the backend mistakes a keyboard for
   a gamepad. The axis masks in make_input_device give the gamepad six axes
   and two direction pad axes. The keyboard has none. */
static int run_unreadable()
{
#ifdef PORT_ARM64_32
	/* The kernel groups keys by the reader's long. Button 0x130
	   is bit 48 of word 4 for the host, bit 16 of word 9 below. */
	static const char pad[] = "7cdb000000000000 0 0 0 0\n", keyboard[] = "1000000010000 0 0 0 fffffffe\n";
#else
	static const char pad[] = "7cdb0000 0 0 0 0 0 0 0 0 0\n", keyboard[] = "10000 10000 0 0 0 0 0 0 0 fffffffe\n";
#endif
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	DWORD insertions, removals;
	const char *root = getenv("HALO2_PORT_ROOT");
	char input[1024];
#ifndef PORT_ARM64_32
	/* (4: may it be read; 0: is it there) */
	if (access("/dev/mem", 4) == 0 || access("/dev/port", 4) == 0 || access("/dev/mem", 0) != 0 || access("/dev/port", 0) != 0)
		printf("NOTE unreadable: not tried, the host has no two devices that this user may not read\n");
	else
#endif
	{
		make_input_device(root, "sys/class/input/event7/device/capabilities", "/dev/mem", "/event7", pad, "3003f\n");
		make_input_device(root, "sys/class/input/event8/device/capabilities", "/dev/port", "/event8", keyboard, "0\n");
		make_device_folders(input, root, "dev/input");
		make_other_devices(input);
		setenv("HALO2_PORT_INPUT_DIR", input, 1);
		int messages[2], log = dup(2);
		if (log < 0 || pipe(messages) || dup2(messages[1], 2) < 0)
		{
			TEST_CHECK("XInitDevices", "the test can watch for the warning", false);
			return finish_gamepad_test();
		}
		close(messages[1]);
		XInitDevices(1, device_types);
		const bool warned = wait_for_warning(messages[0], log);
		dup2(log, 2);
		close(log);
		close(messages[0]);
		TEST_CHECK("XInitDevices", "the search reports the unreadable gamepad", warned);
		Sleep(6500); /* No second warning or insertion across two more grace periods. */
		TEST_CHECK("XGetDeviceChanges", "a gamepad that may not be read is in no port",
			!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));
	}
	return finish_gamepad_test();
}

/* Checks that the backend refuses a gamepad when it cannot open any
   more files. It cannot wake a worker thread, so it starts none.
   The limit on open files becomes the lowest free descriptor number, so
   the system has no number left to give out.
   Returns 0 if the check passes and 1 if it fails. */
static int run_no_files()
{
	enum { OPEN_FILES = 7 }; /* the system's number for the limit */
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	host_limit usual[2], full[2];
	int stream[2];
	pipe(stream);
	const int next = dup(0);
	close(next);
	getrlimit(OPEN_FILES, usual);
	full[0] = (host_limit)next;
	full[1] = usual[1];
	setrlimit(OPEN_FILES, full);
	XInitDevices(1, device_types);
	setrlimit(OPEN_FILES, usual);
	TEST_CHECK("port_evdev_attach", "takes no gamepad when the backend could not start", port_evdev_attach(stream[0]) == -1);
	return finish_gamepad_test();
}

/* the checks of a gamepad's stream, in their order; each goes on from the state
   the one before it left. The first gamepad is in port 0: the stream's end that
   the test writes to, the game's handle, and the change counter last read */
static int g_stream;
static HANDLE g_pad;
static DWORD g_counter;

/* waits for a report of the removal of that port alone, passing over other
   reports, for up to ten seconds since the host may be busy */
static bool wait_for_removal(int port)
{
	DWORD insertions, removals;
	for (DWORD start = GetTickCount(); GetTickCount() - start < 10000;)
	{
		if (!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals))
			Sleep(1);
		else if (removals == 1u << port && insertions == 0)
			return true;
	}
	return false;
}

static void check_attached()
{
	DWORD insertions, removals;
	int fds[2];
	pipe(fds);
	g_stream = fds[1];
	int port = port_evdev_attach(fds[0]);
	TEST_CHECK("port_evdev_attach", "plugs the stream into the lowest free port", port == 0);
	TEST_CHECK("port_evdev_attach", "the game sees an insertion on port 0 (input_update_device_changes)",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == (1u << 0) && removals == 0);
	g_pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("port_evdev_attach", "the gamepad opens", g_pad != NULL);
	g_state.port_change_count = 0;
	XInputGetState(g_pad, &g_state);
	g_counter = g_state.port_change_count;
	TEST_CHECK("port_evdev_attach", "a new gamepad reads centered, nothing pressed",
		g_state.Gamepad.wButtons == 0 && analog_only(0, 0, 0, 0, 0, 0, 0, 0) &&
		g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0 && g_state.Gamepad.sThumbRX == 0 && g_state.Gamepad.sThumbRY == 0);
}

/* A, X, the left bumper (white), start, the pad up, the sticks and the triggers
   in one report */
static void check_one_report()
{
	send_event(g_stream, EV_KEY, BTN_A, 1);
	send_event(g_stream, EV_KEY, BTN_X, 1);
	send_event(g_stream, EV_KEY, BTN_TL, 1);
	send_event(g_stream, EV_KEY, BTN_START, 1);
	send_event(g_stream, EV_ABS, ABS_HAT0Y, -1);
	send_event(g_stream, EV_ABS, ABS_X, 32767);
	send_event(g_stream, EV_ABS, ABS_Y, -32768);
	send_event(g_stream, EV_ABS, ABS_RX, -32768);
	send_event(g_stream, EV_ABS, ABS_RY, 32767);
	send_event(g_stream, EV_ABS, ABS_Z, 255);
	send_event(g_stream, EV_ABS, ABS_RZ, 128);
	report(g_stream);
	bool seen = next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "a report reaches XInputGetState", seen);
	TEST_CHECK("port_evdev_attach", "A, X and the left bumper are analog buttons 0, 2 and 5 (A, X, white)",
		analog_only(0xff, 0, 0xff, 0, 0, 0xff, 255, 128));
	TEST_CHECK("port_evdev_attach", "the triggers are analog buttons 6 and 7, 0-255", g_state.Gamepad.bAnalogButtons[6] == 255 && g_state.Gamepad.bAnalogButtons[7] == 128);
	TEST_CHECK("port_evdev_attach", "start and the pad up are digital bits 0x10 and 0x01", g_state.Gamepad.wButtons == 0x11);
	TEST_CHECK("port_evdev_attach", "the left stick right and up reads +x and +y (up positive)",
		g_state.Gamepad.sThumbLX == 32767 && g_state.Gamepad.sThumbLY == 32767);
	TEST_CHECK("port_evdev_attach", "the right stick left and down reads -x and -y",
		g_state.Gamepad.sThumbRX == -32768 && g_state.Gamepad.sThumbRY == -32768);
}

/* nothing shows before the report that ends it */
static void check_unfinished_report()
{
	send_event(g_stream, EV_KEY, BTN_B, 1);
	Sleep(100); /* B must stay up until the report. */
	XInputGetState(g_pad, &g_state);
	TEST_CHECK("port_evdev_attach", "events wait for their report", g_state.Gamepad.bAnalogButtons[1] == 0);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "B is analog button 1", g_state.Gamepad.bAnalogButtons[1] == 0xff);
}

/* what is down is let go, and the remaining buttons except pad left are pressed */
static void check_releases()
{
	send_event(g_stream, EV_KEY, BTN_A, 0);
	send_event(g_stream, EV_KEY, BTN_B, 0);
	send_event(g_stream, EV_KEY, BTN_X, 0);
	send_event(g_stream, EV_KEY, BTN_TL, 0);
	send_event(g_stream, EV_KEY, BTN_START, 0);
	send_event(g_stream, EV_KEY, BTN_Y, 1);
	send_event(g_stream, EV_KEY, BTN_TR, 1);
	send_event(g_stream, EV_KEY, BTN_SELECT, 1);
	send_event(g_stream, EV_KEY, BTN_THUMBL, 1);
	send_event(g_stream, EV_KEY, BTN_THUMBR, 1);
	send_event(g_stream, EV_ABS, ABS_HAT0Y, 1);
	send_event(g_stream, EV_ABS, ABS_HAT0X, 1);
	send_event(g_stream, EV_ABS, ABS_X, 0);
	send_event(g_stream, EV_ABS, ABS_Y, -1);
	send_event(g_stream, EV_ABS, ABS_Z, 0);
	send_event(g_stream, EV_ABS, ABS_RZ, 0);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "Y and the right bumper are analog buttons 3 and 4 (Y, black); releases clear",
		analog_only(0, 0, 0, 0xff, 0xff, 0, 0, 0));
	TEST_CHECK("port_evdev_attach", "back, the thumbs, the pad down and right are bits 0x20, 0x40, 0x80, 0x02, 0x08",
		g_state.Gamepad.wButtons == (0x20 | 0x40 | 0x80 | 0x02 | 0x08));
	TEST_CHECK("port_evdev_attach", "a centered stick reads 0 (the Xbox pads' driver turns every bit of y over, so 0 comes as -1)",
		g_state.Gamepad.sThumbLX == 0 && g_state.Gamepad.sThumbLY == 0);
}

/* the pad as buttons, and triggers as buttons or as the other axes */
static void check_other_codes()
{
	send_event(g_stream, EV_KEY, BTN_Y, 0);
	send_event(g_stream, EV_KEY, BTN_TR, 0);
	send_event(g_stream, EV_KEY, BTN_SELECT, 0);
	send_event(g_stream, EV_KEY, BTN_THUMBL, 0);
	send_event(g_stream, EV_KEY, BTN_THUMBR, 0);
	send_event(g_stream, EV_ABS, ABS_HAT0Y, 0);
	send_event(g_stream, EV_ABS, ABS_HAT0X, 0);
	send_event(g_stream, EV_KEY, BTN_DPAD_LEFT, 1);
	send_event(g_stream, EV_KEY, BTN_DPAD_UP, 1);
	send_event(g_stream, EV_KEY, BTN_TL2, 1);
	send_event(g_stream, EV_ABS, ABS_GAS, 51);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "the pad's buttons are bits 0x04 and 0x01", g_state.Gamepad.wButtons == 0x05);
	TEST_CHECK("port_evdev_attach", "BTN_TL2 is the left trigger, ABS_GAS the right", analog_only(0, 0, 0, 0, 0, 0, 0xff, 51));
	send_event(g_stream, EV_KEY, BTN_DPAD_LEFT, 0);
	send_event(g_stream, EV_KEY, BTN_DPAD_UP, 0);
	send_event(g_stream, EV_KEY, BTN_TL2, 0);
	send_event(g_stream, EV_ABS, ABS_BRAKE, 255);
	send_event(g_stream, EV_ABS, ABS_GAS, 0);
	send_event(g_stream, EV_KEY, BTN_DPAD_DOWN, 1);
	send_event(g_stream, EV_KEY, BTN_DPAD_RIGHT, 1);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "BTN_DPAD_DOWN and _RIGHT are bits 0x02 and 0x08, ABS_BRAKE the left trigger",
		g_state.Gamepad.wButtons == 0x0a && analog_only(0, 0, 0, 0, 0, 0, 0xff, 0));
	send_event(g_stream, EV_KEY, BTN_DPAD_DOWN, 0);
	send_event(g_stream, EV_KEY, BTN_DPAD_RIGHT, 0);
	send_event(g_stream, EV_ABS, ABS_BRAKE, 0);
	report(g_stream);
	next_state(g_pad, &g_counter);
}

/* Checks how the backend handles dropped events and an event split
   across two writes. After SYN_DROPPED it ignores events through the
   next report. It then reads the current state from a real device.
   With a pipe it keeps the last state, so the skipped press must
   leave A released. */
static void check_broken_streams()
{
	send_event(g_stream, EV_SYN, SYN_DROPPED, 0);
	send_event(g_stream, EV_KEY, BTN_A, 1);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "events after SYN_DROPPED wait for the next report", g_state.Gamepad.bAnalogButtons[0] == 0);
	send_event(g_stream, EV_KEY, BTN_A, 1);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "and the following ones count", g_state.Gamepad.bAnalogButtons[0] == 0xff);

	/* an event split across two writes */
	host_input_event split = {0};
	split.type = EV_KEY;
	split.code = BTN_A;
	const unsigned first_bytes = 10;
	write(g_stream, &split, first_bytes);
	/* Wait until the backend has read the fragment before sending the rest.
	   Linux reports the pipe's unread byte count at either end. */
	int waiting = first_bytes;
	for (int i = 0; i < 10000 && waiting; i++)
	{
		if (ioctl(g_stream, BYTES_WAITING, &waiting) < 0)
			break;
		if (waiting)
			Sleep(1);
	}
	TEST_CHECK("port_evdev_attach", "the reader takes the first part on its own", waiting == 0);
	write(g_stream, (char *)&split + first_bytes, sizeof(split) - first_bytes);
	report(g_stream);
	next_state(g_pad, &g_counter);
	TEST_CHECK("port_evdev_attach", "an event that comes in two parts counts once whole", g_state.Gamepad.bAnalogButtons[0] == 0);
}

/* a second gamepad, attached with the X and Y swap, and all four ports taken.
   Gives the end of the fourth stream that the test writes to */
static int check_more_gamepads()
{
	DWORD insertions, removals;
	int more[3][2];
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "1", 1);
	pipe(more[0]);
	TEST_CHECK("port_evdev_attach", "a second gamepad takes port 1", port_evdev_attach(more[0][0]) == 1);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("port_evdev_attach", "an insertion on port 1", insertions == (1u << 1));
	HANDLE second = XInputOpen(XDEVICE_TYPE_GAMEPAD, 1, XDEVICE_NO_SLOT, NULL);
	DWORD second_counter = 0;
	XInputGetState(second, &g_state);
	second_counter = g_state.port_change_count;
	send_event(more[0][1], EV_KEY, BTN_X, 1);
	report(more[0][1]);
	next_state(second, &second_counter);
	TEST_CHECK("port_evdev_attach", "HALO2_PORT_GAMEPAD_SWAP_XY=1 makes BTN_X the game's Y", analog_only(0, 0, 0, 0xff, 0, 0, 0, 0));
	XInputGetState(g_pad, &g_state);
	TEST_CHECK("port_evdev_attach", "each gamepad keeps its own state", g_state.Gamepad.bAnalogButtons[3] == 0);

	pipe(more[1]);
	pipe(more[2]);
	TEST_CHECK("port_evdev_attach", "ports 2 and 3", port_evdev_attach(more[1][0]) == 2 && port_evdev_attach(more[2][0]) == 3);
	int extra[2];
	pipe(extra);
	TEST_CHECK("port_evdev_attach", "a fifth gamepad finds no port (-1)", port_evdev_attach(extra[0]) == -1);
	close(extra[0]);
	close(extra[1]);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	XInputClose(second);
	return more[2][1];
}

/* the end of a stream (an unplugged device) is a removal */
static void check_end_of_stream()
{
	DWORD insertions, removals;
	int fds[2];
	close(g_stream);
	TEST_CHECK("port_evdev_attach", "the end of the stream is a removal on its port", wait_for_removal(0));
	TEST_CHECK("port_evdev_attach", "XInputGetState then fails (not SUCCEEDED)", !SUCCEEDED(XInputGetState(g_pad, &g_state)));
	XInputClose(g_pad);
	pipe(fds);
	TEST_CHECK("port_evdev_attach", "the freed port is taken again", port_evdev_attach(fds[0]) == 0);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals); /* (or the next wait may find this insertion beside its removal) */
}

/* a stream open for reading only whose device reports FF_RUMBLE, in port 3: no
   rumble (the start of an effect is an event written to it) */
static void check_read_only()
{
	DWORD insertions, removals;
	int readonly[2];
	pipe(readonly);
	g_device.readonly = readonly[0];
	const bool attached = port_evdev_attach(readonly[0]) == 3;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	HANDLE quiet = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	XINPUT_FEEDBACK asked;
	test_fill(&asked, 0, sizeof(asked));
	asked.Rumble.wLeftMotorSpeed = 0x7000;
	XInputSetState(quiet, &asked);
	Sleep(100); /* A read-only stream must get no upload. */
	TEST_CHECK("XInputSetState", "a stream open for reading only gets no effect, whatever its device reports",
		attached && g_device.readonly_uploads == 0);
	XInputClose(quiet);
	close(readonly[1]);
	TEST_CHECK("XInputSetState", "and leaves its port", wait_for_removal(3));
	g_device.readonly = -1;
}

/* the speeds the game asks for, as the stand-in device in port 3 gets them.
   *FEEDBACK is the game's own record of them, which it hands over again.
   Returns the expected ID of the replacement effect. */
static int check_effects(HANDLE rumbler, XINPUT_FEEDBACK *feedback)
{
	const int first_id = g_device.next_id, replacement_id = first_id + 1;
	unsigned short code = 0;
	long value = -1;
	test_fill(feedback, 0, sizeof(*feedback));
	feedback->Rumble.wLeftMotorSpeed = 0x8000;
	feedback->Rumble.wRightMotorSpeed = 0x1000;
	XInputSetState(rumbler, feedback);
	bool sent = device_event(true, &code, &value);
	TEST_CHECK("XInputSetState", "the speeds reach the device: a new rumble effect (EVIOCSFF, id -1), then played (EV_FF, 1)",
		sent && g_device.uploads == 1 && g_device.last.type == HOST_FF_RUMBLE && g_device.last.id == -1 &&
		code == first_id && value == 1);
	TEST_CHECK("XInputSetState", "the left motor is the strong magnitude, the right the weak one",
		g_device.last.strong_magnitude == 0x8000 && g_device.last.weak_magnitude == 0x1000);
	TEST_CHECK("XInputSetState", "the effect lasts past the 30 s refresh, within Linux's 32,767 ms limit, with no delay",
		g_device.last.replay_length > 30000 && g_device.last.replay_length <= 32767 && g_device.last.replay_delay == 0);

	feedback->Rumble.wLeftMotorSpeed = 0;
	feedback->Rumble.wRightMotorSpeed = 0x2000;
	XInputSetState(rumbler, feedback);
	sent = device_event(true, &code, &value);
	TEST_CHECK("XInputSetState", "new speeds change the same effect (its id) and play it again",
		sent && g_device.uploads == 2 && g_device.last.id == first_id && g_device.last.strong_magnitude == 0 &&
		g_device.last.weak_magnitude == 0x2000 && code == first_id && value == 1);

	XInputSetState(rumbler, feedback);
	Sleep(100); /* Repeated speeds must send nothing. */
	TEST_CHECK("XInputSetState", "the same speeds again send nothing", !device_event(false, &code, &value) && g_device.uploads == 2);

	feedback->Rumble.wRightMotorSpeed = 0;
	XInputSetState(rumbler, feedback);
	sent = device_event(true, &code, &value);
	TEST_CHECK("XInputSetState", "both speeds 0 stop the effect (EV_FF, 0) with no upload",
		sent && code == first_id && value == 0 && g_device.uploads == 2);

	/* The stand-in rejects an update of the old effect, so the backend
	   uploads a new one. */
	g_device.forgotten = true;
	feedback->Rumble.wLeftMotorSpeed = 0x4000;
	XInputSetState(rumbler, feedback);
	sent = device_event(true, &code, &value);
	TEST_CHECK("XInputSetState", "an effect the device no longer has is uploaded anew and played",
		sent && g_device.forgotten_effect_updates == 1 && g_device.uploads == 3 && g_device.last.id == -1 && code == replacement_id && value == 1);
	return replacement_id;
}

/* every motor off, before the call returns; then a device that refuses every
   upload: three sends (each tries the known effect, then a new one), then no
   more */
static void check_stop_and_refusals(HANDLE rumbler, XINPUT_FEEDBACK *feedback, int replacement_id)
{
	unsigned short code = 0;
	long value = -1;
	port_gamepad_stop_rumble();
	bool sent = device_event(false, &code, &value);
	TEST_CHECK("port_gamepad_stop_rumble", "the device has the stop when the call returns", sent && code == replacement_id && value == 0);
	Sleep(100); /* Nothing should follow the stop. */
	TEST_CHECK("port_gamepad_stop_rumble", "and nothing more follows", !device_event(false, &code, &value) && g_device.uploads == 3);

	g_device.refusing = true;
	feedback->Rumble.wLeftMotorSpeed = 0x1111;
	XInputSetState(rumbler, feedback);
	for (int i = 0; i < 10000 && __atomic_load_n(&g_device.rejected_uploads, __ATOMIC_ACQUIRE) < 6; i++)
		Sleep(1);
	const int rejected_uploads = __atomic_load_n(&g_device.rejected_uploads, __ATOMIC_ACQUIRE);
	Sleep(100); /* Watch for a seventh upload after the third failed send. */
	TEST_CHECK("XInputSetState", "a device that refuses the speeds three times in a row is not asked again",
		rejected_uploads == 6 && __atomic_load_n(&g_device.rejected_uploads, __ATOMIC_ACQUIRE) == 6 && !device_event(false, &code, &value));
	DWORD rumbler_counter;
	XInputGetState(rumbler, &g_state);
	rumbler_counter = g_state.port_change_count;
	send_event(g_device.other, EV_KEY, BTN_A, 1);
	report(g_device.other);
	TEST_CHECK("XInputSetState", "and its buttons go on as before",
		next_state(rumbler, &rumbler_counter) && g_state.Gamepad.bAnalogButtons[0] == 0xff);
}

/* the rumble, on the stand-in device in port 3 (closes FOURTH to free it first).
   None of the pipes above took it (each is open for reading only) */
static void check_rumble(int fourth)
{
	DWORD insertions, removals;
	XINPUT_FEEDBACK feedback;
	TEST_CHECK("XInputSetState", "no effect was uploaded to a stream that does not take rumble", g_device.other_uploads == 0);
	close(fourth);
	TEST_CHECK("XInputSetState", "the fourth port is free", wait_for_removal(3));
	check_read_only();
	open_rumble_device();
#ifndef HOST_IOCTL
	TEST_CHECK("XInputSetState", "test.py names the backend's ioctl (HOST_IOCTL), so the stand-in device answers", false);
#endif
	TEST_CHECK("XInputSetState", "the stand-in device plugs into the freed port 3", port_evdev_attach(g_device.fd) == 3);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	HANDLE rumbler = XInputOpen(XDEVICE_TYPE_GAMEPAD, 3, XDEVICE_NO_SLOT, NULL);
	const int replacement_id = check_effects(rumbler, &feedback);
	check_stop_and_refusals(rumbler, &feedback, replacement_id);
	XInputClose(rumbler);
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	if (mode && test_same(mode, "unreadable"))
		return run_unreadable();
	if (mode && test_same(mode, "no-files"))
		return run_no_files();
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	DWORD insertions, removals;

	/* set before the backend's thread starts, so the later change only
	   replaces the value */
	setenv("HALO2_PORT_GAMEPAD_SWAP_XY", "0", 1);
	XInitDevices(1, device_types);
	Sleep(50); /* Watch for a spurious insertion. */
	TEST_CHECK("port_evdev_attach", "the device search finds no gamepad in an empty folder",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));

	check_attached();
	check_one_report();
	check_unfinished_report();
	check_releases();
	check_other_codes();
	check_broken_streams();
	const int fourth = check_more_gamepads();
	check_end_of_stream();
	check_rumble(fourth);

	return finish_gamepad_test();
}
