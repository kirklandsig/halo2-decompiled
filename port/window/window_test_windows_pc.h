/* port/window/window_test_windows_pc.h tests Windows behavior that Wine
   alone cannot reproduce, the end of a session and the game's response
   when its console comes to the front. It is part of window_test_windows.c.

   Start at mode_pc for the tests with simulated Windows calls.
   mode_pc_old tests missing calls. mode_pc_refused tests density calls
   that fail. See mode_session_end for shutdown and mode_text_window
   for the console coming to the front. */

#include "window_test_screen.h"

/* ---- what a real PC does (docs/desktops.md, "What a real Windows PC does") ----

   Stand-ins for Windows calls let the test change the display density,
   unplug a display, set key states, report absolute mouse positions,
   change the pointer's bounds and advance the clock. The pc modes use
   their own input map (PC_MAP in wine_test.py). */
static struct
{
	void *context;                       /* the density awareness asked for */
	/* refused: the newer density calls and MapVirtualKeyA fail. contexts and
	   plain_aware count the newer and the older call for density awareness. */
	int refused, contexts, plain_aware;
	uint32_t window_density, first_density, last_density;
	int adjusts, disable_ghosting_calls;
	unsigned char down[256];             /* the keys down now, by virtual key */
	int last_key_mapping;
	uint32_t raw_flags;
	int32_t raw_x, raw_y;
	int raw_fails;
	int captures, releases;              /* calls of SetCapture and of ReleaseCapture */
	int clips, room_fails;
	struct test_rect room;               /* the pointer's room, as the system has it */
	int gone;                            /* no display shows a place left of the origin */
	uint32_t later;                      /* milliseconds added to system_ticks() in the PC and console tests */
	int saver;                           /* screen saver and display-off commands that reach pc_default */
	uint32_t key_time;                   /* the time the key messages carry; 0: their own */
	int fixed_sizes;                     /* 1 while pc_metric gives fixed display sizes, 0 for Wine's */
} pc;

static intptr_t (TEST_SYSTEM_CALL *system_send)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static intptr_t (TEST_SYSTEM_CALL *system_default)(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam);
static int (TEST_SYSTEM_CALL *system_to_screen)(void *window, int32_t *point);

static int TEST_SYSTEM_CALL pc_context(void *context)
{
	pc.contexts++;
	pc.context = context;
	return !pc.refused;
}

static int TEST_SYSTEM_CALL pc_aware(void)
{
	pc.plain_aware++;
	return 1;
}

static uint32_t TEST_SYSTEM_CALL pc_window_density(void *window)
{
	return window && !pc.refused ? pc.window_density : 0;
}

static uint32_t TEST_SYSTEM_CALL pc_first_density(void)
{
	return pc.refused ? 0 : pc.first_density;
}

/* Adjust the rectangle for Wine's window frame and return 1 on success.
   Return 0 if the test refuses the call or Wine cannot adjust the rectangle.
   Unless the test refuses the call, record the requested density.
   Use Wine's ordinary frame adjustment at every simulated density. */
static int TEST_SYSTEM_CALL pc_adjust(struct test_rect *rect, uint32_t style, int menu, uint32_t extended,
	uint32_t density)
{
	if (pc.refused)
		return 0;
	pc.adjusts++;
	pc.last_density = density;
	return system_adjust(rect, style, menu, extended);
}

static void TEST_SYSTEM_CALL pc_no_ghost(void)
{
	pc.disable_ghosting_calls++;
}

static int16_t TEST_SYSTEM_CALL pc_key_now(int key)
{
	return pc.down[key & 0xff] ? (int16_t)0x8000 : 0;
}

/* MapVirtualKeyA uses an E0 prefix for an extended scan code.
   A key message carries the same information in bit 24 instead. */
enum { PC_VIRTUAL_TO_EXTENDED_SCAN = 4, PC_MAPPED_UP = 0xe048 };

/* Supply scan codes only for W and the up arrow. */
static uint32_t TEST_SYSTEM_CALL pc_map_key(uint32_t code, uint32_t kind)
{
	pc.last_key_mapping = (int)kind;
	if (pc.refused)
		return 0;
	return code == 'W' ? SCAN_W : code == TEST_VIRTUAL_UP ? PC_MAPPED_UP : 0;
}

/* Copy a Windows raw mouse report, including its header, or return the
   system's error if the caller's buffer is too small. */
static uint32_t copy_mouse_report(void *data, uint32_t size, uint16_t flags, int32_t dx, int32_t dy)
{
	struct
	{
		uint32_t type, size;
		void *device;
		uintptr_t wparam;
		uint16_t flags, padding;
		uint32_t buttons, raw_buttons;
		int32_t dx, dy;
		uint32_t extra;
	} mouse = {.size = sizeof(mouse), .flags = flags, .dx = dx, .dy = dy};
	if (size < sizeof(mouse))
		return (uint32_t)-1;
	memcpy(data, &mouse, sizeof(mouse));
	return sizeof(mouse);
}

static uint32_t TEST_SYSTEM_CALL pc_raw(void *input, uint32_t command, void *data, uint32_t *size, uint32_t header)
{
	if (pc.raw_fails)
		return (uint32_t)-1;
	return copy_mouse_report(data, *size, (uint16_t)pc.raw_flags, pc.raw_x, pc.raw_y);
}

static void *TEST_SYSTEM_CALL pc_set_capture(void *window)
{
	(void)window;
	pc.captures++;
	return NULL;
}

static int TEST_SYSTEM_CALL pc_release_capture(void)
{
	pc.releases++;
	return 1;
}

static const struct test_rect pc_desktop = {-1920, 0, 1920, 1080};

