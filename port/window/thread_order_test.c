/* Losing focus gives the mouse back even if it happens while Wine
   is confining the pointer. Check Ctrl during a drag, tick wrap and
   the first wake message on a full queue too.
   clang --target=x86_64-linux-gnu -O2 -w -Iport/platform port/window/thread_order_test.c -pthread -ldl \
       -o build/thread_order && build/thread_order */
#define main system_tests
#include "window_test_system.c"
#undef main
#include "window_test_search.h"

enum action { focus, leave, lose_during_capture, drag, drop, turn };
static const char *const names[] = {"focus", "leave", "focus-and-leave", "drag", "drop", "turn"};

/* For a decision
   Steps                                 Why it remains
   Open, Windows never returns           A deadline would also give up on a slow PC. A late worker would
                                         still own the caller's reason buffer. */

/* The stand-in can send loss of focus from inside the Wine clip wait.
   Each path starts with the mouse free, on the window's thread. */
static const char *replay(struct path path, unsigned *key)
{
	go(0);
	port_system_loop(0);
	int active = 0, dragging = 0;
	for (int i = 0; i < path.length; i++)
	{
		switch (path.steps[i])
		{
		case focus: go(1); active = 1; break;
		case leave: go(0); active = 0; break;
		case lose_during_capture:
			if (!active && !dragging)
			{
				made_up.leaves_in_wait = 1;
				go(1);
			}
			break;
		case drag: port_system_loop(1); dragging = 1; break;
		case drop: port_system_loop(0); dragging = 0; break;
		case turn: later(); break;
		}
	}
	*key = active + 2 * dragging + 4 * port_system_input.hidden + 8 * port_system_input.hold_waits;
	later();
	if (active && !dragging)
		return is_held() ? NULL : "mouse never taken";
	return is_free() && !made_up.cursor ? NULL : "mouse still held or hidden";
}

/* A drag can take a release without telling the game. A Ctrl key the
   game saw go down should still work after the drag if it remains down. */
static const char *keys(struct path path, unsigned *key)
{
	memset(&port_system_input, 0, sizeof(port_system_input));
	int pressed = 0;
	made_up.control_held = 0;
	for (int i = 0; i < path.length; i++)
	{
		int action = path.steps[i];
		if (action < 2)
		{
			made_up.control_held = action == 0;
			if (!port_system_input.looping)
			{
				pressed = made_up.control_held;
				port_system_key(CONTROL, LEFT_CONTROL_SCAN << 16, pressed);
			}
		}
		else
		{
			port_system_loop(action == 2);
			if (!made_up.control_held)
				pressed = 0;
		}
	}
	*key = pressed + 2 * made_up.control_held + 4 * port_system_input.looping + 8 * port_system_input.controls[0];
	if (!port_system_input.looping && port_system_start_kept() != pressed)
		return "wrong Escape on focus loss";
	return NULL;
}

static uint64_t order_time;

/* The first tick wraps the low word. Later ticks allow the display to settle. */
static uint64_t PORT_SYSTEM_CALL order_ticks(void)
{
	return order_time;
}

/* The same delay must end the wait for capture at every end time, including zero. */
static const char *changes(struct path path, unsigned *key)
{
	enum { READY, CHANGING, SETTLING } phase = READY;
	unsigned ticks = 0;
	memset(&port_system_input, 0, sizeof(port_system_input));
	order_time = UINT32_MAX;
	for (int i = 0; i < path.length; i++)
		switch (path.steps[i])
		{
		case 0:
			phase = CHANGING;
			port_system_change_begins(NULL);
			break;
		case 1:
			if (phase == CHANGING)
			{
				phase = SETTLING;
				port_system_change_ends();
			}
			break;
		case 2:
			order_time += ticks++ ? 1000 : 1;
			port_system_end_hold_waits();
			if (phase == SETTLING && ticks > 1)
				phase = READY;
			break;
		}
	*key = phase + 3 * ticks + 32 * !port_system_input.changed_at;
	return port_system_input.changing == (phase != READY) ? NULL : "wrong wait for capture";
}

/* Run on the owner so sent messages are synchronous. The filtered wait
   should find exactly one wake after the first pump, even on a full queue. */
static const char *pumps(struct path path, unsigned *key)
{
	int pumped = 0, wakes = 0;
	port_system_threaded = 1;
	port_system_thread.going = 0;
	queue.count = 0;
	for (int i = 0; i < path.length; i++)
		if (!path.steps[i])
		{
			while (queue.count < QUEUE_ROOM)
				my_post(THE_WINDOW, PORT_SYSTEM_TIMER, 1, 0);
		}
		else
		{
			port_system_pump();
			pumped = 1;
		}
	for (int i = 0; i < queue.count; i++)
		wakes += queue.posted[i].message == PORT_SYSTEM_DO_GO;
	*key = queue.count * 4 + port_system_thread.going * 2 + pumped;
	return wakes == pumped ? NULL : "wrong wake count";
}

int main(void)
{
	char why[160] = "";
	thread_word = "0";
	made_up.wine = 1;
	if (!port_system_open(why, sizeof why))
		return 2;
	int failed = search(names, turn + 1, 8, replay);
	failed |= search((const char *[]){"Ctrl-down", "Ctrl-up", "drag", "drop"}, 4, 5, keys);
	port_system.ticks = order_ticks;
	failed |= search((const char *[]){"begin", "end", "tick"}, 3, 5, changes);
	failed |= search((const char *[]){"fill", "pump"}, 2, 5, pumps);
	return failed;
}
