/* port/runtime/gamepad_evdev_twice.c: one gamepad on Linux that is there twice,
   as itself and as a device that a program made, as Steam does. The copy is
   told by its presses, which come just before or after the real pad's. A copy
   without a port gets none. A copy that plays already hands its port to the
   real pad after enough such presses in a row. A program's pad whose presses
   are its own plays like any other.

   Start with port_evdev_look, which takes the new presses of each report.
   port_evdev_settle decides about a press that no real pad has matched in
   time. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gamepad_evdev.h"
#include "monotonic.h"

/* A copy's press comes at most so long after the real pad's, or so long before
   it (nanoseconds) */
#define PORT_EVDEV_COPY_AFTER 150000000ull
#define PORT_EVDEV_COPY_BEFORE 40000000ull
/* how long the newer link must be quiet before the older one may take over (milliseconds) */
#define PORT_EVDEV_LINK_QUIET_MS 2000
/* A program's pad that plays is found to be a copy after so many presses in a row
   that a real pad shares, at distances that differ by no more than the spread
   (nanoseconds) */
#define PORT_EVDEV_COPY_SHARES 12
#define PORT_EVDEV_COPY_SPREAD 40000000ll

/* The bits of what is down: sixteen for the digital buttons, eight for the analog
   ones past a quarter, and for the sticks' four axes past half way four to the
   one side and four to the other. Also gives the digital buttons and how far
   each analog one is pressed */
#define PORT_EVDEV_BUTTONS 0x00ffffffu /* all but the sticks */
unsigned port_evdev_down(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT])
{
	short sticks[4];
	unsigned down;
	int i;
	port_evdev_state(pad, buttons, analog, sticks);
	down = *buttons;
	for (i = 0; i < PORT_ANALOG_COUNT; i++)
		down |= analog[i] > 0x40 ? 0x10000u << i : 0;
	for (i = 0; i < 4; i++)
		down |= sticks[i] > 0x4000 ? 0x1000000u << i : sticks[i] < -0x4000 ? 0x10000000u << i : 0;
	return down;
}

/* Finds a port for a pad that has none and gives the game the pad's state,
   after any buttons saved from the press that waited. The pad stays without
   a port if no claim succeeds. The caller holds the lock.

   A virtual pad first tries the lowest port whose real pad has "spoke"
   clear in port_evdev_last. That real pad then has no port. A non-sync
   event outside a gap sets the flag. A real pad that reclaims its
   remembered port keeps the flag. A new claimant that gets a port through
   port_gamepad_claim clears it. */
static void port_evdev_play(struct port_evdev_pad *pad)
{
	int i, silent = -1;
	for (i = 0; i < PORT_EVDEV_MAX && pad->is_virtual; i++)
	{
		const struct port_evdev_pad *other = &port_evdev_pads[i];
		if (other->fd >= 0 && !other->is_virtual && other->port >= 0 && other->port < PORT_EVDEV_PORTS && !port_evdev_last[other->port].spoke &&
			(silent < 0 || other->port < port_evdev_pads[silent].port))
			silent = i;
	}
	if (silent >= 0)
	{
		pad->port = port_evdev_pads[silent].port;
		port_gamepad_disconnect(pad->port);
		port_evdev_put(&port_evdev_pads[silent], -1);
		if (port_gamepad_claim_port(pad->port) != pad->port)
			pad->port = -1;
		else
			port_evdev_remember(pad->port, port_evdev_who(pad));
	}
	if (pad->port < 0)
		port_evdev_put(pad, port_evdev_claim(port_evdev_who(pad)));
	if (pad->port < 0)
		return;
	if (!pad->is_virtual && pad->port < PORT_EVDEV_PORTS)
		port_evdev_last[pad->port].spoke = 1; /* its press brought it here */
	/* The press that was looked at may be over, and one given before
	   port_gamepad_device waits for the game's read */
	if (pad->pressed)
		port_gamepad_set_state(pad->port, pad->press_buttons, pad->press_analog, 0, 0, 0, 0);
	port_gamepad_device(pad->port);
	port_evdev_publish(pad);
	fprintf(stderr, "port runtime: gamepads: the gamepad %04x:%04x plays in port %d now%s\n", pad->who.id.vendor, pad->who.id.product,
		pad->port + 1, silent >= 0 ? ", in the place of one that has said nothing" : "");
}