static int TEST_SYSTEM_CALL pc_clip(const struct test_rect *rect)
{
	if (rect)
		pc.clips++;
	pc.room = rect ? *rect : pc_desktop;
	return 1;
}

static int TEST_SYSTEM_CALL pc_clip_now(struct test_rect *rect)
{
	if (pc.room_fails)
		return 0;
	*rect = pc.room;
	return 1;
}

/* the display a window is on: none, when the left one is gone and the
   window is left of the origin, unless the nearest is asked for */
static void *TEST_SYSTEM_CALL pc_monitor_of(void *window, uint32_t flags)
{
	struct test_rect rect;
	return flags == 0 && pc.gone && system_window_rect(window, &rect) && rect.right <= 0 ? NULL : FAKE_MONITOR;
}

/* In input mode, stamp messages with elapsed test milliseconds plus one.
   Otherwise a nonzero key_time sets the timestamp of every key message.
   If it is odd, stamp Ctrl messages 1 ms earlier. */
static void pc_stamp(struct test_message *message)
{
	if (stamp_input)
		message->time = 1 + __atomic_load_n(&test_elapsed_ms, __ATOMIC_RELAXED);
	else if (pc.key_time && message->message >= PORT_SYSTEM_KEYS_FIRST && message->message <= PORT_SYSTEM_KEYS_LAST)
		message->time = pc.key_time - (message->wparam == TEST_VIRTUAL_CONTROL ? pc.key_time & 1 : 0);
}

static int TEST_SYSTEM_CALL pc_peek(struct test_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove)
{
	int any = system_peek(message, window, first, last, remove);
	if (any)
		pc_stamp(message);
	return any;
}

/* Gives fixed sizes for the main display and desktop during the mouse tests
   so they can convert absolute positions to pixels. Otherwise gives Wine's sizes
   so the window can tell when to retry a resize that Wine cut short.
   The fixed desktop is not pc_desktop, which is wider and only serves as
   the bounds of a free pointer. */
static int TEST_SYSTEM_CALL pc_metric(int index)
{
	if (!pc.fixed_sizes)
		return system_metric(index);
	switch (index)
	{
	case PORT_SYSTEM_DISPLAY_WIDTH: return 1024;
	case PORT_SYSTEM_DISPLAY_HEIGHT: return 768;
	case PORT_SYSTEM_DESKTOP_WIDTH: return 2944;
	case PORT_SYSTEM_DESKTOP_HEIGHT: return 1080;
	default: return system_metric(index);
	}
}

static uint64_t TEST_SYSTEM_CALL pc_ticks(void)
{
	return system_ticks() + pc.later;
}

#define PC_SCREEN_SAVER 0xf140u
#define PC_DISPLAY_OFF 0xf170u

static intptr_t TEST_SYSTEM_CALL pc_default(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	uintptr_t command = wparam & TEST_COMMAND_MASK;
	if (message == PORT_SYSTEM_COMMAND && (command == PC_SCREEN_SAVER || command == PC_DISPLAY_OFF))
	{
		pc.saver++;
		return 0;
	}
	return system_default(window, message, wparam, lparam);
}

/* Installs stand-ins for Windows system calls before the window opens.
   With old set, the newer DPI calls are absent and MapVirtualKeyA
   returns no scan code. */
static void pc_stand_ins(int old)
{
	static const struct
	{
		const char *name;
		void *call;
		int newer;
	} table[] = {
		{"SetProcessDpiAwarenessContext", (void *)pc_context, 1}, {"GetDpiForWindow", (void *)pc_window_density, 1},
		{"GetDpiForSystem", (void *)pc_first_density, 1}, {"AdjustWindowRectExForDpi", (void *)pc_adjust, 1},
		{"SetProcessDPIAware", (void *)pc_aware, 0}, {"GetRawInputData", (void *)pc_raw, 0},
		{"MapVirtualKeyA", (void *)pc_map_key, 0}, {"GetKeyState", (void *)pc_key_now, 0},
		{"ClipCursor", (void *)pc_clip, 0},
		{"GetClipCursor", (void *)pc_clip_now, 0}, {"SetCapture", (void *)pc_set_capture, 0},
		{"ReleaseCapture", (void *)pc_release_capture, 0},
		{"DisableProcessWindowsGhosting", (void *)pc_no_ghost, 0},
		{"GetTickCount64", (void *)pc_ticks, 0}, {"DefWindowProcA", (void *)pc_default, 0},
		{"PeekMessageA", (void *)pc_peek, 0}, {"GetSystemMetrics", (void *)pc_metric, 0},
		{"wine_get_version", PORT_WINDOW_SYSTEM_LACKS, 0},
	};
	void *user = dlopen("user32.dll", RTLD_NOW);
	unsigned i, taken = 0;
	*(void **)&system_send = dlsym(user, "SendMessageA");
	*(void **)&system_default = dlsym(user, "DefWindowProcA");
	*(void **)&system_to_screen = dlsym(user, "ClientToScreen");
	pc.room = pc_desktop;
	pc.window_density = pc.first_density = 96;
	pc.refused = old;
	for (i = 0; i < sizeof(table) / sizeof(table[0]); i++)
		taken += port_window_system_stand_in(table[i].name,
			old && table[i].newer ? PORT_WINDOW_SYSTEM_LACKS : table[i].call) != 0;
	test_check("stand-ins", "the backend takes a stand-in for each call a real PC answers otherwise",
		taken == i && system_send && system_default && system_to_screen);
}

