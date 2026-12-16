/* port/runtime/gamepad_script_test.cpp: tests of the scripted gamepad
   (gamepad_script.c) through the game's declarations. The test writes a
   script, names it with HALO2_PORT_GAMEPAD_SCRIPT and calls XInitDevices as
   the game does; the game's XGetDeviceChanges, XInputOpen and
   XInputGetState must then see a gamepad in the first port, each step's
   buttons and sticks at its time (read half a step after it), a removal
   and an insertion where the script unplugs and plugs it, and the lines
   the script cannot read left out. Then its taps: a tap's button stays
   down until the game's next read and goes up after it, however late
   that read comes, and a tap waits for the one before it to be pressed,
   released and read. Before the script starts, a claim of a free port
   (as the window makes at the game's first frame) is given the second
   port, not the script's. Steps are 0.4 s apart, so a busy host has 0.2 s
   either side; after a tap's read the test waits 0.2 s for its release. */

#include "test.h"
#include "host_input.h"

/* the host's own calls: POSIX's on Linux (ELF); on Windows the C
   library's (msvcrt.dll), whose open flags differ (and need binary mode);
   setenv is test.h's */
extern "C" char *__cdecl getenv(const char *name);
#ifdef __ELF__
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl close(int fd);
enum { HOST_O_WRONLY = 1, HOST_O_CREAT = 0x40, HOST_O_TRUNC = 0x200 };
#else
extern "C" int __cdecl _open(const char *path, int flags, ...);
extern "C" int __cdecl _write(int fd, const void *data, unsigned int size);
extern "C" int __cdecl _close(int fd);
enum { HOST_O_WRONLY = 1, HOST_O_CREAT = 0x100, HOST_O_TRUNC = 0x200, HOST_O_BINARY = 0x8000 };
static int open(const char *path, int flags, int mode) { return _open(path, flags | HOST_O_BINARY, mode); }
static int write(int fd, const void *data, unsigned int size) { return _write(fd, data, size); }
static int close(int fd) { return _close(fd); }
#endif

/* the game declares the counter itself (unknown_2da0d0.cpp) */
extern "C" int __stdcall QueryPerformanceCounter(__int64 *count);
extern "C" int __stdcall QueryPerformanceFrequency(__int64 *frequency);

/* a folder's path and a name (the root is far shorter than the buffers) */
static void join(char *path, const char *folder, const char *name)
{
	test_copy(path, folder);
	test_copy(path + test_length(path), name);
}

static bool write_file(const char *path, const char *text)
{
	int fd = open(path, HOST_O_WRONLY | HOST_O_CREAT | HOST_O_TRUNC, 0644);
	if (fd < 0)
		return false;
	bool ok = write(fd, text, (unsigned int)test_length(text)) == (int)test_length(text);
	close(fd);
	return ok;
}

static __int64 g_start, g_frequency;

/* seconds since the script started */
static double now()
{
	__int64 count;
	QueryPerformanceCounter(&count);
	return (double)(count - g_start) / (double)g_frequency;
}

static void wait_until(double at)
{
	while (now() < at)
		Sleep(5);
}

static XINPUT_STATE g_state;

static bool read_state(HANDLE pad)
{
	test_fill(&g_state, 0, sizeof(g_state));
	return SUCCEEDED(XInputGetState(pad, &g_state));
}

static bool state_is(unsigned short buttons, int analog_index, BYTE analog_value, short lx, short ly, short rx, short ry)
{
	for (int i = 0; i < 8; i++)
		if (g_state.Gamepad.bAnalogButtons[i] != (i == analog_index ? analog_value : 0))
			return false;
	return g_state.Gamepad.wButtons == buttons && g_state.Gamepad.sThumbLX == lx && g_state.Gamepad.sThumbLY == ly &&
		g_state.Gamepad.sThumbRX == rx && g_state.Gamepad.sThumbRY == ry;
}

/* the script the replay checks follow (times in seconds after the start) */
static const char g_script[] =
	"# the replay test's script\n"
	"0.4   down a-button\n"
	"0.8   up a-button            # an up and a down at one time:\n"
	"0.8   down dpad-up           # one state\n"
	"1.2   press start-button 0.4\n"
	"+0.8  stick left 0.5 -1      # at 2.0\n"
	"2.4   stick right -1 1\n"
	"2.4   down left-trigger 0.5\n"
	"\n"
	"2.8   release\n"
	"3.2   unplug\n"
	"3.6   plug\n"
	"3.6   press b-button 0.8\n"
	"5.0   tap x-button           # read at 5.2: up after it\n"
	"5.6   tap dpad-down          # read only at 6.2: down until then\n"
	"6.6   tap a-button           # read at 7.2\n"
	"6.8   tap b-button           # waits for A's read and its release's\n";

/* a script with lines it cannot read: 4 good lines (5 steps) */
static const char g_bad_script[] =
	"1 press a-button\n"
	"2 press a-buton\n"
	"x down b-button\n"
	"3 jump\n"
	"4 stick left 2 0\n"
	"5 stick middle 0 0\n"
	"6 down left-trigger 0.25\n"
	"7 down start-button 1 2\n"
	"+1 release\n"
	"9 unplug   # a comment\n";

