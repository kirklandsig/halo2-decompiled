/* port/runtime/gamepad_nintendo.c: the Switch Pro Controller and the Joy-Con
   on Windows, by their own reports: what a pad has to be told before it plays,
   what its reports say and what its motors want. gamepad_reports.c finds it,
   reads it and gives it its port. Built only for Windows; on Linux the kernel
   does this work (gamepad_evdev.c).

   Start with port_switch_kind and port_joy_con_kind at the end of this
   file. They list the functions gamepad_reports.c calls for each pad.
   port_switch_begin builds the next command. port_switch_read handles
   incoming reports and passes replies to port_switch_answer.

   Start-up. A wired pad waits for a greeting. A wireless pad starts with
   a short report on each change. Full reports let us use the pad's stick
   calibration. The backend sends the following commands in order, skipping
   the cable commands if the pad is wireless or already reporting.

     on a cable   0x80 0x02   a greeting
                  0x80 0x03   the faster line inside the pad
                  0x80 0x02   the greeting again, over that line
                  0x80 0x04   to stay on the cable; it does not answer this
     on a cable   0x02        asks for the Pro pad's address or the side in the grip
     then         0x10        reads what the maker measured of the sticks,
                  0x10        and what the player did, in the console's menu
                  0x48 1      the motors may run
                  0x03 0x30   full reports, 60 and more a second

   The last five commands use report 0x01. A counter and eight motor bytes
   precede the command and its arguments. The reply is report 0x21.
   Skip an optional command after three unanswered attempts. Keep trying
   required commands (port_switch_needs). On a cable, go back to the greeting
   when three attempts at a later one get no answer (port_switch_is_lost).
   Send 0x80 0x04 only once each time its turn comes.

   The Joy-Con are a gamepad in two halves. Each half is a device of its own
   that sends the same reports with its own side filled in: the left one has
   the direction pad, minus, L, ZL and the left stick, the right one the rest.
   gamepad_reports_halves.c makes one gamepad of the two. A half's short
   reports are made for one that is held on its side and played alone, so they
   are not used. Its two small buttons, SL and SR (the fifth and sixth bit of
   its byte of keys), do nothing, since the console's pad has none like them.
   In the charging grip, on a cable, both halves have the grip's model number.

   The lamps. Nothing on Windows lights the pad's four lamps, and without a
   cable they blink on as if it had found nobody. So a pad that has a port is
   sent 0x30 and the lamps for it: one for the first port, two for the second,
   up to four, as a Linux PC's driver counts its pads.

   A full report (0x30 to 0x33, and the front of 0x21), by its bytes:

     3            Y, X, B, A from the lowest bit; R in the seventh, ZR in the eighth
     4            minus, plus, the right stick's press, the left one's
     5            the direction pad: down, up, right, left; L in the seventh, ZL in the eighth
     6 to 8       the left stick: 12 bits right, then 12 bits up
     9 to 11      the right stick, the same
     13 to 14     in 0x21: whether it did it (the highest bit), and the order

   A stick's number becomes the game's as the kernel of a Linux PC works it
   out from the same measure, to within one count of the Linux backend's. The
   game's four buttons go by their place by default: B below is the game's A,
   A on the right its B, Y its X, X above its Y.
   HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y.
   ZL and ZR are keys, so a trigger is all the way down or up.

   The motors are two that can play any pitch, one in each grip. As on Linux
   the left one gets the game's strong motor and the right one its weak one,
   each at 160 and 320 to the second and as strong as the game asks. A
   strength is one of 101 steps, for which the pad has two numbers. It stops
   by itself soon after the last report, so a speed that is held is sent 20
   times a second.

   At the program's end the sender tries to restore short reports on a pad
   without a cable if startup reached the request for full reports and the
   reader saw no full reports before that request. Other programs may know
   only short reports. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"
#include "gamepad_reports.h"

/* the start-up's steps */
enum
{
	PORT_SWITCH_GREET, PORT_SWITCH_LINE, PORT_SWITCH_GREET_AGAIN, PORT_SWITCH_STAY,
	PORT_SWITCH_WHICH, PORT_SWITCH_MAKERS, PORT_SWITCH_PLAYERS, PORT_SWITCH_MOTORS, PORT_SWITCH_FULL,
	PORT_SWITCH_OVER
};
#define PORT_SWITCH_CABLE 64      /* wired output report length in bytes, 49 for wireless */
#define PORT_SWITCH_ORDER 16      /* bytes needed for the longest start-up command */
#define PORT_SWITCH_LISTEN_MS 100 /* listen for reports before greeting a wired pad */
#define PORT_SWITCH_ANSWER_MS 300 /* wait for a reply before retrying */
#define PORT_SWITCH_STAY_MS 100   /* wait after 0x80 0x04, which has no reply */
#define PORT_SWITCH_GAP_MS 30     /* minimum gap between start-up reports */
#define PORT_SWITCH_TRIES 3       /* attempts before skipping a step or slowing down */
#define PORT_SWITCH_SILENT_MS 1000 /* retry interval for a required step after those attempts */