/* the window's inside on the desktop */
static struct test_rect pc_inside(void)
{
	struct test_rect rect;
	int32_t corner[2] = {0, 0};
	memset(&rect, 0, sizeof(rect));
	system_client(test_window, &rect);
	system_to_screen(test_window, corner);
	rect.left += corner[0];
	rect.right += corner[0];
	rect.top += corner[1];
	rect.bottom += corner[1];
	return rect;
}

/* Open the window, give it focus if needed and read the gamepad once.
   Return 1 if a frame is shown, the test finds the window and the
   window registers its call before a gamepad read. Otherwise return 0.

   Wine can cut the window short as it opens while another program starts.
   Retry the first frame up to 50 times, 20 ms apart, so the window can
   ask for its size again when it handles a later frame's events. */
static int pc_open(void)
{
	int i, shown = present_test_frame();
	for (i = 0; !shown && i < 50; i++)
	{
		test_sleep(20);
		shown = present_test_frame();
	}
	if (!shown)
	{
		test_check("pc", "the window opens", 0);
		return 0;
	}
	test_window = find_test_window();
	test_check("pc", "the window opens", test_window != NULL && test_pad.before_read != NULL);
	if (!test_window || !test_pad.before_read)
		return 0;
	if (system_get_focus() != test_window)
		system_set_focus(test_window);
	present_test_frame();
	read_pad();
	return 1;
}

static void pc_post(unsigned virtual_key, int scan, int down)
{
	post_key_message(virtual_key, scan, down, 0);
}

/* Queue the left Ctrl key and then the right Alt key, both down or both up.
   The lock makes them reach the window's own thread together (settling_wait
   in window_test_windows.c). */
static void pc_control_and_alt(int down)
{
	pthread_mutex_lock(&settle_lock);
	pc_post(TEST_VIRTUAL_CONTROL, SCAN_LEFT_CONTROL, down);
	pc_post(TEST_VIRTUAL_ALT, SCAN_RIGHT_ALT, down);
	pthread_mutex_unlock(&settle_lock);
}

/* Check keys without hardware scan codes and text injected by another program.
   When lookup_knows_no_key is set, MapVirtualKeyA supplies no scan
   codes, so the window must ignore W and the up arrow without one. */
static void pc_check_virtual_keys(int lookup_knows_no_key)
{
	pc_post('W', 0, 1);
	read_pad();
	test_check("keys", lookup_knows_no_key ?
		"a key with no scan code the system cannot name either: nothing held" :
		"a key with no scan code (a keyboard on the screen, a remote desktop) is known by its virtual key",
		lookup_knows_no_key ? nothing_held() :
			sticks_are(0, 32767, 0, 0) && pc.last_key_mapping == PC_VIRTUAL_TO_EXTENDED_SCAN);
	pc_post('W', 0, 0);
	pc_post(TEST_VIRTUAL_UP, 0, 1);
	read_pad();
	test_check("keys", lookup_knows_no_key ? "nor an arrow" : "and so is an extended one, the up arrow",
		lookup_knows_no_key ? nothing_held() : test_pad.buttons == PAD_UP);
	pc_post(TEST_VIRTUAL_UP, 0, 0);
	read_pad();
	pc_post(TEST_VIRTUAL_PACKET, SCAN_W, 1);
	read_pad();
	test_check("keys", "a sign typed by another program, whose code is the sign's, is no key", nothing_held());
	pc_post(TEST_VIRTUAL_PACKET, SCAN_W, 0);
}

/* Check Pause and Num Lock with the same low scan byte, international keys and F13 and F24. */
static void pc_check_shared_codes(void)
{
	pc_post(TEST_VIRTUAL_PAUSE, SCAN_PAUSE, 1);
	read_pad();
	test_check("keys", "pause is pause", analog_is(255, 0, 0, 0, 0, 0, 0, 0));
	pc_post(TEST_VIRTUAL_PAUSE, SCAN_PAUSE, 0);
	pc_post(TEST_VIRTUAL_NUM_LOCK, SCAN_NUM_LOCK, 1);
	read_pad();
	test_check("keys", "and num lock num lock", analog_is(0, 255, 0, 0, 0, 0, 0, 0));
	pc_post(TEST_VIRTUAL_NUM_LOCK, SCAN_NUM_LOCK, 0);
	pc_post(TEST_VIRTUAL_OEM_102, SCAN_OEM_102, 1);
	read_pad();
	test_check("keys", "the key between the left shift and Z of European keyboards", test_pad.buttons == PAD_START);
	pc_post(TEST_VIRTUAL_OEM_102, SCAN_OEM_102, 0);
	read_pad();
	/* the keys past the main ones, each bound by its number */
	pc_post(TEST_VIRTUAL_ABNT_C1, SCAN_INTERNATIONAL_1, 1);
	pc_post(TEST_VIRTUAL_F13, SCAN_F13, 1);
	read_pad();
	test_check("keys", "the key by the right shift of Japanese and Brazilian keyboards, and F13",
		test_pad.buttons == (PAD_DOWN | PAD_LEFT));
	pc_post(TEST_VIRTUAL_ABNT_C1, SCAN_INTERNATIONAL_1, 0);
	pc_post(TEST_VIRTUAL_F13, SCAN_F13, 0);
	pc_post(TEST_VIRTUAL_OEM_5, SCAN_YEN, 1);
	pc_post(TEST_VIRTUAL_F24, SCAN_F24, 1);
	read_pad();
	test_check("keys", "the yen key, and F24", test_pad.buttons == (PAD_RIGHT | PAD_BACK));
	pc_post(TEST_VIRTUAL_OEM_5, SCAN_YEN, 0);
	pc_post(TEST_VIRTUAL_F24, SCAN_F24, 0);
	read_pad();
}

