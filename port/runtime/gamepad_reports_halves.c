/* port/runtime/gamepad_reports_halves.c pairs a left and a right Joy-Con
   as one Windows gamepad. Each half has its own device and reader thread.
   The game needs both sticks.

   New halves pair in table order. Returning halves prefer their previous
   partners but can pair with new halves. To join two halves that remember
   different partners, hold L and R on them at the same time.

   A lone half waits without a port. The left half's record holds the
   pair's port and the presses used to check for duplicate pads. When
   either half leaves, the game loses the gamepad and the other half
   waits again. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"
#include "gamepad_reports.h"

struct port_report_pad *port_report_front(struct port_report_pad *pad)
{
	return pad->half == PORT_REPORT_RIGHT_HALF && pad->other_half ? pad->other_half : pad;
}

static void port_report_tell_half(const struct port_report_pad *pad, int other_pair_waiting)
{
	const int left = pad->half == PORT_REPORT_LEFT_HALF;
	fprintf(stderr, "port runtime: gamepads: the %s half of a gamepad is there (%04lx:%04lx). It plays once the %s one is there too.%s\n",
		left ? "left" : "right", pad->model >> 16, pad->model & 0xffff, left ? "right" : "left",
		other_pair_waiting ? " To join halves that played with others, hold L and R on them at once." : "");
}

void port_report_forget_half(struct port_report_pad *pad)
{
	if (pad->last_half)
		pad->last_half->last_half = NULL;
	pad->last_half = NULL;
}

/* whether a half's shoulder button is held: L on the left one, R on the right one */
static int port_report_bumper(const struct port_report_pad *pad)
{
	return pad->share.analog[pad->half == PORT_REPORT_LEFT_HALF ? PORT_ANALOG_WHITE : PORT_ANALOG_BLACK] != 0;
}

/* Return 1 if any newly opened half is still waiting for its first
   game state within the startup time limit. The caller holds the
   table lock. */
static int port_report_half_begins(void)
{
	const struct port_report_pad *pad;
	for (pad = port_report_pads; pad < port_report_pads + PORT_REPORT_PADS; pad++)
		if (port_report_begins(pad) && pad->kind->half)
			return 1;
	return 0;
}

/* Count waiting halves of SIDE in table slots before END. Count only
   halves with neither a current nor a remembered partner.
   The caller holds the table lock. */
static int port_report_new_halves(enum port_report_half side, const struct port_report_pad *end)
{
	const struct port_report_pad *other;
	int count = 0;
	for (other = port_report_pads; other < end; other++)
		count += other->half == side && !other->other_half && !other->last_half;
	return count;
}

enum
{
	PORT_REPORT_NO_MATCH,
	PORT_REPORT_FALLBACK_PARTNER,
	PORT_REPORT_NEW_PARTNER,
	PORT_REPORT_PREVIOUS_PARTNER
};

/* Return true if PAD can pair with the new half FRESH. New halves pair in
   table order: the first left one with the first right one, and so on.
   A returning PAD can take only a new half that is left over after the new
   pairs. The caller holds the table lock. */
static int port_report_new_half_fits(const struct port_report_pad *pad, const struct port_report_pad *fresh)
{
	const int place = port_report_new_halves(fresh->half, fresh);
	if (pad->last_half)
		return place >= port_report_new_halves(pad->half, port_report_pads + PORT_REPORT_PADS);
	return place == port_report_new_halves(pad->half, pad);
}

/* Rank OTHER as a partner for PAD. Return 0 if they cannot pair.
   Prefer the previous partner, then a new half that fits the order
   of the waiting halves. A half with a different previous partner
   ranks last. It can pair with a new PAD, or with a returning PAD
   if the player holds L and R on the two halves at once.
   The caller holds the table lock. */
static int port_report_fit(const struct port_report_pad *pad, const struct port_report_pad *other)
{
	if (other == pad->last_half)
		return PORT_REPORT_PREVIOUS_PARTNER;
	if (!other->last_half)
		return port_report_new_half_fits(pad, other) ? PORT_REPORT_NEW_PARTNER : PORT_REPORT_NO_MATCH;
	if (!pad->last_half || (port_report_bumper(pad) && port_report_bumper(other)))
		return PORT_REPORT_FALLBACK_PARTNER;
	return PORT_REPORT_NO_MATCH;
}

/* Return the first of the best matches, or NULL. Set *other_pair_waiting
   if a candidate was rejected because both halves remember different partners.
   The caller holds the table lock. */
static struct port_report_pad *port_report_partner(const struct port_report_pad *pad, int *other_pair_waiting)
{
	struct port_report_pad *other, *best = NULL;
	int best_fit = PORT_REPORT_NO_MATCH;
	*other_pair_waiting = 0;
	for (other = port_report_pads; other < port_report_pads + PORT_REPORT_PADS; other++)
	{
		int fit;
		if (other->half == PORT_REPORT_WHOLE || other->half == pad->half || other->other_half)
			continue;
		fit = port_report_fit(pad, other);
		if (fit == PORT_REPORT_NO_MATCH && other->last_half)
			*other_pair_waiting = 1;
		if (fit > best_fit)
		{
			best = other;
			best_fit = fit;
		}
	}
	return best;
}

void port_report_part(struct port_report_pad *pad)
{
	struct port_report_pad *other = pad->other_half;
	int other_pair_waiting;
	/* While they are still paired, the departing half is not a candidate. */
	port_report_partner(other, &other_pair_waiting);
	other->other_half = pad->other_half = NULL;
	other->told_alone = 1;
	port_report_tell_half(other, other_pair_waiting);
}

/* Find a partner for a waiting half. Previous partners can pair at once.
   Each half has its own reader thread, so several players' halves can
   report in any order at startup. Before making a new pair, wait for
   each newly opened half's first state or the end of its startup time. */
static void port_report_match(struct port_report_pad *pad)
{
	struct port_report_pad *best;
	int all_told, other_pair_waiting, tells = 0;
	pthread_mutex_lock(&port_report_lock);
	if (pad->half == PORT_REPORT_WHOLE)
	{
		pad->half = pad->kind->half(pad);
		pad->told_alone = 0;
	}
	all_told = !port_report_half_begins();
	best = port_report_partner(pad, &other_pair_waiting);
	if (best && (all_told || best == pad->last_half))
	{
		port_report_forget_half(pad);
		port_report_forget_half(best);
		pad->other_half = pad->last_half = best;
		best->other_half = best->last_half = pad;
		pad->in_line = best->in_line = 0;
	}
	else
	{
		pad->in_line = !all_told;
		tells = all_told && !pad->told_alone;
		pad->told_alone |= tells;
	}
	pthread_mutex_unlock(&port_report_lock);
	if (tells)
		port_report_tell_half(pad, other_pair_waiting);
}

struct port_report_pad *port_report_join(struct port_report_pad *pad, struct port_report_state *state)
{
	const struct port_report_state *other;
	int i;
	pad->share = *state;
	if (!pad->other_half)
		port_report_match(pad);
	if (!pad->other_half)
		return NULL;
	other = &pad->other_half->share;
	state->buttons |= other->buttons;
	for (i = 0; i < PORT_ANALOG_COUNT; i++)
		state->analog[i] |= other->analog[i];
	for (i = 0; i < 4; i++)
		state->stick[i] |= other->stick[i];
	return port_report_front(pad);
}

#endif