/* This table identifies the command for each startup step. For a cable
   command, the high byte is the outgoing report number 0x80. The command
   0x8004 has no reply. Replies to other cable commands start
   with 0x81. port_switch_read adds 0x8000 to the reply's command byte
   so it matches this table and stays distinct from ordinary commands. */
static const unsigned short port_switch_commands[PORT_SWITCH_OVER] = {
	[PORT_SWITCH_GREET] = 0x8002,
	[PORT_SWITCH_LINE] = 0x8003,
	[PORT_SWITCH_GREET_AGAIN] = 0x8002,
	[PORT_SWITCH_STAY] = 0x8004,
	[PORT_SWITCH_WHICH] = 0x02,
	[PORT_SWITCH_MAKERS] = 0x10,
	[PORT_SWITCH_PLAYERS] = 0x10,
	[PORT_SWITCH_MOTORS] = 0x48,
	[PORT_SWITCH_FULL] = 0x03,
};

/* where the pad keeps the sticks' measures, the maker's and then the player's, and how many bytes each has */
static const struct { unsigned short at; unsigned char size; } port_switch_measures[2] = {{0x603d, 18}, {0x8010, 22}};

/* ---- the start-up ---- */

static int port_switch_cable(const struct port_report_pad *pad)
{
	return pad->out_length >= PORT_SWITCH_CABLE;
}

static enum port_report_half port_joy_con_half(const struct port_report_pad *pad)
{
	const int sits = pad->model == PORT_HOST_JOY_CON_LEFT ? 1 : pad->model == PORT_HOST_JOY_CON_RIGHT ? 2 : pad->begun.sits;
	return sits == 1 ? PORT_REPORT_LEFT_HALF : sits == 2 ? PORT_REPORT_RIGHT_HALF : PORT_REPORT_WHOLE;
}

/* Return 1 if startup must wait for an answer to this step.
   The initial greeting and the charging grip's request to identify
   its half require answers. A Pro pad that does not tell its address
   plays without it. A Joy-Con also needs full reports to play. */
static int port_switch_needs(const struct port_report_pad *pad, int step)
{
	return step == PORT_SWITCH_GREET || (pad->kind->half && (step == PORT_SWITCH_WHICH || step == PORT_SWITCH_FULL));
}

/* Return the next startup step. Only the charging grip, which names the half
   in it, and a Pro pad on its cable, which tells its address, are asked who they are. */
static int port_switch_next(const struct port_report_pad *pad, int step)
{
	const int identify = pad->model == PORT_HOST_JOY_CON_GRIP || (!pad->kind->half && port_switch_cable(pad));
	return step == PORT_SWITCH_STAY && !identify ? PORT_SWITCH_MAKERS : step + 1;
}

/* Write the four bytes for one motor to TO. STRENGTH, from 0 to 255, is
   rounded up to one of the pad's 101 steps. The step is written as two
   numbers: doubled in byte 1, and halved in byte 3 with its lowest bit at
   the top of byte 2. The other bits are the same for every strength. */
