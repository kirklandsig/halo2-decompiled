/* port/runtime/gamepad_reports_twice.c: one pad on Windows that is there twice.
   A program that shows a pad of gamepad_reports.c to Windows as an Xbox pad
   leaves the pad itself in the list, unless it hides it. One pad would
   then play for two players. The two are told apart by their presses: an
   Xbox pad that is this one has a press within a moment of each press here,
   with its sticks where these are.
   - A pad that comes while a gamepad of the library plays has no port until
     a press of its own that no such gamepad shares. So a second player's
     PlayStation pad plays from its first button on, and one that is shown
     twice never does.
   - A pad that had a port and comes back has it again at once, unless such a
     gamepad came while it was away: one that was there all along is no copy
     of it, which would have gone with it.
   - A pad that has a port keeps it when such a gamepad comes: that may be a
     friend's. A copy gains as many presses as the pad, each about as long
     after it as the last, and its sticks go where the pad's go. So twelve
     presses in a row at much the same distance, four with a stick pushed
     the same way, say that it is the same one, and then it takes this one's
     place at the player's port. (Two players who press a button over and
     over, to end a film, share many presses, and at one distance where both
     are even; their sticks rest.) */

#ifdef _WIN32

#include "monotonic.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "gamepad_reports.h"

#define PORT_REPORT_BEFORE_MS 40     /* a copy seen before its press, by a busy PC */
#define PORT_REPORT_AFTER_MS 150     /* how long to wait after a press before deciding */
#define PORT_REPORT_SPREAD_MS 60     /* how far a copy's distances may differ */
#define PORT_REPORT_SHARED_LEAST 12  /* so many shared presses in a row, */
#define PORT_REPORT_PUSHED_LEAST 4   /* and so many of them with a stick pushed: the same pad */
#define PORT_REPORT_PUSHED 12000     /* pushed: past the quarter by which the two may differ */

/* the buttons as bits: the eight digital ones, then A, B, X, Y, black, white
   (no trigger, which a copy may have elsewhere) */
static unsigned port_report_down(const struct port_report_state *state)
{
	unsigned down = state->buttons;
	int i;
	for (i = 0; i < PORT_ANALOG_LEFT_TRIGGER; i++)
		down |= state->analog[i] ? 0x100u << i : 0;
	return down;
}

void port_report_forget_presses(struct port_report_pad *pad)
{
	pad->pressed = 0;
	pad->down = 0;
	pad->shared = pad->pushed = 0;
}

/* counts a press that a gamepad of the library shares with this pad. The count
   starts over once the two are no longer alike in the way they were */
static void port_report_count_shared(struct port_report_pad *pad)
{
	long long when = 0;
	unsigned theirs = 0;
	port_windows_gamepad_like(NULL, pad->like, &when, &theirs);
	if (pad->distance < pad->least)
		pad->least = pad->distance;
	if (pad->distance > pad->most)
		pad->most = pad->distance;
	/* a copy gains as many presses as this one, give or take the one on its way */
	if (!pad->shared || pad->like != pad->like_before || theirs - pad->presses - pad->ahead + 1 > 2 ||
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

int port_report_compare(struct port_report_pad *pad, const struct port_report_state *state)
{
	const long long now = port_monotonic_ms();
	long long when = 0;
	unsigned theirs = 0;
	const unsigned down = port_report_down(state);
	int i;
	if (down & ~pad->down)
	{
		pad->presses++;
		if (!pad->pressed)
		{
			pad->pressed = now;
			pad->like = -1;
		}
	}
	pad->down = down;
	if (!pad->pressed)
		return 0;
	if (pad->like < 0)
	{
		pad->like = port_windows_gamepad_like(state->stick, pad->pressed - PORT_REPORT_BEFORE_MS, &when, &theirs);
		pad->distance = (int)(when - pad->pressed);
		pad->push = 0;
		for (i = 0; i < 4; i++)
			pad->push |= state->stick[i] > PORT_REPORT_PUSHED || state->stick[i] < -PORT_REPORT_PUSHED;
	}
	if (now - pad->pressed < PORT_REPORT_AFTER_MS)
		return 0;
	pad->pressed = 0;
	if (pad->like < 0)
	{
		pad->shared = pad->pushed = 0;
		if (__atomic_load_n(&port_report_beside, __ATOMIC_RELAXED))
			__atomic_store_n(&pad->apart, 1, __ATOMIC_RELAXED);
		return 0;
	}
	port_report_count_shared(pad);
	return pad->shared >= PORT_REPORT_SHARED_LEAST && pad->pushed >= PORT_REPORT_PUSHED_LEAST;
}

void port_report_give_way(struct port_report_pad *pad)
{
	int port;
	pthread_mutex_lock(&port_report_lock);
	port = pad->port;
	if (port >= 0)
		port_gamepad_disconnect(port);
	pad->port = pad->last_port = -1;
	pad->told_out = 1;
	pthread_mutex_unlock(&port_report_lock);
	pad->shared = pad->pushed = 0;
	__atomic_store_n(&pad->apart, 0, __ATOMIC_RELAXED);
	if (port < 0)
		return;
	port_windows_gamepad_moves(pad->like, port);
	fprintf(stderr, "port runtime: gamepads: the %s (%04lx:%04lx) in port %d is shown to Windows as an Xbox pad "
		"too, and plays as that one now\n", pad->kind->name, pad->model >> 16, pad->model & 0xffff, port + 1);
}

#endif