/* Check when Ctrl paired with right Alt counts as a separate press. */
static void pc_check_right_alt(void)
{
	/* Windows gives the Ctrl it adds for right Alt the same timestamp.
	   A separate Ctrl press comes 1 ms earlier in this test. An odd key_time
	   asks for that (pc_stamp). */
	pc.key_time = 1000;
	pc_control_and_alt(1);
	read_pad();
	test_check("keys", "the right alt key of many layouts presses no left control key", nothing_held());
	pc_control_and_alt(0);
	read_pad();
	pc.key_time = 1001;
	pc_control_and_alt(1);
	read_pad();
	test_check("keys", "a left control key pressed by the player before it does", analog_is(0, 0, 255, 0, 0, 0, 0, 0));
	pc_control_and_alt(0);
	read_pad();
	pc.key_time = 0;
	pc_post(TEST_VIRTUAL_CONTROL, SCAN_LEFT_CONTROL, 1);
	read_pad();
	test_check("keys", "the left control key itself does", analog_is(0, 0, 255, 0, 0, 0, 0, 0));
	pc_post(TEST_VIRTUAL_CONTROL, SCAN_LEFT_CONTROL, 0);
	read_pad();
}

/* Check both Shift keys when Windows reports only the last release. */
static void pc_check_shifts(void)
{
	pc_post('W', SCAN_W, 1);
	pc.down[TEST_VIRTUAL_LEFT_SHIFT] = pc.down[TEST_VIRTUAL_RIGHT_SHIFT] = 1;
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_LEFT_SHIFT, 1);
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_RIGHT_SHIFT, 1);
	read_pad();
	test_check("keys", "both shift keys and W: walking", test_pad.left_y > 0 && test_pad.left_y < 32767);
	pc.down[TEST_VIRTUAL_LEFT_SHIFT] = 0;
	read_pad();
	test_check("keys", "the left one let go, of which no message comes: no longer walking", test_pad.left_y == 32767);
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_LEFT_SHIFT, 1);
	pc.down[TEST_VIRTUAL_LEFT_SHIFT] = 1;
	read_pad();
	pc.down[TEST_VIRTUAL_RIGHT_SHIFT] = 0;
	read_pad();
	test_check("keys", "the left again, the right one let go: walking still",
		test_pad.left_y > 0 && test_pad.left_y < 32767);
	pc.down[TEST_VIRTUAL_LEFT_SHIFT] = 0;
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_LEFT_SHIFT, 0);
	pc_post('W', SCAN_W, 0);
	read_pad();
	test_check("keys", "all up: nothing held", nothing_held());
}

/* Run the keyboard checks. LOOKUP_KNOWS_NO_KEY says that MapVirtualKeyA has no scan code for any key. */
static void pc_keys(int lookup_knows_no_key)
{
	pc_check_virtual_keys(lookup_knows_no_key);
	pc_check_shared_codes();
	pc_check_right_alt();
	pc_check_shifts();
	pc_post('W', SCAN_W, 1);
	read_pad();
	reported_screen = PORT_WINDOW_MENU;
	port_window_report_input_mode(test_pad.port, 1);
	read_pad();
	test_check("keys", "W held into a menu does nothing", nothing_held());
	pc_post('W', SCAN_W, 0);
	pc_post('W', SCAN_W, 1);
	read_pad();
	test_check("keys", "the menu line gives W to A", analog_is(255, 0, 0, 0, 0, 0, 0, 0) && !test_pad.left_y);
	reported_screen = PORT_WINDOW_PLAY;
	port_window_report_input_mode(test_pad.port, 0);
	read_pad();
	test_check("keys", "holding W on return does not move the player", nothing_held());
	pc_post('W', SCAN_W, 0);
	read_pad();
}

/* Reads the pad with the mouse still to let the previous motion
   drop out of the window's speed sample. */
static void pc_settle(void)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		test_sleep(30);
		read_pad();
	}
}

/* Returns the right stick's horizontal value furthest from zero, with its
   sign, during a series of raw mouse reports. Reads the pad after each
   report, starting the mouse at start_x and adding step_x each time. */
static int pc_moves(uint32_t flags, int count, int step_x, int start_x)
{
	int i, most = 0;
	pc.raw_flags = flags;
	for (i = 0; i < count; i++)
	{
		pc.raw_x = start_x + i * step_x;
		pc.raw_y = 0x4000;
		system_send(test_window, PORT_SYSTEM_INPUT, 0, 1);
		test_sleep(4);
		read_pad();
		if (abs(test_pad.right_x) > abs(most))
			most = test_pad.right_x;
	}
	return most;
}

#define PC_ABSOLUTE 1u
#define PC_WHOLE_DESKTOP 2u

/* Check relative motion and absolute positions across one or both displays. */
static void pc_check_motion(void)
{
	pc.raw_flags = 0;
	pc.raw_x = 6;
	system_send(test_window, PORT_SYSTEM_INPUT, 0, 1);
	test_sleep(20);
	read_pad();
	test_check("mouse", "a mouse that reports its motion turns the view", test_pad.right_x > 0);
	pc_settle();
	test_check("mouse", "one that reports places (a remote desktop, a virtual machine) turns it by the way between them",
		pc_moves(PC_ABSOLUTE, 40, 600, 1000) > 0);
	pc_settle();
	test_check("mouse", "back the other way", pc_moves(PC_ABSOLUTE, 40, -600, 1000 + 39 * 600) < 0);
	pc_settle();
	test_check("mouse", "a place told again is no motion", pc_moves(PC_ABSOLUTE, 10, 0, 1000) == 0);
	test_check("mouse", "nor is the first place on another count of the displays (all of them)",
		pc_moves(PC_ABSOLUTE | PC_WHOLE_DESKTOP, 1, 0, 60000) == 0);
	/* 15 of the desktop's 65,535 parts are about two thirds of a pixel here */
	test_check("mouse", "whose places turn it too, less than a pixel at a time added up",
		pc_moves(PC_ABSOLUTE | PC_WHOLE_DESKTOP, 60, 15, 60000) > 0);
	pc.raw_fails = 1;
	pc_settle();
	test_check("mouse", "a report the system does not give is passed over", pc_moves(0, 10, 5, 5) == 0);
	pc.raw_fails = 0;
}