static void port_switch_side(unsigned strength, unsigned char *to)
{
	/* Find the first step strong enough. Each step gives a fraction of
	   full strength. Strength doubles every 4, 16 or 32 steps by range. */
	double fraction = 0;
	int step = 0;
	while (step < 100 && fraction * 255 < strength)
	{
		step++;
		fraction = step < 16 ? 0.112 * exp2((step - 15) / 4.0) :
			step < 32 ? exp2(step / 16.0) / 17 : exp2(step / 32.0) / 8.7;
	}
	to[0] = 0x00;
	to[1] = (unsigned char)(0x01 + 2 * step);
	to[2] = (unsigned char)(0x40 | (step & 1) << 7);
	to[3] = (unsigned char)(0x40 + step / 2);
}

/* the front of a report that has the motors' bytes: its number, its count
   and two speeds */
static void port_switch_front(struct port_report_pad *pad, unsigned char number, unsigned speeds, unsigned char *report)
{
	report[0] = number;
	report[1] = pad->begun.turn++ & 15;
	port_switch_side(speeds >> 8 & 0xff, report + 2);
	port_switch_side(speeds & 0xff, report + 6);
}

/* Write the command and arguments for one startup step into a zeroed report. */
static void port_switch_step(struct port_report_pad *pad, int step, unsigned char *report)
{
	const unsigned short command = port_switch_commands[step];
	if (step < PORT_SWITCH_WHICH)
	{
		report[0] = (unsigned char)(command >> 8);
		report[1] = (unsigned char)command;
		return;
	}
	port_switch_front(pad, 0x01, 0, report);
	report[10] = (unsigned char)command;
	switch (step)
	{
	case PORT_SWITCH_MAKERS:
	case PORT_SWITCH_PLAYERS:
		report[11] = (unsigned char)port_switch_measures[step - PORT_SWITCH_MAKERS].at;
		report[12] = (unsigned char)(port_switch_measures[step - PORT_SWITCH_MAKERS].at >> 8);
		report[15] = port_switch_measures[step - PORT_SWITCH_MAKERS].size;
		break;
	case PORT_SWITCH_MOTORS:
		report[11] = 1;
		break;
	case PORT_SWITCH_FULL:
		report[11] = 0x30;
		break;
	}
}

/* Builds the lamp report for PORT and returns its length. Returns -1 when
   no lamp report is due, so motor reports can go ahead between retries. */
static long port_switch_lamps(struct port_report_pad *pad, int port, long long now, unsigned char *report)
{
	struct port_switch_pad *begun = &pad->begun;
	if (port < 0 || pad->out_length < PORT_SWITCH_ORDER || __atomic_load_n(&begun->lamps_shown, __ATOMIC_ACQUIRE) == port + 1)
		return -1;
	if (begun->lamps != port + 1)
	{
		__atomic_store_n(&begun->lamps, port + 1, __ATOMIC_RELEASE);
		begun->tries = 0;
	}
	else if (begun->tries >= PORT_SWITCH_TRIES || now - begun->sent_at < PORT_SWITCH_ANSWER_MS)
		return -1;
	begun->tries++;
	begun->sent_at = now;
	port_switch_front(pad, 0x01, pad->sent, report);
	report[10] = 0x30;
	report[11] = (unsigned char)((1 << (port + 1)) - 1);
	return (long)pad->out_length;
}

/* Tell the player that the pad does not answer a required start-up step
   (port_switch_needs), and what to do about it. */
static void port_switch_tell_silent(const struct port_report_pad *pad)
{
	const unsigned long maker = pad->model >> 16, model = pad->model & 0xffff;
	if (pad->model == PORT_HOST_JOY_CON_GRIP)
		fprintf(stderr, "port runtime: gamepads: a side of a charging grip (%04lx:%04lx) does not answer. If a half of a gamepad sits "
			"in it, take that out and put it in again.\n", maker, model);
	else
		fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) is plugged in and does not answer. %s\n", pad->kind->name, maker,
			model, port_switch_cable(pad) ? "Pull its cable out and put it in again." : "Switch it off and on again.");
}

/* Has a wired pad failed to answer a required command after the greeting? That half of the grip may have been
   removed or replaced by another pad that needs a greeting first. */
static int port_switch_is_lost(const struct port_report_pad *pad, int step, long long since)
{
	return step != PORT_SWITCH_GREET && port_switch_needs(pad, step) && port_switch_cable(pad) &&
		pad->begun.tries >= PORT_SWITCH_TRIES && since >= PORT_SWITCH_ANSWER_MS;
}

