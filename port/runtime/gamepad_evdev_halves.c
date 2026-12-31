/* port/runtime/gamepad_evdev_halves.c: a gamepad in two halves on Linux, as
   Nintendo's Joy-Con are. The kernel shows each half as a device of its own:
   the left one with a stick and the direction pad, the right one with a stick
   and the four buttons. The game needs both sticks, so the two play as one
   gamepad in one port. A half alone waits, in no port, unless there is a
   mapping for it or a program made the device.

   New halves pair in the order of their entries. The backend remembers
   up to eight pairs, dropping the oldest when it needs room. It prefers
   a remembered partner so two players can reconnect their four halves
   in any order. A new half can take an absent partner's place. To pair
   two halves that remember different partners, hold L and R together. */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "gamepad_evdev.h"

/* Identifies a left half, a right half or a whole gamepad from its
   controls. Only Nintendo devices qualify as halves. Both halves in a
   charging grip report the grip's model number. Nintendo's other pads
   have both sticks or the four buttons beside the left stick. */
enum port_evdev_half port_evdev_which_half(const struct port_evdev_description *description)
{
	const int buttons = port_bit(description->keys, BTN_A), directions = port_bit(description->keys, BTN_DPAD_UP);
	const int left = port_bit(description->axes, ABS_X), right = port_bit(description->axes, ABS_RX);
	if (description->who.id.vendor != PORT_EVDEV_NINTENDO)
		return PORT_EVDEV_WHOLE;
	return left && directions && !right && !buttons ? PORT_EVDEV_LEFT_HALF :
		right && buttons && !left && !directions ? PORT_EVDEV_RIGHT_HALF : PORT_EVDEV_WHOLE;
}

int port_evdev_lone_half(const struct port_evdev_pad *pad)
{
	return pad->half != PORT_EVDEV_WHOLE && !pad->other_half;
}

/* The two small buttons on the edge by which a half is held on its side: the
   kernel gives them the names of the other half's bumper and trigger */
int port_evdev_edge_button(const struct port_evdev_pad *pad, int code)
{
	return (pad->half == PORT_EVDEV_LEFT_HALF && (code == BTN_TR || code == BTN_TR2)) ||
		(pad->half == PORT_EVDEV_RIGHT_HALF && (code == BTN_TL || code == BTN_TL2));
}

void port_evdev_put(struct port_evdev_pad *pad, int port)
{
	pad->port = port;
	if (pad->other_half)
		pad->other_half->port = port;
}

const struct port_evdev_identity *port_evdev_who(const struct port_evdev_pad *pad)
{
	if (!pad->described)
		return NULL;
	return pad->half == PORT_EVDEV_LEFT_HALF && pad->other_half ? &pad->other_half->who : &pad->who;
}

void port_evdev_add_half(const struct port_evdev_pad *half, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT], short sticks[4])
{
	unsigned short its_buttons;
	unsigned char its_analog[PORT_ANALOG_COUNT];
	short its_sticks[4];
	int i;
	port_evdev_state(half, &its_buttons, its_analog, its_sticks);
	*buttons |= its_buttons;
	for (i = 0; i < PORT_ANALOG_COUNT; i++)
		analog[i] |= its_analog[i]; /* (0 or 255: no half has a trigger that is an axis) */
	for (i = 0; i < 4; i++)
		sticks[i] |= its_sticks[i]; /* (the stick that a half has not is 0) */
}

/* ---- which two go together ---- */

/* The remembered pairs, called couples here: the halves that paired last,
   the newest last. A pair counts even if it gets no port. A couple stays
   when its halves part. A half is in one couple at most. */
#define PORT_EVDEV_COUPLES 8
static struct port_evdev_couple
{
	struct port_evdev_identity left, right;
} port_evdev_couples[PORT_EVDEV_COUPLES];
static int port_evdev_couple_count;

/* Returns true if the device ID and number match. A wireless half has
   its own number. If the number is empty, the location must match too. */
static int port_evdev_same(const struct port_evdev_identity *one, const struct port_evdev_identity *other)
{
	return memcmp(one, other, one->number[0] ? offsetof(struct port_evdev_identity, where) : sizeof(*one)) == 0;
}

/* the couple a half is in, or -1 */
static int port_evdev_couple_of(const struct port_evdev_pad *pad)
{
	int i;
	for (i = 0; i < port_evdev_couple_count; i++)
		if (port_evdev_same(pad->half == PORT_EVDEV_LEFT_HALF ? &port_evdev_couples[i].left : &port_evdev_couples[i].right, &pad->who))
			return i;
	return -1;
}

static void port_evdev_forget_couple(int couple)
{
	if (couple < 0)
		return;
	port_evdev_couple_count--;
	memmove(&port_evdev_couples[couple], &port_evdev_couples[couple + 1],
		(size_t)(port_evdev_couple_count - couple) * sizeof(port_evdev_couples[0]));
}

