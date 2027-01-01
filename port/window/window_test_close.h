/* port/window/window_test_close.h tests how the window closes, handles
   signals and behaves without an open window in window_test.cpp.

   Start with mode_close for a close or quit that ends the program.
   mode_close_handler checks the window after the interrupt handler returns.
   mode_signal sends an interrupt or termination signal directly.
   window_test_answer.h uses count_interrupt to check a close during a long frame.
   mode_without and mode_off cover a window that fails to open or is disabled. */

#include "window_test_clock.h"

#include "gamepad_buttons.h"

/* Queue either a request to quit the program or a close for this window. */
static void push_close(bool quit)
{
	if (quit)
	{
		library_event event;
		test_fill(&event, 0, sizeof(event));
		event.kind = LIBRARY_QUIT;
		push(&event);
	}
	else
		push_window(LIBRARY_CLOSE);
}

static void mode_close(bool quit)
{
	start_input();
	present_test_frame();
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("close", "the window is open", status.state == PORT_WINDOW_OPEN);
	push_close(quit);
	host_fflush(0);
	present_test_frame();
	/* the run must be over by now */
	Sleep(3000);
	TEST_CHECK("close", "the program ended at the close", false);
}

/* How often count_interrupt, the test's own interrupt handler, has run. */
static int volatile g_interrupts;

static void __cdecl count_interrupt(int number)
{
	(void)number;
	g_interrupts++;
}

/* Wait up to ten seconds for the interrupt. Any thread that has SIGINT unblocked can take it. */
static void wait_for_interrupt()
{
	for (int i = 0; i < 1000 && g_interrupts == 0; i++)
		host_usleep(10000);
}

/* Check what a close or quit event leaves behind. The program's interrupt
   handler returns here, so the test can inspect the window afterwards.
   The library must preserve the handler and the close must invoke it once.

   The window hides immediately, releases the mouse and leaves its gamepad
   connected with nothing held. The window ignores input queued after the close event.
   Later frames process no events and draw nothing. */
static void mode_close_handler(bool quit)
{
	window_test_clock_freeze();
	struct port_window_status status;
	host_handler before = host_signal(HOST_SIGINT, count_interrupt);
	start_input();
	if (!open_window_and_pad(0))
		return;
	push_window(LIBRARY_FOCUS_GAINED);
	present_test_frame();
	TEST_CHECK("close", "the window library left the program's own interrupt handler in place",
		host_signal(HOST_SIGINT, count_interrupt) == count_interrupt);
	void *window = test_window();
	unsigned int flags = window ? g_window_flags(window) : 0;
	port_window_read_status(&status);
	TEST_CHECK("close", "before the close: the window open and shown, focused, the mouse's capture asked for",
		status.state == PORT_WINDOW_OPEN && (flags & LIBRARY_SHOWN) && !(flags & LIBRARY_HIDDEN) && status.focused == 1 &&
		status.capture_wanted == 1 && status.hidden_at_close == 0);
	window_test_advance(30000);
	push_key(KEY_W, true);
	push_button(1, true);
	push_motion(30, 0);
	present_test_frame();
	push_wheel(1);
	TEST_CHECK("close", "before the close: W, the left button, a wheel notch and the mouse's motion at the game's "
		"read (the left stick up, the right trigger, Y, the right stick right)", read_pad(g_pad) &&
		g_state.Gamepad.sThumbLY == 32767 && g_state.Gamepad.bAnalogButtons[_gamepad_button_right_trigger] == 255 &&
		g_state.Gamepad.bAnalogButtons[_gamepad_button_y] == 255 && g_state.Gamepad.sThumbRX > STICK_DEAD_ZONE);
	push_close(quit);
	/* in the same turn of the queue after the close: a key, a button, the
	   full-screen key and the focus back */
	unsigned long switches = status.switches;
	push_key(KEY_D, true);
	push_button(3, true);
	push_key(KEY_F11, true);
	push_window(LIBRARY_FOCUS_GAINED);
	host_fflush(0);
	present_test_frame();
	wait_for_interrupt();
	TEST_CHECK("close", "the program's own handler ran once at the close, and the close's call came back to the "
		"program", g_interrupts == 1);
	port_window_read_status(&status);
	flags = window ? g_window_flags(window) : 0;
	TEST_CHECK("close", "the window closed and hidden at once (the library's flags; the status says so)",
		status.state == PORT_WINDOW_CLOSED && (flags & LIBRARY_HIDDEN) && !(flags & LIBRARY_SHOWN) &&
		status.hidden_at_close == 1);
	TEST_CHECK("close", "the mouse let go, and not asked for again by the focus after the close",
		status.focused == 0 && status.capture_wanted == 0 && status.captured == 0);
	TEST_CHECK("close", "the full-screen key after the close switches nothing", status.switches == switches &&
		status.fullscreen == 0 && !(flags & LIBRARY_FULLSCREEN));
	TEST_CHECK("close", "the game's read: nothing held (W and the left button were still down; D and the right "
		"button, pressed after the close, never reach it)", read_pad(g_pad) && nothing_held());
	unsigned long frames = status.frames, undrawn = status.undrawn, events = status.events;
	push_key(KEY_S, true);
	push_window(LIBRARY_CLOSE);
	int later = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("close", "a frame after the close is not shown (0), nor counted as not drawn, and no event is taken",
		later == 0 && status.frames == frames && status.undrawn == undrawn && status.events == events);
	TEST_CHECK("close", "port_window_wanted is 0 after the close", port_window_wanted() == 0);
	host_usleep(50000); /* Watch for a second interrupt. */
	TEST_CHECK("close", "nothing held at later reads either, and no second interrupt (a second close is not taken)",
		read_pad(g_pad) && nothing_held() && read_pad(g_pad) && nothing_held() && g_interrupts == 1);
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("close", "the keyboard gamepad stays plugged in (no removal for the game to see)", removals == 0);
	host_signal(HOST_SIGINT, before);
}