/* Returns 1 if the virtual pad's press at WHEN falls between 40 ms before
   and 150 ms after the real pad's press at THEIRS, inclusive. A zero
   THEIRS means no press. Only the times have to match. */
static int port_evdev_times_match(uint64_t when, uint64_t theirs)
{
	return theirs && theirs <= when + PORT_EVDEV_COPY_BEFORE && theirs + PORT_EVDEV_COPY_AFTER >= when;
}

/* Records a match between virtual pad COPY and real pad PAD. The caller
   holds the lock. AFTER is the time of COPY's press minus the time of
   PAD's press in nanoseconds. A negative value means COPY came first.

   Clear the pending press even if COPY has no port. If it has a port,
   count consecutive matches with the same real pad at similar delays.
   After enough matches, disconnect both pads and try to give COPY's
   port to PAD. */
static void port_evdev_note_match(struct port_evdev_pad *copy, struct port_evdev_pad *pad, long long after)
{
	const int port = copy->port;
	copy->pressed = 0;
	if (port < 0)
		return;
	if (copy->like != pad)
		copy->shares = 0;
	copy->like = pad;
	if (!copy->shares || after < copy->least)
		copy->least = after;
	if (!copy->shares || after > copy->most)
		copy->most = after;
	copy->shares++;
	if (copy->most - copy->least > PORT_EVDEV_COPY_SPREAD)
	{
		copy->shares = 1;
		copy->least = copy->most = after;
	}
	if (copy->shares < PORT_EVDEV_COPY_SHARES)
		return;
	/* The cable may have taken over since the matching press. */
	struct port_evdev_pad *link;
	if (pad->port < 0 && !pad->half && (link = port_evdev_link(&pad->who)) && link->port >= 0)
		pad = link;
	copy->shares = 0;
	copy->port = -1;
	port_gamepad_disconnect(port);
	port_gamepad_disconnect(pad->port);
	/* Leave only one remembered port for a pad that can change links. */
	if (pad->port >= 0 && pad->port < PORT_EVDEV_PORTS && pad->who.number[strspn(pad->who.number, "0:-")])
		port_evdev_remember(pad->port, NULL);
	port_evdev_put(pad, port_gamepad_claim_port(port));
	if (pad->port >= 0 && pad->port < PORT_EVDEV_PORTS)
	{
		port_evdev_remember(port, port_evdev_who(pad));
		port_evdev_last[port].spoke = 1;
		port_gamepad_device(port);
		port_evdev_publish(pad);
	}
	fprintf(stderr, "port runtime: gamepads: the gamepad %04x:%04x, which a program shows, is the gamepad %04x:%04x; that one plays "
		"in port %d now\n", copy->who.id.vendor, copy->who.id.product, pad->who.id.vendor, pad->who.id.product, port + 1);
}

/* Return true if this real pad shared the virtual pad's press at WHEN.
   Count the match only if the virtual pad has a port.
   Prefer the delay nearest the middle of this run, or zero for a new run. */
static int port_evdev_try_match(struct port_evdev_pad *copy, struct port_evdev_pad *pad, uint64_t when)
{
	const long long delay = copy->like == pad && copy->shares ? (copy->least + copy->most) / 2 : 0;
	long long best = 0;
	int i, found = 0;
	if (pad->fd < 0 || pad->is_virtual || port_evdev_lone_half(pad))
		return 0;
	for (i = 0; i < PORT_EVDEV_STIRS; i++)
	{
		const uint64_t matched = pad->stirred[i];
		if (port_evdev_times_match(when, matched))
		{
			const long long after = (long long)(when - matched);
			if (!found || llabs(after - delay) < llabs(best - delay))
				best = after;
			found = 1;
		}
	}
	if (found)
		port_evdev_note_match(copy, pad, best);
	return found;
}