static void port_evdev_remember_couple(const struct port_evdev_pad *pad)
{
	const struct port_evdev_pad *left = pad->half == PORT_EVDEV_LEFT_HALF ? pad : pad->other_half;
	port_evdev_forget_couple(port_evdev_couple_of(pad));
	port_evdev_forget_couple(port_evdev_couple_of(pad->other_half));
	if (port_evdev_couple_count == PORT_EVDEV_COUPLES)
		port_evdev_forget_couple(0);
	port_evdev_couples[port_evdev_couple_count].left = left->who;
	port_evdev_couples[port_evdev_couple_count++].right = left->other_half->who;
}

/* whether the bumper on top of a half is held: L on the left one, R on the right */
static int port_evdev_bumper(const struct port_evdev_pad *pad)
{
	return pad->analog[pad->half == PORT_EVDEV_LEFT_HALF ? PORT_ANALOG_WHITE : PORT_ANALOG_BLACK] != 0;
}

/* How well two halves fit together, the worst first. port_evdev_match takes
   the half with the greatest value. */
enum
{
	PORT_EVDEV_NO_MATCH,
	PORT_EVDEV_FALLBACK_PARTNER,
	PORT_EVDEV_NEW_PARTNER,
	PORT_EVDEV_PREVIOUS_PARTNER
};

/* Returns how well OTHER fits PAD as its other half, as one of the values
   above. The previous partner fits best, then a new half. A half with
   another partner can still pair with a new pad or when both bumpers are
   held. */
static int port_evdev_fit(const struct port_evdev_pad *pad, const struct port_evdev_pad *other)
{
	const int couple = port_evdev_couple_of(pad), other_couple = port_evdev_couple_of(other);
	if (couple >= 0 && other_couple == couple)
		return PORT_EVDEV_PREVIOUS_PARTNER;
	if (other_couple < 0)
		return PORT_EVDEV_NEW_PARTNER;
	if (couple < 0 || (port_evdev_bumper(pad) && port_evdev_bumper(other)))
		return PORT_EVDEV_FALLBACK_PARTNER;
	return PORT_EVDEV_NO_MATCH;
}

/* Return the first of the best matches, or NULL. Set *rejected_half
   if a candidate was rejected because both halves remember different partners.
   The caller holds the table lock. */
static struct port_evdev_pad *port_evdev_match(const struct port_evdev_pad *pad, int *rejected_half)
{
	struct port_evdev_pad *other, *best = NULL;
	int best_fit = PORT_EVDEV_NO_MATCH;
	*rejected_half = 0;
	for (other = port_evdev_pads; other < port_evdev_pads + PORT_EVDEV_MAX; other++)
	{
		int fit;
		if (other->fd < 0 || !port_evdev_lone_half(other) || other->half == pad->half)
			continue;
		fit = port_evdev_fit(pad, other);
		if (fit == PORT_EVDEV_NO_MATCH)
			*rejected_half = 1;
		if (fit > best_fit)
		{
			best = other;
			best_fit = fit;
		}
	}
	return best;
}

/* Join two matched halves and return their port, or PORT_EVDEV_WAITS if all ports are taken. */
static int port_evdev_join_pair(struct port_evdev_pad *pad, struct port_evdev_pad *other)
{
	pad->other_half = other;
	other->other_half = pad;
	port_evdev_remember_couple(pad);
	port_evdev_put(pad, port_evdev_choose_port(0, port_evdev_who(pad)));
	if (pad->port < 0)
		return PORT_EVDEV_WAITS; /* four play already; a press looks for a port again (port_evdev_look) */
	port_gamepad_device(pad->port);
	port_evdev_publish(pad);
	fprintf(stderr, "port runtime: gamepads: the two halves of a gamepad (%04x:%04x and %04x:%04x) play in port %d\n", other->who.id.vendor,
		other->who.id.product, pad->who.id.vendor, pad->who.id.product, pad->port + 1);
	return pad->port;
}

int port_evdev_join(struct port_evdev_pad *pad)
{
	const int is_left = pad->half == PORT_EVDEV_LEFT_HALF;
	int rejected_half;
	struct port_evdev_pad *other = port_evdev_match(pad, &rejected_half);
	if (!other)
	{
		fprintf(stderr, "port runtime: gamepads: the %s half of a gamepad is there (%04x:%04x). It plays once the %s one is there too.%s\n",
			is_left ? "left" : "right", pad->who.id.vendor, pad->who.id.product, is_left ? "right" : "left",
			rejected_half ? " (The one that waits played with another. To make one gamepad of the two, hold L and R on them at once.)" : "");
		return PORT_EVDEV_WAITS;
	}
	return port_evdev_join_pair(pad, other);
}

void port_evdev_half_pressed(struct port_evdev_pad *pad)
{
	int rejected_half;
	struct port_evdev_pad *other;
	if (!port_evdev_bumper(pad))
		return;
	other = port_evdev_match(pad, &rejected_half);
	if (other)
		port_evdev_join_pair(pad, other);
}

void port_evdev_part(struct port_evdev_pad *pad)
{
	struct port_evdev_pad *other = pad->other_half;
	if (!other)
		return;
	pad->other_half = other->other_half = NULL;
	other->port = -1;
	port_evdev_join(other);
}
