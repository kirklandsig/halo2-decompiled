/* Search all orders of reads, ticks and a level change after an unread tap.
   clang -std=gnu11 -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/gamepad_hold_test.c -o build/gamepad_hold && build/gamepad_hold
*/
#define _GNU_SOURCE
#include <stdio.h>
#include <assert.h>
/* Keep the script's log out of the search results. */
#define fprintf(...) ((void)0)
#include "../gamepad_script.c"
#undef fprintf
#include "../../window/window_test_search.h"

/* Keep A's pressure and tell the script the game reads the pad on each read step. */
static int button;
void port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8], short x, short y, short rx, short ry)
{
	button = analog[0];
}
int port_gamepad_state_read(int port) { return 1; }
int port_gamepad_connected(int port) { return 0; }
void port_gamepad_connect(int port) {}
void port_gamepad_disconnect(int port) {}
void port_gamepad_port_calls(int port, void (*before)(int)) {}
int port_gamepad_film_shown(void) { return 0; }

enum { read_pad, advance, next_level, late_level };

/* Replay from the first tap. A relative step still counts from level tick zero,
   even when the preceding press had to wait for the tap's release. */
static const char *replay(struct path order, unsigned *key)
{
	char tap[] = "level1 tap a-button", press[] = "level2 press a-button 3t", mark[] = "+2t mark";
	struct port_script_step steps[4];
	struct port_script script = {.steps = steps, .capacity = 4, .previous = -1};
	assert(port_script_take_line(&script, "test", tap, 1));
	assert(port_script_take_line(&script, "test", press, 2));
	assert(port_script_take_line(&script, "test", mark, 3));
	port_script_first = port_script_ticks = port_script_level_base = 0;
	port_script_levels = 1;
	port_script_pads[0] = (struct port_script_state){.plugged = 1, .begun = 1};
	port_script_release_unread[0] = port_script_taps_down[0] = 0;
	memset(port_script_tapped, 0, sizeof(port_script_tapped));
	port_script_make_due(&script, PORT_SCRIPT_LEVELS, 0);
	int start = -1, reads = 0;
	for (int i = 0; i < order.length; i++)
	{
		switch (order.steps[i])
		{
		case next_level:
		case late_level:
			if (port_script_levels == 1)
			{
				port_script_levels++;
				port_script_level_base = port_script_ticks;
				if (order.steps[i] == late_level)
					port_script_ticks += 9;
			}
			break;
		case advance:
			port_script_ticks++;
			break;
		case read_pad:
			port_script_taps();
			if (reads < 2)
				reads++;
			break;
		}
		port_script_make_due(&script, PORT_SCRIPT_LEVELS, 0);
		port_script_make_due(&script, PORT_SCRIPT_TICKS, 0);
		if (reads == 2 && port_script_levels == 2 && start < 0)
			start = port_script_ticks;
	}
	if (steps[1].made != (start >= 0))
		return "press out of turn";
	if (start >= 0 && (steps[2].at != start + 3 || !!button != (port_script_ticks < start + 3)))
		return "wrong hold";
	if (start >= 0 && steps[3].at != port_script_level_base + 2)
		return "relative mark moved";

	/* At most ten steps plus nine ticks before the first look. Zero marks
	   a level or press still to come. */
	*key = reads;
	*key = *key * 12 + (port_script_levels == 1 ? 0 : 1 + (int)port_script_level_base);
	*key = *key * 21 + start + 1;
	*key = *key * 21 + (int)port_script_ticks;
	return NULL;
}

int main(void)
{
	const char *steps[] = {"read", "tick", "next level", "level at tick 9"};
	return search(steps, 4, 10, replay);
}
