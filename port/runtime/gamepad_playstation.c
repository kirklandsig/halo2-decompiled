/* port/runtime/gamepad_playstation.c: PlayStation 4 and PlayStation 5
   gamepads on Windows, by their own reports: what those say and what the
   motors want. gamepad_reports.c finds the pads, reads them and gives them
   their ports. Built only for Windows; on Linux the kernel's drivers turn
   these pads into event devices (gamepad_evdev.c).

   The system's library for such devices (hid.dll) finds a value in a report
   by the use the pad itself gives it, so nothing there depends on where a
   value lies. What these pads say, by the general uses (page 1) and by the
   buttons' numbers (page 9):

     0x30, 0x31   left stick, right and down positive, 0 to 255
     0x32, 0x35   right stick, the same
     0x33, 0x34   left and right trigger, 0 to 255
     0x39         the direction pad: 0 up, then clockwise to 7; more: none
     1 to 4       square, cross, circle, triangle
     5, 6         the bumpers, left and right
     7, 8         the triggers' ends (their values say more)
     9, 10        the small buttons beside the pad's middle, left and right
     11, 12       the stick presses
     13 and up    the maker's button, the touch pad, the microphone: the
                  console's gamepad has none of them

   The game's side is that of the Linux backend for the same pads: the four
   by their place (cross A, circle B, square X, triangle Y), the bumpers
   white and black, the small buttons back and start, and each of a stick's
   256 steps the number the kernel's way gives.
   HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y here too.

   The maker's own form. A pad without a cable begins with short reports
   that it describes, and goes over to longer ones, which it does not
   describe, once a program sends it a report for its motors or its light:
   Steam does so, and so does the game with its first rumble. The pad stays
   that way until it is switched off. The longer ones have their number
   first (0x11 for a PlayStation 4 pad, 0x31 for a PlayStation 5 pad), one
   or two bytes on the way they came, and then the same values in the order
   they have on a cable (port_pspad_read_own).

   The wireless adapter for a PlayStation 4 pad is a pad on a cable to
   Windows, and reports on while no pad is switched on. A bit of its reports
   says so.

   The motors. They have no general use, so they take a report of the
   maker's own form too: its number, a mark that only the motors are meant,
   the weak motor (on the right) and the strong one, 0 to 255 each. The
   lights, the sound and the rest of the pad stay as they are. Without a
   cable the report is longer and ends in a checksum, without which the pad
   does nothing. A pad gets none before the game first asks for a rumble.
   Speeds that are held are sent again every two seconds, since some pads
   stop by themselves.

   The forms are the ones open drivers for these pads use. No real pad was
   tried on Windows. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"
#include "gamepad_reports.h"

#define PORT_PSPAD_CABLE 64         /* the length of a report on a cable; without one it is longer */
#define PORT_PSPAD_WIRELESS 78      /* the maker's longer report, its checksum in the last four bytes */
#define PORT_PSPAD_ADAPTER 0x054c0ba0ul

static int port_pspad_is_five(const struct port_report_pad *pad)
{
	return pad->model == 0x054c0ce6ul || pad->model == 0x054c0df2ul;
}

/* ---- a report in the game's terms ---- */

static short port_pspad_stick(unsigned long value, int turned)
{
	const int scaled = (int)(value & 0xff) * 257 - 32768;
	return (short)(turned ? -1 - scaled : scaled);
}

/* a report in the maker's own form: the seven values, as they are read by
   their uses, and the buttons, the first in the lowest bit; 0 when it is
   none, or GOT bytes are not all of it */
static int port_pspad_read_own(const struct port_report_pad *pad, const unsigned char *report, unsigned long got, unsigned long values[7],
	unsigned long *buttons)
{
	const int five = port_pspad_is_five(pad);
	const unsigned char *at = report + (five ? 2 : 3);
	const unsigned char *keys = at + (five ? 7 : 4);
	int i;
	if (report[0] != (five ? 0x31 : 0x11) || got < 13)
		return 0;
	for (i = 0; i < 4; i++)
		values[i] = at[i];
	values[4] = at[five ? 4 : 7];
	values[5] = at[five ? 5 : 8];
	values[6] = keys[0] & 15;
	*buttons = (unsigned long)keys[0] >> 4 | (unsigned long)keys[1] << 4 | (unsigned long)(keys[2] & 3) << 12;
	return 1;
}