/* Checks a report's new presses for signs that a program's pad copies a real
   one. It may join halves or move pads between ports. Called with the lock.

   A half that waits for its other one goes no further, unless this press has
   just joined the two. A real pad's press is noted and compared with the
   presses of programs' pads that still wait. A button on a program's pad is
   compared with the last presses of the real pads unless the pad is already
   known to be separate. Each virtual pad keeps its first unmatched press
   for port_evdev_settle until a match or settlement clears it. */
void port_evdev_look(struct port_evdev_pad *pad)
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	const unsigned down = port_evdev_down(pad, &buttons, analog), fresh = down & ~pad->down;
	uint64_t when = pad->when;
	struct port_evdev_pad *other;
	pad->down = down;
	pad->heard = port_monotonic_ms();
	/* one gamepad on two links: the newer one plays, or the older once the newer has been quiet for a while */
	if (pad->port < 0 && !pad->is_virtual && !pad->half && (other = port_evdev_link(&pad->who)) && other->port >= 0)
	{
		if (pad->arrival < other->arrival && pad->heard - other->heard < PORT_EVDEV_LINK_QUIET_MS)
			return;
		pad->port = other->port;
		other->port = -1;
	}
	if (fresh && port_evdev_lone_half(pad))
		port_evdev_half_pressed(pad);
	if (!fresh || port_evdev_lone_half(pad))
		return;
	if (pad->apart)
	{
		/* A pad known to be separate tries again if it still has no port. */
		if (pad->port < 0 && (fresh & PORT_EVDEV_BUTTONS))
			port_evdev_play(pad);
		return;
	}
	if (!when)
		when = port_monotonic_ns();
	if (!pad->is_virtual)
	{
		if (pad->half == PORT_EVDEV_LEFT_HALF)
			pad = pad->other_half; /* the right one has the presses of both: a copy shows the two as one */
		pad->stirred[pad->stirs++ % PORT_EVDEV_STIRS] = when;
		for (other = port_evdev_pads; other < port_evdev_pads + PORT_EVDEV_MAX; other++)
			if (other->fd >= 0 && other->pressed && port_evdev_times_match(other->pressed, when))
				port_evdev_note_match(other, pad, (long long)(other->pressed - when));
		if (pad->port < 0)
			port_evdev_play(pad);
		return;
	}
	if (!(fresh & PORT_EVDEV_BUTTONS))
		return;
	pad->used = 1;
	/* Prefer the previous match when two players press at once. */
	if (pad->like && port_evdev_try_match(pad, pad->like, when))
		return;
	for (other = port_evdev_pads; other < port_evdev_pads + PORT_EVDEV_MAX; other++)
		if (other != pad->like && port_evdev_try_match(pad, other, when))
			return;
	if (!pad->pressed)
	{
		pad->beside = 0;
		for (int i = 0; i < PORT_EVDEV_MAX; i++)
			if (port_evdev_pads[i].fd >= 0 && !port_evdev_pads[i].is_virtual && !port_evdev_lone_half(&port_evdev_pads[i]))
				pad->beside |= 1u << i;
		pad->pressed = when;
		pad->press_buttons = buttons;
		memcpy(pad->press_analog, analog, sizeof(analog));
	}
}

/* Gives a program's pad a chance to claim a port once its press has gone
   unmatched by a real pad long enough. Returns whether any press is still
   waiting for a match. Called with the lock. */
int port_evdev_settle(void)
{
	uint64_t now = port_monotonic_ns();
	int i, waiting_for_match = 0;
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[i];
		if (pad->fd < 0 || !pad->pressed)
			continue;
		if (now < pad->pressed + PORT_EVDEV_COPY_AFTER)
		{
			waiting_for_match = 1;
			continue;
		}
		pad->shares = 0;
		pad->apart = pad->beside != 0; /* A pad that woke during the wait could still be the original. */
		if (pad->port < 0)
			port_evdev_play(pad);
		pad->pressed = 0;
	}
	return waiting_for_match;
}
