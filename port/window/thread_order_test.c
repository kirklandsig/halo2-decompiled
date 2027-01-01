/* Losing focus gives the mouse back even if it happens while Wine
   is confining the pointer.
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
   Open, Windows never returns           A deadline would also give up on a slow PC.
   Open, fill queue, first poll          Blocking the start message this way takes 10,000
                                         queued messages before the first poll.
   Set first scale, read status          Only tests read the scale, and they can wait for
   on another thread at the same time    the window to open. */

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

int main(void)
{
	char why[160] = "";
	thread_word = "0";
	made_up.wine = 1;
	if (!port_system_open(why, sizeof why))
		return 2;
	return search(names, turn + 1, 8, replay);
}