/* Check that partial notches add up in one direction and reset on reversal. */
static void pc_check_wheel(void)
{
	int i, presses = 0;
	for (i = 0; i < 4; i++)
	{
		post_wheel(TEST_WHEEL_NOTCH / 4);
		read_pad();
		presses += test_pad.analog[PAD_Y] == 255;
	}
	read_pad();
	test_check("mouse", "a wheel's notch given in four parts is a notch", presses == 1);
	for (i = 0; i < 4; i++)
		read_pad();
	post_wheel(TEST_WHEEL_NOTCH / 2);
	post_wheel(-TEST_WHEEL_NOTCH / 2);
	post_wheel(TEST_WHEEL_NOTCH / 2);
	read_pad();
	test_check("mouse", "a wheel turned to and fro by parts is none", nothing_held());
	/* most of a notch down, then a whole one up, which does not pay for it */
	post_wheel(-110);
	post_wheel(TEST_WHEEL_NOTCH);
	read_pad();
	test_check("mouse", "a notch the other way counts whole, whatever part came before it", test_pad.analog[PAD_Y] == 255);
	for (i = 0; i < 4; i++)
		read_pad();
}

/* Check that capture lasts until the last button comes up or the window loses focus. */
static void pc_check_capture(void)
{
	int captures = pc.captures, releases = pc.releases, capture_kept;
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	system_post(test_window, PORT_SYSTEM_RIGHT_DOWN, 0, 0);
	read_pad();
	test_check("mouse", "a button down: the mouse's messages stay the window's, asked for once for two buttons",
		pc.captures == captures + 1 && pc.releases == releases);
	system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
	read_pad();
	capture_kept = pc.releases == releases;
	system_post(test_window, PORT_SYSTEM_RIGHT_UP, 0, 0);
	read_pad();
	test_check("mouse", "and are let go with the last button", capture_kept && pc.releases == releases + 1);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	read_pad();
	system_set_focus(NULL);
	read_pad();
	test_check("mouse", "or with the focus (another window in front, the screen locked)", pc.releases == releases + 2 &&
		nothing_held());
	system_set_focus(test_window);
	read_pad();
}

/* Use fixed display sizes throughout the mouse checks. */
static void pc_mouse(void)
{
	test_clock_stop();
	pc_settle();
	pc.fixed_sizes = 1;
	pc_check_motion();
	pc_check_wheel();
	pc_check_capture();
	pc.fixed_sizes = 0;
}

/* Advance past the 250 ms interval between pointer checks in window_system_input.c. */
#define PC_AFTER_POINTER_CHECK_MS 300

enum { PC_HIT_INSIDE = 1, PC_HIT_TITLE_BAR = 2, PC_ACTIVATE_AND_DISCARD = 2 };

/* Ask how Windows should handle the left click that activates the window. */
static intptr_t pc_activate(int hit)
{
	return system_send(test_window, PORT_SYSTEM_MOUSE_ACTIVATE, (uintptr_t)test_window,
		hit | (intptr_t)PORT_SYSTEM_LEFT_DOWN << 16);
}

static void pc_pointer(void)
{
	intptr_t eaten;
	struct test_rect inside = pc_inside();
	struct port_window_status status;
	int clips;
	test_check("pointer", "held inside the window with the focus", same_rect(&pc.room, &inside));
	/* another program frees the pointer */
	pc.room = pc_desktop;
	pc.later += PC_AFTER_POINTER_CHECK_MS;
	present_test_frame();
	read_pad();
	test_check("pointer", "another program takes the hold off: put back at the next look", same_rect(&pc.room, &inside));
	clips = pc.clips;
	pc.later += PC_AFTER_POINTER_CHECK_MS;
	read_pad();
	test_check("pointer", "a hold still there is left alone", pc.clips == clips);
	pc.room = pc_desktop;
	pc.room_fails = 1;
	pc.later += PC_AFTER_POINTER_CHECK_MS;
	read_pad();
	test_check("pointer", "a room the system does not tell is left alone too", pc.clips == clips);
	pc.room_fails = 0;
	system_set_focus(NULL);
	read_pad();
	test_check("pointer", "let go without the focus", same_rect(&pc.room, &pc_desktop));
	pc.down[TEST_VIRTUAL_MOUSE_LEFT] = 1;
	pc_activate(PC_HIT_TITLE_BAR);
	system_set_focus(test_window);
	read_pad();
	port_window_read_status(&status);
	test_check("pointer", "a window made active by its title bar leaves the pointer to the player while the button "
		"is down", status.focused == 1 && same_rect(&pc.room, &pc_desktop));
	pc.down[TEST_VIRTUAL_MOUSE_LEFT] = 0;
	read_pad();
	test_check("pointer", "and holds it once the button is up", same_rect(&pc.room, &inside));
	system_set_focus(NULL);
	read_pad();
	pc.down[TEST_VIRTUAL_MOUSE_LEFT] = 1;
	eaten = pc_activate(PC_HIT_INSIDE);
	system_set_focus(test_window);
	read_pad();
	test_check("pointer", "one made active by a press inside it holds it at once", same_rect(&pc.room, &inside));
	test_check("pointer", "and the system is told to drop that press, so it fires no shot",
		eaten == PC_ACTIVATE_AND_DISCARD);
	pc.down[TEST_VIRTUAL_MOUSE_LEFT] = 0;
	read_pad();
}