/* Ctrl+C and the termination signal after the library has started: the
   library's own handlers are off, so each keeps its default (the process
   ends by it, without another frame or event read) */
static void mode_signal(int number)
{
	start_input();
	present_test_frame();
	struct port_window_status status;
	port_window_read_status(&status);
	TEST_CHECK("signals", "the window is open", status.state == PORT_WINDOW_OPEN);
	host_fflush(0);
	host_kill(host_getpid(), number);
	Sleep(3000);
	TEST_CHECK("signals", "the signal ended the program", false);
}

#include "window_test_answer.h"

/* Checks that the lock and clock counters work. Reading the window's status
   takes a lock and host_seconds reads the clock. */
static bool calls_counted()
{
	struct port_window_status status;
	unsigned long clocks, locks, clocks_after, locks_after;
	window_test_calls(&clocks, &locks);
	port_window_read_status(&status);
	host_seconds(HOST_CLOCK_STEADY);
	window_test_calls(&clocks_after, &locks_after);
	return locks_after > locks && clocks_after > clocks;
}

static void mode_without(const char *what)
{
	struct port_window_status status;
	start_input();
	int first = present_test_frame();
	int second = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("fallback", what, first == 0 && second == 0 && status.state == PORT_WINDOW_FAILED &&
		port_window_wanted() == 0);
	host_usleep(20000); /* The window must stay inactive. */
	TEST_CHECK("fallback", "with no window port_window_answer does nothing (0)", port_window_answer() == 0);
	TEST_CHECK("fallback", "the test counts this thread's clock reads and lock takings (a status read moves them)",
		calls_counted());
	TEST_CHECK("fallback", "with no window 1000 answers read no clock and take no lock",
		answers_free(1000));
	DWORD insertions = 0, removals = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &insertions, &removals);
	TEST_CHECK("fallback", "no keyboard gamepad is plugged in", insertions == 0 && status.port == -1);
}

static void mode_off()
{
	struct port_window_status status;
	start_input();
	TEST_CHECK("fallback", "without HALO2_PORT_WINDOW=1 no window is asked for", port_window_wanted() == 0);
	int shown = present_test_frame();
	port_window_read_status(&status);
	TEST_CHECK("fallback", "without the switch a frame is not shown and the window stays off", shown == 0 &&
		status.state == PORT_WINDOW_OFF && status.port == -1);
	host_usleep(20000); /* The window must stay inactive. */
	TEST_CHECK("fallback", "without the switch port_window_answer does nothing (0), and loads nothing",
		port_window_answer() == 0 && port_window_wanted() == 0);
	TEST_CHECK("fallback", "without the switch 1000 answers read no clock and take no lock",
		calls_counted() && answers_free(1000));
	TEST_CHECK("fallback", "without the switch the window library is not loaded", !library_mapped());
}
