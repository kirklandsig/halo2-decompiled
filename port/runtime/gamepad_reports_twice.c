/* port/runtime/gamepad_reports_twice.c checks whether Windows shows
   the same pad twice. Another program can present a pad as an Xbox pad
   through the Windows gamepad library while gamepad_reports.c still
   reads the pad's own reports. One pad could then play for two players.
   Compare the timing of button presses and the positions of the sticks
   to tell whether the library pad is a copy.
   - When a library pad is already playing, a new pad waits for a press
     that no library pad shares. After the comparison it can claim a port.
     If it gets one at once, that press is queued before the pad's current
     state, so the game sees a short one even if it is already over. A pad
     that has to wait for a free port can lose that press to a later one.
   - A returning pad can try to reclaim its port immediately if it has
     already shown that it is separate or if no library pad has arrived
     since it left. A library pad that stayed connected the whole time
     cannot be a copy that would have gone away with it.
   - A pad that has a port keeps it when such a gamepad comes: that may be a
     friend's. A copy gains about as many presses as the pad, with much
     the same delay each time, and its sticks follow the pad's sticks.
     A press starts a comparison. Further presses during that comparison
     add to the press count without starting another comparison. It ends
     with the first state compared at least PORT_REPORT_AFTER_MS later.
     After another PORT_REPORT_QUIET_MS the sender can finish it too
     (port_report_judge_press).
     Twelve matches in a row with the same library pad and similar delays,
     including four with a stick pushed the same way, identify a copy.
     The difference between the press counts must stay within one of its
     value at the first match. The library pad then tries to take this
     pad's place at the player's port. Two players
     pressing a button repeatedly to end a film can match many times
     with a steady delay, but their sticks rest. */

#ifdef _WIN32

#include <limits.h>

#include "monotonic.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "gamepad_reports.h"

#define PORT_REPORT_BEFORE_MS 40     /* a copy seen before its press, by a busy PC */
#define PORT_REPORT_AFTER_MS 150     /* how long to wait after a press before deciding, */
#define PORT_REPORT_QUIET_MS 100     /* and how much longer if the pad says nothing more */
#define PORT_REPORT_SPREAD_MS 60     /* how far a copy's distances may differ */
#define PORT_REPORT_SHARED_LEAST 12  /* so many shared presses in a row, */
#define PORT_REPORT_PUSHED_LEAST 4   /* and so many of them with a stick pushed: the same pad */
#define PORT_REPORT_PUSHED 12000     /* a stick reading past this is a push. Matching axes differ by less than PORT_WINPAD_ALIKE (gamepad_windows.c) */

/* Use the library's bits to recognize a held button across a reconnection. */
static unsigned port_report_down(const struct port_report_state *state, int swap_xy)
{
	const unsigned analog[] = {PORT_WINPAD_A, PORT_WINPAD_B, swap_xy ? PORT_WINPAD_Y : PORT_WINPAD_X,
		swap_xy ? PORT_WINPAD_X : PORT_WINPAD_Y, PORT_WINPAD_RIGHT_BUMPER, PORT_WINPAD_LEFT_BUMPER};
	unsigned down = state->buttons;
	int i;
	for (i = 0; i < PORT_ANALOG_LEFT_TRIGGER; i++)
		down |= state->analog[i] ? analog[i] : 0;
	return down;
}

void port_report_forget_presses(struct port_report_pad *pad)
{
	pad->pressed = 0;
	pad->by_press = 0;
	pad->down = 0;
	pad->shared = pad->pushed = 0;
}

/* Count one match with a library pad. Start a new run if the matching
   pad changes, if the difference between the two press counts changes
   by more than one from the first match, or if the spread of the delays
   exceeds PORT_REPORT_SPREAD_MS. */
static void port_report_count_shared(struct port_report_pad *pad)
{
	const unsigned theirs = port_windows_gamepad_presses(pad->like);
	unsigned drift;
	if (pad->distance < pad->least)
		pad->least = pad->distance;
	if (pad->distance > pad->most)
		pad->most = pad->distance;
	/* Allow one press still on its way in either direction. Unsigned -1 is UINT_MAX. */
	drift = theirs - pad->presses - pad->ahead;
	if (!pad->shared || pad->like != pad->like_before || (drift > 1 && drift != UINT_MAX) ||
		pad->most - pad->least > PORT_REPORT_SPREAD_MS)
	{
		pad->shared = pad->pushed = 0;
		pad->least = pad->most = pad->distance;
		pad->ahead = theirs - pad->presses;
		pad->like_before = pad->like;
	}
	pad->pushed += pad->push;
	pad->shared++;
}