static void pc_answers(void)
{
	struct port_window_status before, after;
	int i, frame_skipped_queue;
	/* the game's rhythm: a read, then a frame that can skip the queue
	   if it is empty or the window's own thread handles it */
	for (i = 0; i < 4; i++)
	{
		read_pad();
		present_test_frame();
	}
	read_pad();
	port_window_read_status(&before);
	present_test_frame();
	port_window_read_status(&after);
	frame_skipped_queue = after.takings[PORT_WINDOW_AT_FRAME] == before.takings[PORT_WINDOW_AT_FRAME];
	read_pad();
	port_window_read_status(&before);
	pc.later += 1100;
	present_test_frame();
	port_window_read_status(&after);
	if (settles)
		test_check("answers", "with a thread of the window's own no frame asks the queue, however long ago it was asked",
			frame_skipped_queue && after.takings[PORT_WINDOW_AT_FRAME] == before.takings[PORT_WINDOW_AT_FRAME]);
	else
		test_check("answers", "a second after the queue was last asked a frame asks it, empty as it says it is, so the "
			"system does not take the program for one that hangs",
			frame_skipped_queue && after.takings[PORT_WINDOW_AT_FRAME] > before.takings[PORT_WINDOW_AT_FRAME]);
	pc.saver = 0;
	system_send(test_window, PORT_SYSTEM_COMMAND, PC_SCREEN_SAVER, 0);
	system_send(test_window, PORT_SYSTEM_COMMAND, PC_DISPLAY_OFF, 2);
	test_check("answers", "the screen saver and the display's rest are refused while the window is open", pc.saver == 0);
}

/* Wine can shrink the window to zero while another program starts.
   Retry the whole display or density test if any of its three checks
   fail. PC_TURNS includes the first attempt. */
#define PC_TURNS 5

static void pc_press_full(void)
{
	post_key_tap(SCAN_F11);
	present_test_frame();
}

/* the window put at a place with its inside 640 x 480 */
static void pc_put(int left, int top)
{
	struct port_window_status status;
	struct test_rect rect;
	port_window_read_status(&status);
	if (status.fullscreen)
		pc_press_full();
	set_rect(&rect, 0, 0, 640, 480);
	system_adjust(&rect, system_get_long(test_window, TEST_STYLE_INDEX), 0, 0);
	system_place(test_window, NULL, left, top, rect.right - rect.left, rect.bottom - rect.top,
		TEST_KEEP_ORDER | TEST_NO_ACTIVATE);
	present_test_frame();
}

struct pc_display_checks
{
	int restored_on_left, fills_remaining_display, centered_on_remaining_display;
};

/* Return true if the window returns to its place on the left display,
   fills the other display after unplugging the first, then restores
   its size in the center of the remaining display. */
static int pc_displays_turn(struct pc_display_checks *checks)
{
	struct test_rect before, after, shown;
	pc.gone = 0;
	set_rect(&fake.monitor_rect, -1920, 0, 0, 1080);
	pc_put(-1500, 100);
	system_window_rect(test_window, &before);
	pc_press_full();
	pc_press_full();
	system_window_rect(test_window, &after);
	checks->restored_on_left = same_rect(&before, &after) && client_is(640, 480);
	pc_press_full();
	pc.gone = 1;
	set_rect(&fake.monitor_rect, 0, 0, 1920, 1080);
	system_send(test_window, PORT_SYSTEM_DISPLAY_CHANGE, TEST_BITS_PER_PIXEL, 0);
	present_test_frame();
	present_test_frame();
	system_window_rect(test_window, &shown);
	checks->fills_remaining_display = same_rect(&shown, &fake.monitor_rect);
	pc_press_full();
	system_window_rect(test_window, &after);
	checks->centered_on_remaining_display = after.right - after.left == before.right - before.left &&
		after.bottom - after.top == before.bottom - before.top &&
		after.left == (1920 - (after.right - after.left)) / 2 && after.top == (1080 - (after.bottom - after.top)) / 2;
	return checks->restored_on_left && checks->fills_remaining_display && checks->centered_on_remaining_display;
}

static void pc_displays(void)
{
	struct pc_display_checks checks;
	int turn;
	fake.monitor_info_fails = 0;
	port_window_system_stand_in("MonitorFromWindow", (void *)pc_monitor_of);
	port_window_system_stand_in("GetMonitorInfoA", (void *)fake_monitor_info);
	for (turn = 1; !pc_displays_turn(&checks) && turn < PC_TURNS; turn++)
		test_sleep_by_the_pc(200);
	test_check("displays", "full screen on the second display and back: the place it had", checks.restored_on_left);
	test_check("displays", "that display unplugged: full screen on the one that is left", checks.fills_remaining_display);
	test_check("displays", "and back: the window's size in the middle of that one, not where nothing shows it",
		checks.centered_on_remaining_display);
	port_window_system_stand_in("MonitorFromWindow", NULL);
	port_window_system_stand_in("GetMonitorInfoA", NULL);
	present_test_frame();
}

struct pc_density_checks
{
	int took_suggested_rect, stayed_fullscreen, restored_apparent_size;
};

/* Check the suggested position, full-screen bounds and restored size
   across two density changes. Return true if all three checks pass. */