/* Builds the next startup or lamp report and returns its length in bytes.
   Returns 0 to wait or -1 to let the caller send a motor report.
   A reply completes a startup step. An optional step also ends after
   enough attempts. A required step keeps trying until the pad answers.
   On a cable, a required step after the greeting goes back to the
   greeting when that many attempts get no answer (port_switch_is_lost).
   Once startup ends, later calls handle the lamps. */
static long port_switch_begin(struct port_report_pad *pad, int port, long long now, unsigned char *report)
{
	struct port_switch_pad *begun = &pad->begun;
	const int step = begun->step, stays = step == PORT_SWITCH_STAY;
	long long since;
	int next = step;
	if (step == PORT_SWITCH_OVER)
		return port_switch_lamps(pad, port, now, report);
	if (!begun->sent_at)
		begun->sent_at = now;
	since = now - begun->sent_at;
	if (begun->tries && since < PORT_SWITCH_GAP_MS)
		return 0;
	if (pad->out_length < PORT_SWITCH_ORDER)
		next = PORT_SWITCH_OVER;
	else if (__atomic_load_n(&begun->answered, __ATOMIC_ACQUIRE) == step + 1)
		next = port_switch_next(pad, step);
	else if (step == PORT_SWITCH_GREET)
	{
		/* (without a cable, or started already, it needs no word for one) */
		if (!port_switch_cable(pad) || __atomic_load_n(&begun->speaks, __ATOMIC_ACQUIRE))
			next = port_switch_next(pad, PORT_SWITCH_STAY);
		else if (!begun->tries && since < PORT_SWITCH_LISTEN_MS)
			return 0;
	}
	else if (!port_switch_needs(pad, step) && begun->tries >= (stays ? 1 : PORT_SWITCH_TRIES) &&
		since >= (stays ? PORT_SWITCH_STAY_MS : PORT_SWITCH_ANSWER_MS))
		next = port_switch_next(pad, step);
	else if (port_switch_is_lost(pad, step, since))
	{
		next = PORT_SWITCH_GREET;
		__atomic_store_n(&begun->answered, 0, __ATOMIC_RELEASE);
	}
	if (next != step)
	{
		begun->tries = 0;
		__atomic_store_n(&begun->step, next, __ATOMIC_RELEASE);
		if (next == PORT_SWITCH_OVER)
			return -1;
	}
	else if (begun->tries && since < (begun->tries < PORT_SWITCH_TRIES ? PORT_SWITCH_ANSWER_MS : PORT_SWITCH_SILENT_MS))
		return 0;
	if (port_switch_needs(pad, next) && begun->tries == PORT_SWITCH_TRIES && !begun->told_silent)
	{
		begun->told_silent = 1;
		port_switch_tell_silent(pad);
	}
	begun->tries++;
	begun->sent_at = now;
	port_switch_step(pad, next, report);
	return (long)pad->out_length;
}

/* Records the pad's reply to the current startup command on the pad's
   reader thread. WHAT is the command number, with 0x8000 added for a
   cable command. MORE points to the SIZE bytes following the command
   number, or is NULL for a cable command. Ignore replies to other startup commands.

   Save the side in the grip or the requested stick calibration before
   marking the step complete. Ignore a short answer to either request.
   For calibration, check that the low two bytes of the address and
   the data length match the request. After startup, a reply to 0x30
   confirms the lamp setting. */