/* One comparison runs over several calls. A state with a newly pressed button
   starts it. Each call then looks for a library pad with a press at about that
   time and similar sticks, until one is found. The first call after
   PORT_REPORT_AFTER_MS decides. A match counts toward the run of shared
   presses. Without a match the run ends, and the pad is marked as apart if a
   library pad was playing at the last update. */
int port_report_compare(struct port_report_pad *pad, const struct port_report_state *state)
{
	const long long now = port_monotonic_ms();
	long long when = 0;
	const unsigned down = port_report_down(state, pad->swap_xy), fresh = down & ~pad->down;
	int i;
	pad->compared = *state;
	if (fresh && (!pad->copy_port || (fresh & ~port_windows_gamepad_held(pad->copy_port - 1))))
	{
		pad->presses++;
		if (!pad->pressed)
		{
			pad->pressed = now;
			pad->press = *state;
			pad->like = -1;
		}
	}
	pad->down = down;
	if (!pad->pressed)
		return 0;
	if (pad->like < 0)
	{
		pad->like = port_windows_gamepad_like(state->stick, pad->pressed - PORT_REPORT_BEFORE_MS, &when);
		pad->distance = (int)(when - pad->pressed);
		pad->push = 0;
		for (i = 0; i < 4; i++)
			pad->push |= state->stick[i] > PORT_REPORT_PUSHED || state->stick[i] < -PORT_REPORT_PUSHED;
	}
	/* (sooner than port_report_press_is_due, which is for a pad that says nothing more) */
	if (now - pad->pressed < PORT_REPORT_AFTER_MS)
		return 0;
	pad->pressed = 0;
	if (pad->like < 0)
	{
		pad->shared = pad->pushed = 0;
		if (__atomic_load_n(&port_report_beside, __ATOMIC_RELAXED))
		{
			pad->by_press = !pad->apart;
			__atomic_store_n(&pad->apart, 1, __ATOMIC_RELAXED);
		}
		return 0;
	}
	port_report_count_shared(pad);
	return pad->shared >= PORT_REPORT_SHARED_LEAST && pad->pushed >= PORT_REPORT_PUSHED_LEAST;
}

int port_report_press_is_due(const struct port_report_pad *pad)
{
	return pad->pressed && port_monotonic_ms() - pad->pressed >= PORT_REPORT_AFTER_MS + PORT_REPORT_QUIET_MS;
}

static void port_report_yield_link(struct port_report_pad *pad, int port)
{
	if (port >= 0)
		pad->copy_port = port + 1;
	pad->port = pad->last_port = -1;
	pad->told_out = 1;
	pad->pressed = 0;
	pad->by_press = pad->in_line = 0;
	pad->shared = pad->pushed = 0;
	__atomic_store_n(&pad->apart, 0, __ATOMIC_RELAXED);
}

void port_report_give_way(struct port_report_pad *pad)
{
	int port;
	pthread_mutex_lock(&port_report_lock);
	port = pad->port;
	/* The port may have moved while this link was comparing the press. */
	for (struct port_report_pad *other = port_report_pads; other < port_report_pads + PORT_REPORT_PADS; other++)
	{
		if (port >= 0 && other->port >= 0)
			continue;
		const int starting = !other->spoke && pad->number && pad->number == other->last_number &&
			pad->model == other->model && pad->kind->cable(pad) != other->last_cable;
		if (!starting && !port_report_are_links(pad, other))
			continue;
		if (other->port >= 0)
			port = other->port;
		port_report_yield_link(other, port);
	}
	port_gamepad_disconnect(port);
	port_report_yield_link(pad, port);
	pthread_mutex_unlock(&port_report_lock);
	if (port < 0)
		return;
	port_windows_gamepad_moves(pad->like, port);
	fprintf(stderr, "port runtime: gamepads: the %s (%04lx:%04lx) in port %d is shown to Windows as an Xbox pad "
		"too, and plays as that one now\n", pad->kind->name, pad->model >> 16, pad->model & 0xffff, port + 1);
}

#endif