static int pc_densities_turn(struct pc_density_checks *checks)
{
	struct test_rect to, now, over, inside, back;
	pc.window_density = 96;
	pc_put(100, 100);
	system_window_rect(test_window, &to);
	set_rect(&to, to.left + 40, to.top + 30, to.left + 40 + (to.right - to.left) * 3 / 2,
		to.top + 30 + (to.bottom - to.top) * 3 / 2);
	pc.window_density = 144;
	system_send(test_window, PORT_SYSTEM_DENSITY_CHANGE, 144 | 144 << 16, (intptr_t)&to);
	present_test_frame();
	system_window_rect(test_window, &now);
	checks->took_suggested_rect = same_rect(&now, &to);
	inside = pc_inside();
	pc_press_full();
	system_window_rect(test_window, &over);
	pc.window_density = 96;
	system_send(test_window, PORT_SYSTEM_DENSITY_CHANGE, 96 | 96 << 16, (intptr_t)&to);
	system_window_rect(test_window, &now);
	checks->stayed_fullscreen = same_rect(&now, &over) && !same_rect(&now, &to);
	pc_press_full();
	system_window_rect(test_window, &now);
	back = pc_inside();
	/* the display has the usual density now: two thirds of the pixels are
	   the same size to the eye (with the pixels kept, the window would be
	   half as large again) */
	checks->restored_apparent_size = now.left == to.left && now.top == to.top &&
		back.right - back.left == (inside.right - inside.left) * 2 / 3 &&
		back.bottom - back.top == (inside.bottom - inside.top) * 2 / 3;
	return checks->took_suggested_rect && checks->stayed_fullscreen && checks->restored_apparent_size;
}

static void pc_densities(void)
{
	struct pc_density_checks checks;
	int turn;
	for (turn = 1; !pc_densities_turn(&checks) && turn < PC_TURNS; turn++)
		test_sleep_by_the_pc(200);
	test_check("densities", "the window on a display of half more density takes the place the system suggests",
		checks.took_suggested_rect);
	test_check("densities", "in full screen its own", checks.stayed_fullscreen);
	test_check("densities", "and back, the display's density another one meanwhile: at the place it had, the same size to "
		"the eye", checks.restored_apparent_size);
}

/* Check focus, capture and input. LOOKUP_KNOWS_NO_KEY says that MapVirtualKeyA has no scan code for any key. */
static void pc_check_input(int lookup_knows_no_key)
{
	struct port_window_status status;
	port_window_read_status(&status);
	test_check("pc", "the window has the focus and the mouse", status.focused == 1 && status.captured == 1);
	pc_keys(lookup_knows_no_key);
	pc_mouse();
	pc_pointer();
}

#define PC_PER_MONITOR_AWARE_V2 ((void *)(intptr_t)-4)

static void mode_pc(void)
{
	pc_stand_ins(0);
	pc.first_density = 120;
	pc.window_density = 144;
	if (!pc_open())
		return;
	test_check("densities", "the process asks once for each display's own density, before its window",
		pc.contexts == 1 && pc.context == PC_PER_MONITOR_AWARE_V2 && pc.plain_aware == 0);
	test_check("densities", "and works the window's frame out for the density of the display it opened on",
		pc.adjusts > 1 && pc.last_density == 144 && client_is(640, 480));
	test_check("answers", "the system is told once to put no picture of its own over a window slow to answer",
		pc.disable_ghosting_calls == 1);
	pc_check_input(0);
	pc_answers();
	pc_displays();
	pc_densities();
}

/* Test how the window handles missing Windows calls. At first the newer
   display density calls are absent and MapVirtualKeyA gives no scan code.
   Then remove the calls for key state, pointer bounds, mouse capture
   and scan-code lookup and check input and full-screen switching again. */
static void mode_pc_old(void)
{
	pc_stand_ins(1);
	if (!pc_open())
		return;
	test_check("densities", "without the newer calls the process is marked aware of the main display's density",
		pc.contexts == 0 && pc.plain_aware == 1 && client_is(640, 480));
	pc_check_input(1);
	port_window_system_stand_in("GetKeyState", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("GetClipCursor", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("SetCapture", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("ReleaseCapture", PORT_WINDOW_SYSTEM_LACKS);
	port_window_system_stand_in("MapVirtualKeyA", PORT_WINDOW_SYSTEM_LACKS);
	pc_post('W', 0, 1);
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_LEFT_SHIFT, 1);
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_RIGHT_SHIFT, 1);
	system_post(test_window, PORT_SYSTEM_LEFT_DOWN, 0, 0);
	pc.later += 2000; /* past the next check of the pointer's bounds */
	read_pad();
	test_check("pc", "a system that lacks the calls: the keys and the buttons it can tell",
		analog_is(0, 0, 0, 0, 0, 0, 0, 255) && sticks_are(0, 0, 0, 0));
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_LEFT_SHIFT, 0);
	pc_post(TEST_VIRTUAL_SHIFT, SCAN_RIGHT_SHIFT, 0);
	system_post(test_window, PORT_SYSTEM_LEFT_UP, 0, 0);
	pc_press_full();
	pc_press_full();
	read_pad();
	test_check("pc", "and full screen and back, nothing held", nothing_held() && client_is(640, 480));
}

/* Check that the window falls back to the older display density call
   when the newer calls exist but fail. A setting in the file's properties
   or a manifest can set the program's density awareness before it starts.
   Check that a density change with no suggested position leaves the
   window in place and that switching to full screen and back restores it. */
static void mode_pc_refused(void)
{
	struct test_rect before, after;
	pc_stand_ins(0);
	pc.refused = 1;
	if (!pc_open())
		return;
	test_check("densities", "the newer density call refused: the older one made, and the frame worked out as before it",
		pc.contexts == 1 && pc.plain_aware == 1 && client_is(640, 480));
	system_window_rect(test_window, &before);
	system_send(test_window, PORT_SYSTEM_DENSITY_CHANGE, 144 | 144 << 16, 0);
	present_test_frame();
	system_window_rect(test_window, &after);
	test_check("densities", "a change of density with no place suggested changes nothing", same_rect(&before, &after));
	pc_press_full();
	pc_press_full();
	system_window_rect(test_window, &after);
	test_check("densities", "full screen and back: the place it had", same_rect(&before, &after));
}