static void port_switch_answer(struct port_report_pad *pad, unsigned what, const unsigned char *more, unsigned long size)
{
	struct port_switch_pad *begun = &pad->begun;
	const int step = __atomic_load_n(&begun->step, __ATOMIC_ACQUIRE);
	int i;
	if (step >= PORT_SWITCH_OVER && what == 0x30)
		__atomic_store_n(&begun->lamps_shown, __atomic_load_n(&begun->lamps, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
	if (step >= PORT_SWITCH_OVER || port_switch_commands[step] != what)
		return;
	if (step == PORT_SWITCH_WHICH)
	{
		/* (two bytes with its program's version, and what it is) */
		if (size < 3)
			return;
		begun->sits = more[2];
		if (!pad->kind->half && size >= 10 && !pad->number)
			for (i = 4; i < 10; i++)
				pad->number = pad->number * 256 + more[i];
	}
	if (step == PORT_SWITCH_MAKERS || step == PORT_SWITCH_PLAYERS)
	{
		/* (the pad says again what was asked for: where and how much) */
		i = step - PORT_SWITCH_MAKERS;
		if (size < 5u + port_switch_measures[i].size || (more[0] | more[1] << 8) != port_switch_measures[i].at ||
			more[4] != port_switch_measures[i].size)
			return;
		memcpy(begun->measures[i], more + 5, port_switch_measures[i].size);
		begun->measured[i] = 1;
	}
	__atomic_store_n(&begun->answered, step + 1, __ATOMIC_RELEASE);
}

/* ---- the sticks ---- */

/* two numbers of 12 bits from three bytes */
static void port_switch_pair(const unsigned char *from, int pair[2])
{
	pair[0] = from[0] | (from[1] & 15) << 8;
	pair[1] = from[1] >> 4 | from[2] << 4;
}

/* Find each stick axis's minimum, center and maximum. Use the player's
   calibration if marked, otherwise the maker's. Use defaults for missing
   or invalid measurements.
   The maker stores 9 bytes per stick, three pairs of 12-bit values.
   The player record takes 11 bytes per stick. Its first two bytes must
   be 0xb2 and 0xa1, in that order, for the calibration to count.
   The left stick stores positive travel, center and negative travel.
   The right stores center, negative travel and positive travel. */
static void port_switch_measure(struct port_switch_pad *begun)
{
	static const int defaults[] = {500, 2000, 3500};
	int stick, axis;
	for (stick = 0; stick < 2; stick++)
	{
		const unsigned char *own = begun->measures[1] + 11 * stick; /* at the mark of two bytes */
		const unsigned char *from = begun->measured[1] && own[0] == 0xb2 && own[1] == 0xa1 ? own + 2 :
			begun->measured[0] ? begun->measures[0] + 9 * stick : NULL;
		int most[2], middle[2], least[2];
		if (from)
		{
			port_switch_pair(from + (stick ? 6 : 0), most);
			port_switch_pair(from + (stick ? 0 : 3), middle);
			port_switch_pair(from + (stick ? 3 : 6), least);
		}
		for (axis = 0; axis < 2; axis++)
		{
			int *ends = begun->ends[2 * stick + axis];
			if (from && least[axis] && most[axis] && middle[axis] > 0 && middle[axis] < 0xfff)
			{
				ends[0] = middle[axis] - least[axis];
				ends[1] = middle[axis];
				ends[2] = middle[axis] + most[axis];
			}
			else
				memcpy(ends, defaults, sizeof(defaults));
		}
	}
}

/* Scale each side of the calibrated center separately to -32767 through 32767. */
static short port_switch_stick(const int ends[3], int value)
{
	const int far = value > ends[1] ?
		(value - ends[1]) * 32767 / (ends[2] - ends[1]) :
		(value - ends[1]) * 32767 / (ends[1] - ends[0]);
	return (short)(far > 32767 ? 32767 : far < -32767 ? -32767 : far);
}

/* ---- a report ---- */

/* Decode the short report (0x3f) of a whole pad into STATE. Bytes 1 and 2
   hold the buttons, one bit each in the order of places[]. The two zeros
   there are ZL and ZR, which are read as triggers. Byte 3 holds the
   direction pad as a number. Bytes 4 to 11 hold the sticks from 0 to 65535,
   right and down positive. */
static int port_switch_read_short(const struct port_report_pad *pad, const unsigned char *report, struct port_report_state *state)
{
	static const unsigned short places[12] = {PORT_PLACE_SOUTH, PORT_PLACE_EAST, PORT_PLACE_WEST, PORT_PLACE_NORTH, PORT_PLACE_LEFT_BUMPER,
		PORT_PLACE_RIGHT_BUMPER, 0, 0, PORT_PLACE_BACK, PORT_PLACE_START, PORT_PLACE_LEFT_STICK, PORT_PLACE_RIGHT_STICK};
	const unsigned pressed = report[1] | report[2] << 8;
	unsigned down = 0;
	int i;
	for (i = 0; i < 12; i++)
		down |= pressed >> i & 1 ? places[i] : 0;
	port_report_places(pad, down, report[3] & 15, state);
	state->analog[PORT_ANALOG_LEFT_TRIGGER] = pressed & 0x40 ? 0xff : 0;
	state->analog[PORT_ANALOG_RIGHT_TRIGGER] = pressed & 0x80 ? 0xff : 0;
	for (i = 0; i < 4; i++)
	{
		const int value = (report[4 + 2 * i] | report[5 + 2 * i] << 8) - 32768;
		state->stick[i] = (short)(i & 1 ? -1 - value : value);
	}
	return PORT_REPORT_READ;
}

/* Updates startup from a full report or a command reply. Pass successful
   replies in report 0x21 to port_switch_answer. A full report shows that
   the pad is sending controls on its own. If it arrives before we ask
   for full reports, remember that for shutdown. If it arrives while we
   are asking, count it as the answer. */
static void port_switch_hear(struct port_report_pad *pad, const unsigned char *report, unsigned long got)
{
	struct port_switch_pad *begun = &pad->begun;
	int step;
	if (report[0] == 0x21)
	{
		if (got >= 15 && (report[13] & 0x80))
			port_switch_answer(pad, report[14], report + 15, got - 15);
		return;
	}
	step = __atomic_load_n(&begun->step, __ATOMIC_ACQUIRE);
	if (step < PORT_SWITCH_FULL)
		begun->full = 1; /* already reporting in full before we ask */
	else if (step == PORT_SWITCH_FULL)
		__atomic_store_n(&begun->answered, step + 1, __ATOMIC_RELEASE); /* an answer as good as the other */
	__atomic_store_n(&begun->speaks, 1, __ATOMIC_RELEASE);
}

/* the full report as the game's state, for a whole pad or for one half */
static void port_switch_read_full(struct port_report_pad *pad, const unsigned char *report, enum port_report_half half,
	struct port_report_state *state)
{
	/* the direction pad's four keys (down, up, right, left) as a number: two
	   that face each other are none */
	static const unsigned char ways[16] = {8, 4, 0, 8, 2, 3, 1, 2, 6, 5, 7, 6, 8, 4, 0, 8};
	struct port_switch_pad *begun = &pad->begun;
	int i, pair[2];
	const unsigned down = (report[3] & 0x04 ? PORT_PLACE_SOUTH : 0) | (report[3] & 0x08 ? PORT_PLACE_EAST : 0) |
		(report[3] & 0x01 ? PORT_PLACE_WEST : 0) | (report[3] & 0x02 ? PORT_PLACE_NORTH : 0) |
		(report[5] & 0x40 ? PORT_PLACE_LEFT_BUMPER : 0) | (report[3] & 0x40 ? PORT_PLACE_RIGHT_BUMPER : 0) |
		(report[4] & 0x01 ? PORT_PLACE_BACK : 0) | (report[4] & 0x02 ? PORT_PLACE_START : 0) |
		(report[4] & 0x08 ? PORT_PLACE_LEFT_STICK : 0) | (report[4] & 0x04 ? PORT_PLACE_RIGHT_STICK : 0);
	port_report_places(pad, down, ways[report[5] & 15], state);
	state->analog[PORT_ANALOG_LEFT_TRIGGER] = report[5] & 0x80 ? 0xff : 0;
	state->analog[PORT_ANALOG_RIGHT_TRIGGER] = report[3] & 0x80 ? 0xff : 0;
	if (!begun->ends[0][1])
		port_switch_measure(begun);
	for (i = 0; i < 2; i++)
	{
		if (half == (i ? PORT_REPORT_LEFT_HALF : PORT_REPORT_RIGHT_HALF))
			continue; /* the other half's stick */
		port_switch_pair(report + 6 + 3 * i, pair);
		state->stick[2 * i] = port_switch_stick(begun->ends[2 * i], pair[0]);
		state->stick[2 * i + 1] = port_switch_stick(begun->ends[2 * i + 1], pair[1]);
	}
}

static int port_switch_read(struct port_report_pad *pad, const unsigned char *report, unsigned long got, struct port_report_state *state)
{
	const enum port_report_half half = pad->kind->half ? pad->kind->half(pad) : PORT_REPORT_WHOLE;
	if (report[0] == 0x81 && got >= 2)
	{
		port_switch_answer(pad, 0x8000u | report[1], NULL, 0);
		return PORT_REPORT_NOTHING;
	}
	if (report[0] == 0x3f && got >= 12)
	{
		__atomic_store_n(&pad->begun.speaks, 1, __ATOMIC_RELEASE);
		/* (on a cable a pad plays only once it was asked for its address, or it would be a second player) */
		if (port_switch_cable(pad) && __atomic_load_n(&pad->begun.step, __ATOMIC_ACQUIRE) <= PORT_SWITCH_WHICH &&
			!__atomic_load_n(&pad->refused, __ATOMIC_RELAXED))
			return PORT_REPORT_NOTHING;
		return pad->kind->half ? PORT_REPORT_NOTHING : port_switch_read_short(pad, report, state);
	}
	if ((report[0] != 0x21 && (report[0] < 0x30 || report[0] > 0x33)) || got < 13)
		return PORT_REPORT_UNREADABLE;
	port_switch_hear(pad, report, got);

	/* Process startup replies above, but wait until startup ends to use
	   the controls in full reports. Stick calibration may still be
	   incomplete. If writes are disabled, use whatever calibration is available. */
	if (__atomic_load_n(&pad->begun.step, __ATOMIC_ACQUIRE) < PORT_SWITCH_OVER &&
		__atomic_load_n(&pad->refused, __ATOMIC_RELAXED) < PORT_REPORT_REFUSED_MOST)
		return PORT_REPORT_NOTHING;
	if (pad->kind->half && half == PORT_REPORT_WHOLE)
		return PORT_REPORT_NOTHING; /* what sits in the grip is not known */
	port_switch_read_full(pad, report, half, state);
	return PORT_REPORT_READ;
}

/* ---- what it is sent later ---- */

/* Forget the pad's start-up where it has to go through it again.
   On a cable that is when the pad has fallen silent, since another half may
   sit in the grip by now. Without a cable it is only when the pad comes back
   with short reports. The count of its reports goes on, since it may be the
   same pad. */
static void port_switch_restart(struct port_report_pad *pad)
{
	const unsigned char turn = pad->begun.turn;
	if (port_switch_cable(pad) ? !pad->silent : pad->heard != 0)
		return;
	memset(&pad->begun, 0, sizeof(pad->begun));
	pad->begun.turn = turn;
	pad->heard = 0;
}

static unsigned long port_switch_motors(struct port_report_pad *pad, unsigned speeds, unsigned char *report)
{
	if (pad->out_length < 10)
		return 0;
	port_switch_front(pad, 0x10, speeds, report);
	return pad->out_length;
}

static unsigned long port_switch_leave(struct port_report_pad *pad, unsigned char *report)
{
	if (port_switch_cable(pad) || pad->begun.full || pad->begun.step < PORT_SWITCH_FULL || pad->out_length < PORT_SWITCH_ORDER)
		return 0;
	port_switch_front(pad, 0x01, 0, report);
	report[10] = (unsigned char)port_switch_commands[PORT_SWITCH_FULL];
	report[11] = 0x3f;
	return pad->out_length;
}

#define PORT_SWITCH_COMMON \
	.read = port_switch_read, \
	.motors = port_switch_motors, \
	.cable = port_switch_cable, \
	.held_ms = 50, \
	.stops = 5, \
	.begin = port_switch_begin, \
	.leave = port_switch_leave, \
	.steady = {0x30, 0x31}, \
	.short_report = 0x3f, \
	.restart = port_switch_restart

const struct port_report_kind port_switch_kind = {
	.name = "Switch Pro Controller",
	PORT_SWITCH_COMMON,
};

const struct port_report_kind port_joy_con_kind = {
	.name = "Joy-Con",
	PORT_SWITCH_COMMON,
	.half = port_joy_con_half,
};

#endif