int main()
{
	char path[1024], bad_path[1024], missing[1024];
	const char *root = getenv("HALO2_PORT_ROOT");
	join(path, root ? root : ".", "/script.txt");
	join(bad_path, root ? root : ".", "/bad_script.txt");
	join(missing, root ? root : ".", "/no_such_script.txt");
	bool written = write_file(path, g_script) && write_file(bad_path, g_bad_script);
	TEST_CHECK("port_gamepad_script_check", "the test's scripts are written", written);

	/* reading without running */
	TEST_CHECK("port_gamepad_script_check", "counts a script's steps (a press is two, a tap one)",
		port_gamepad_script_check(path) == 17);
	TEST_CHECK("port_gamepad_script_check", "leaves out the lines it cannot read (bad button, time, action, stick, words)",
		port_gamepad_script_check(bad_path) == 5);
	TEST_CHECK("port_gamepad_script_check", "a file that cannot be read gives -1", port_gamepad_script_check(missing) == -1);

	/* the replay, started by the game's own XInitDevices */
	XDEVICE_PREALLOC_TYPE device_types[] = { { XDEVICE_TYPE_GAMEPAD, 4 } };
	DWORD insertions = 0, removals = 0;
	setenv("HALO2_PORT_GAMEPAD_SCRIPT", path, 1);
	/* the script owns the first port even before it starts: a claim gets
	   the second */
	int claimed = port_gamepad_claim();
	TEST_CHECK("port_gamepad_claim", "with a script set, a claim before XInitDevices gets the second port, not the "
		"script's", claimed == 1);
	port_gamepad_disconnect(claimed);
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	QueryPerformanceFrequency(&g_frequency);
	QueryPerformanceCounter(&g_start);
	XInitDevices(1, device_types);
	TEST_CHECK("XInitDevices", "with HALO2_PORT_GAMEPAD_SCRIPT, a gamepad is in the first port at once",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 1 && removals == 0);
	HANDLE pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputOpen", "the scripted gamepad opens on port 0", pad != NULL);

	wait_until(0.2);
	TEST_CHECK("XInputGetState", "before the first step: nothing pressed, sticks centred", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(0.6);
	TEST_CHECK("XInputGetState", "down a-button: analog button 0 at 255", read_state(pad) && state_is(0, 0, 255, 0, 0, 0, 0));
	wait_until(1.0);
	TEST_CHECK("XInputGetState", "an up and a down at one time: A up, the pad up (bit 0x01)", read_state(pad) && state_is(0x01, -1, 0, 0, 0, 0, 0));
	wait_until(1.4);
	TEST_CHECK("XInputGetState", "press start-button: bit 0x10 with the pad up still held", read_state(pad) && state_is(0x11, -1, 0, 0, 0, 0, 0));
	wait_until(1.8);
	TEST_CHECK("XInputGetState", "the press ends after its hold time", read_state(pad) && state_is(0x01, -1, 0, 0, 0, 0, 0));
	wait_until(2.2);
	TEST_CHECK("XInputGetState", "+0.8 after the press: the left stick half right and fully down", read_state(pad) && state_is(0x01, -1, 0, 16384, -32767, 0, 0));
	wait_until(2.6);
	TEST_CHECK("XInputGetState", "the right stick left and up, the left trigger half down (128)",
		read_state(pad) && state_is(0x01, 6, 128, 16384, -32767, -32767, 32767));
	wait_until(3.0);
	TEST_CHECK("XInputGetState", "release: every button up, the sticks centred", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(3.4);
	TEST_CHECK("XGetDeviceChanges", "unplug: a removal on the first port",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 0 && removals == 1);
	TEST_CHECK("XInputGetState", "unplugged: the state fails (not SUCCEEDED)", !read_state(pad));
	XInputClose(pad);
	wait_until(3.8);
	TEST_CHECK("XGetDeviceChanges", "plug: an insertion on the first port",
		XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals) && insertions == 1 && removals == 0);
	pad = XInputOpen(XDEVICE_TYPE_GAMEPAD, 0, XDEVICE_NO_SLOT, NULL);
	TEST_CHECK("XInputGetState", "plugged in again with the step at the same time: B down",
		pad != NULL && read_state(pad) && state_is(0, 1, 255, 0, 0, 0, 0));
	wait_until(4.6);
	TEST_CHECK("XInputGetState", "after the press the gamepad stays, nothing pressed",
		read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));

	/* the taps */
	wait_until(5.2);
	TEST_CHECK("XInputGetState", "tap x-button: down at the game's read (analog button 2 at 255)",
		read_state(pad) && state_is(0, 2, 255, 0, 0, 0, 0));
	wait_until(5.4);
	TEST_CHECK("XInputGetState", "and up at the next read", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(6.2);
	TEST_CHECK("XInputGetState", "tap dpad-down with no read for 0.6 s: still down at the late read (bit 0x02)",
		read_state(pad) && state_is(0x02, -1, 0, 0, 0, 0, 0));
	wait_until(6.4);
	TEST_CHECK("XInputGetState", "and up at the next", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(7.2);
	TEST_CHECK("XInputGetState", "tap a-button, then b-button before A is read: A alone at the read",
		read_state(pad) && state_is(0, 0, 255, 0, 0, 0, 0));
	wait_until(7.4);
	TEST_CHECK("XInputGetState", "then A up, B not yet (it waits for this read of the release)",
		read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	wait_until(7.6);
	TEST_CHECK("XInputGetState", "then B down", read_state(pad) && state_is(0, 1, 255, 0, 0, 0, 0));
	wait_until(7.8);
	TEST_CHECK("XInputGetState", "and B up: each tap one press", read_state(pad) && state_is(0, -1, 0, 0, 0, 0, 0));
	TEST_CHECK("XGetDeviceChanges", "no other change after the script's end",
		!XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals));
	XInputClose(pad);

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