static int port_pspad_read(struct port_report_pad *pad, const unsigned char *report, unsigned long got, struct port_report_state *state)
{
	static const unsigned short uses[7] = {0x30, 0x31, 0x32, 0x35, 0x33, 0x34, 0x39};
	static const unsigned short places[12] = {PORT_PLACE_WEST, PORT_PLACE_SOUTH, PORT_PLACE_EAST, PORT_PLACE_NORTH, PORT_PLACE_LEFT_BUMPER,
		PORT_PLACE_RIGHT_BUMPER, 0, 0, PORT_PLACE_BACK, PORT_PLACE_START, PORT_PLACE_LEFT_STICK, PORT_PLACE_RIGHT_STICK};
	unsigned long values[7], count, own, i;
	unsigned short pressed[32];
	unsigned down = 0;
	/* A sound-only report has no controls in either form. */
	if (!port_pspad_is_five(pad) && report[0] == 0x11 && got >= 2 && !(report[1] & 0x80))
		return PORT_REPORT_NOTHING;
	if (port_pspad_read_own(pad, report, got, values, &own))
	{
		for (i = 0; i < 12; i++)
			down |= own >> i & 1 ? places[i] : 0;
	}
	else
	{
		if (pad->model == PORT_PSPAD_ADAPTER && report[0] == 1 && got >= 32 && report[31] & 4)
			return PORT_REPORT_NOBODY;
		for (i = 0; i < 7; i++)
			if (!port_report_value(pad, report, uses[i], &values[i]))
				return PORT_REPORT_UNREADABLE;
		count = sizeof(pressed) / sizeof(pressed[0]);
		if (!port_report_buttons(pad, report, pressed, &count))
			return PORT_REPORT_UNREADABLE;
		for (i = 0; i < count && i < sizeof(pressed) / sizeof(pressed[0]); i++)
			down |= pressed[i] >= 1 && pressed[i] <= 12 ? places[pressed[i] - 1] : 0;
	}
	port_report_places(pad, down, (unsigned)values[6], state);
	for (i = 0; i < 4; i++)
		state->stick[i] = port_pspad_stick(values[i], (int)(i & 1));
	state->analog[PORT_ANALOG_LEFT_TRIGGER] = (unsigned char)values[4];
	state->analog[PORT_ANALOG_RIGHT_TRIGGER] = (unsigned char)values[5];
	return PORT_REPORT_READ;
}

/* ---- the motors ---- */

/* the checksum a report without a cable ends in: that of a byte 0xa2 and the
   report before it */
static unsigned long port_pspad_sum(const unsigned char *report, int length)
{
	unsigned long sum = 0xfffffffful;
	int i, bit;
	for (i = -1; i < length; i++)
	{
		sum ^= i < 0 ? 0xa2 : report[i];
		for (bit = 0; bit < 8; bit++)
			sum = sum >> 1 ^ (sum & 1 ? 0xedb88320ul : 0);
	}
	return ~sum & 0xfffffffful;
}

static unsigned long port_pspad_motors(struct port_report_pad *pad, unsigned speeds, unsigned char *report)
{
	const int five = port_pspad_is_five(pad), wireless = pad->length > PORT_PSPAD_CABLE;
	const unsigned long least = wireless ? PORT_PSPAD_WIRELESS : 32;
	const unsigned long length = pad->out_length;
	unsigned long sum;
	unsigned char *at;
	int i;
	if (length < least)
		return 0;
	if (five)
	{
		report[0] = wireless ? 0x31 : 0x02;
		if (wireless)
		{
			report[1] = (unsigned char)(pad->turn++ << 4);
			report[2] = 0x10;
		}
		at = report + (wireless ? 3 : 1);
		at[0] = 3; /* the motors as such, and not as part of the sound */
		at += 2;
	}
	else
	{
		report[0] = wireless ? 0x11 : 0x05;
		if (wireless)
			report[1] = 0xc4; /* a checksum follows; the pad reports every 4 ms */
		at = report + (wireless ? 3 : 1);
		at[0] = 1;
		at += 3;
	}
	at[0] = (unsigned char)speeds;
	at[1] = (unsigned char)(speeds >> 8);
	if (wireless)
	{
		sum = port_pspad_sum(report, PORT_PSPAD_WIRELESS - 4);
		for (i = 0; i < 4; i++)
			report[PORT_PSPAD_WIRELESS - 4 + i] = (unsigned char)(sum >> 8 * i);
	}
	return length;
}

const struct port_report_kind port_playstation_kind = {
	.name = "PlayStation gamepad",
	.read = port_pspad_read,
	.motors = port_pspad_motors,
	.held_ms = 2000,
	.stops = 0,
	.steady = {0x31, 0x11},
	.short_report = 0x01,
};

#endif