/* ---- the end of the session ----

   The system may end the program once its window has answered the message
   that says the session ends. The window's own thread can wait up to two
   seconds for other machines to be told. After requesting exit the window
   allows four seconds for it. The one-second exit check must finish before the answer.

   wine_test.py looks for both checks by their words (wine_session_end).
   The last check of mode_session_end always fails. The program reaches it
   only if it did not end before the answer. */
static int session_answered;

static void session_exit_checks(void)
{
	struct port_window_status status;
	test_sleep(1000); /* The session must get no answer during exit. */
	port_window_read_status(&status);
	test_check("session", "at the end of the session the program ends by itself, its exit-time functions run before "
		"the system has its answer", !session_answered && status.state == PORT_WINDOW_CLOSED);
}

static void mode_session_end(void)
{
	pc_stand_ins(0);
	if (!pc_open())
		return;
	atexit(session_exit_checks);
	system_send(test_window, PORT_SYSTEM_SESSION_END, 0, 0);
	present_test_frame();
	{
		struct port_window_status status;
		port_window_read_status(&status);
		test_check("session", "a session that does not end after all (another program refused) leaves the window open",
			status.state == PORT_WINDOW_OPEN);
	}
	system_send(test_window, PORT_SYSTEM_SESSION_END, 1, 0);
	session_answered = 1;
	test_check("session", "the program ended before the answer", 0);
}

/* ---- the program's text window in front ----

   Simulate the foreground window, the console and the clock. Count how
   often the game asks to return to the front.

   In "front" the console comes to the front after the game opens.
   In "owner" a terminal window owns the console and comes to the front.
   In "key" the player presses a key in the game before the console
   comes to the front. In "late" the test advances the clock by 30
   seconds before it puts the console in front. */
static struct
{
	void *front, *text, *owner;
	int asked, refuses;
} text_window;

static void *TEST_SYSTEM_CALL text_window_front(void) { return text_window.front; }
static void *TEST_SYSTEM_CALL text_window_console(void) { return text_window.text; }

static void *TEST_SYSTEM_CALL text_window_owner(void *window, uint32_t which)
{
	enum { PC_ROOT_OWNER = 3 };
	return which == PC_ROOT_OWNER && window == text_window.text ? text_window.owner : window;
}

static int TEST_SYSTEM_CALL text_window_to_front(void *window)
{
	text_window.asked++;
	if (!text_window.refuses)
		text_window.front = window;
	return !text_window.refuses;
}

enum { PC_FRONT_RETRY_MS = 250, PC_FRONT_LIMIT_MS = 30000 };

/* Put the window FRONT in front, then present four frames over one second of
   the simulated clock. Return how often the game asked to come to the front
   in that time. */
static int text_window_asks(void *front)
{
	const int before = text_window.asked;
	int i;
	text_window.front = front;
	for (i = 0; i < 4; i++)
	{
		pc.later += PC_FRONT_RETRY_MS;
		present_test_frame();
	}
	return text_window.asked - before;
}

static void mode_text_window(const char *how)
{
	void *const text = (void *)0x1234, *const owner = (void *)0x5678, *const other = (void *)0x9abc;
	port_window_system_stand_in("GetForegroundWindow", (void *)text_window_front);
	port_window_system_stand_in("SetForegroundWindow", (void *)text_window_to_front);
	port_window_system_stand_in("GetConsoleWindow", (void *)text_window_console);
	port_window_system_stand_in("GetAncestor", (void *)text_window_owner);
	port_window_system_stand_in("GetTickCount64", (void *)pc_ticks);
	present_test_frame();
	test_window = find_test_window();
	test_check("text window", "the window is open", test_window != NULL);
	if (!test_window)
		return;
	text_window.owner = text;
	test_check("text window", "a program with no text window leaves whatever is in front there",
		text_window_asks(other) == 0);
	text_window.text = text;
	test_check("text window", "with the game's window in front nothing is asked", text_window_asks(test_window) == 0);
	test_check("text window", "with another program in front neither", text_window_asks(other) == 0);
	if (strcmp(how, "owner") == 0)
	{
		text_window.owner = owner;
		test_check("text window", "a terminal program's window that shows the program's text: the game's comes to the front",
			text_window_asks(owner) == 1 && text_window.front == test_window);
		return;
	}
	if (strcmp(how, "key") == 0)
	{
		post_key_tap(SCAN_W);
		present_test_frame();
		test_check("text window", "after a key here it is left in front: the player went there", text_window_asks(text) == 0);
		return;
	}
	if (strcmp(how, "late") == 0)
	{
		pc.later += PC_FRONT_LIMIT_MS;
		test_check("text window", "after the first seconds it is left in front too", text_window_asks(text) == 0);
		return;
	}
	text_window.refuses = 1;
	test_check("text window", "in front of the game's in the first seconds: the front is asked for, and again while the "
		"system refuses it", text_window_asks(text) == 4 && text_window.front == text);
	text_window.refuses = 0;
	test_check("text window", "and once it is given the game's window is in front", text_window_asks(text) == 1 &&
		text_window.front == test_window);
	test_check("text window", "so a second and a third time", text_window_asks(text) == 1 && text_window_asks(text) == 1);
	test_check("text window", "the fourth time it is left there: the player goes to it", text_window_asks(text) == 0);
}
