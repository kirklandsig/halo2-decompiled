/* port/runtime/gamepad_reports.h: what the readers of a gamepad's own
   reports on Windows share. gamepad_reports.c finds such pads, reads and
   sends their reports and puts them into the game's ports; each kind of pad
   has a file that knows its forms: gamepad_playstation.c and
   gamepad_nintendo.c. */

#ifndef PORT_GAMEPAD_REPORTS_H
#define PORT_GAMEPAD_REPORTS_H

#include "runtime.h"
#include "host_windows.h"

#define PORT_REPORT_MOST 2048 /* no report of these pads is longer */

/* a pad's state in the game's terms */
struct port_report_state
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short stick[4]; /* left x and y, right x and y; right and up positive */
};

/* what a report was, beside one that gave a state */
#define PORT_REPORT_UNREADABLE 0
#define PORT_REPORT_READ 1
#define PORT_REPORT_NOTHING 2 /* known, and nothing in it for the game */
#define PORT_REPORT_NOBODY 3  /* a wireless adapter's, with no pad at its other end */

/* a gamepad, or one of the two halves that Nintendo's Joy-Con are */
enum port_report_half
{
	PORT_REPORT_WHOLE,
	PORT_REPORT_LEFT_HALF,
	PORT_REPORT_RIGHT_HALF
};

/* the part of a pad's record that Nintendo's have (gamepad_nintendo.c).
   The sending side goes through the start-up's steps; the pad's thread says
   what the pad has answered, and has the measures to itself */
struct port_switch_pad
{
	int step, tries;   /* the step, and how often it was sent */
	long long sent_at;
	int answered;      /* 1 more than the last step that was answered */
	int speaks;        /* the pad reports by itself */
	int full;          /* and did so in full before it was asked to */
	int sits;          /* what sits in this side of the charging grip: 1 a left half, 2 a right one */
	int lamps, lamps_shown; /* the port its lamps were set for, from 1 on, and the one it has answered for */
	unsigned char turn; /* its reports are numbered */
	unsigned char measures[2][22], measured[2]; /* what it told of its sticks: the maker's and the player's */
	int ends[4][3];    /* and from that each axis's least, middle and most */
};

struct port_report_pad;

/* a kind of pad: what its file knows */
struct port_report_kind
{
	const char *name; /* in the lines of the log, "a NAME" */
	/* a report of GOT bytes: one of the four above, with STATE filled for the
	   second. On the pad's own thread */
	int (*read)(struct port_report_pad *pad, const unsigned char *report, unsigned long got, struct port_report_state *state);
	/* the report for two motor speeds, 0 to 255 each, the strong motor's in
	   the second byte of SPEEDS: its bytes, or 0 for a pad that takes none of
	   that length. REPORT has room for the longest and is empty */
	unsigned long (*motors)(struct port_report_pad *pad, unsigned speeds, unsigned char *report);
	int held_ms; /* speeds that are held are sent again so often, */
	int stops;   /* and a stop as often, so many times in all where that is more than once */
	/* NULL, or a pad that has to be spoken to before it plays, and once it
	   does: its next report, 0 while there is none to send, and -1 when its
	   motors may be sent theirs. PORT: the game's, or -1. REPORT as above */
	long (*begin)(struct port_report_pad *pad, int port, long long now, unsigned char *report);
	/* NULL, or the report that leaves the pad to other programs as it was found, or 0 */
	unsigned long (*leave)(struct port_report_pad *pad, unsigned char *report);
	/* NULL, or which half of a gamepad this one is. Asked once a report of it was read */
	enum port_report_half (*half)(const struct port_report_pad *pad);
	/* Reports sent many times a second, and the short form a pad can
	   return to after losing power. */
	unsigned char steady[2];
	unsigned char short_report; /* comes on a change, as after a power cycle */
	/* Called on falling silent and on waking, with the sender and reader locked. */
	void (*restart)(struct port_report_pad *pad);
};

struct port_report_pad
{
	const struct port_report_kind *kind;
	int open;      /* a thread reads it */
	int port;      /* the game's port, or -1 */
	int last_port; /* the port it had last, or -1 */
	int swap_xy;
	int told_out;  /* it was said why it does not play */
	long long gone; /* when it left its port */
	/* its own thread's, but for the first, which the search sets anew:
	   it is known to be none of the library's gamepads */
	int apart;
	int shared;        /* presses in a row that one of them shared */
	int pushed;        /* those of them with a stick pushed */
	int least, most;   /* the distances of these, in milliseconds */
	int distance;      /* and that of the press that is looked at, */
	int push;          /* and whether that has a stick pushed */
	int like;          /* the one that did, or -1 */
	int like_before;   /* the one that shared the press before */
	unsigned presses;  /* all presses so far, */
	unsigned ahead;    /* and the difference to that one's at the first shared one */
	long long pressed; /* when the press began that is looked at, or 0 */
	unsigned down;     /* the buttons of the last report */
	unsigned long model;
	void *file, *told;
	unsigned long length;     /* the longest input report's, with its number */
	/* The turn lock covers a report and the check for silence. */
	unsigned heard;          /* last steady report in milliseconds, 0 for short reports */
	int silent;              /* waiting for a report or a restart */
	struct port_report_state last;
	/* a half's: which one it is, once a report of it was read, its other half,
	   and its own share of the state (gamepad_reports.c, "a gamepad in two halves") */
	enum port_report_half half;
	struct port_report_pad *other_half;
	struct port_report_pad *last_half; /* kept like last_port while the path stays the same */
	struct port_report_state share;
	/* the sending side: the sending lock's, but for the length */
	unsigned long out_length; /* the longest output report's */
	void *out;                /* the pad opened for writing, or NULL */
	unsigned sent;            /* the speeds last sent */
	long long sent_at;
	int stops;                /* a stop is to be sent so many times more */
	int ended;                /* it has had its last report: the program ends, or the pad is gone */
	long long looked_at;      /* last check for silence */
	int waits;                /* the pad has not taken the last report yet, */
	int waits_motors;         /* one for its motors, */
	unsigned sent_before;     /* and before it the speeds were these */
	long long waits_since;
	volatile unsigned long progress[5]; /* the system's record of that report: what became of it, first */
	unsigned char report[PORT_REPORT_MOST]; /* the report, which has to stay until then */
	int refused;              /* so many reports in a row, or that many at once where it does not open */
	unsigned char turn;       /* a PlayStation 5 pad without a cable wants its reports numbered */
	struct port_switch_pad begun; /* the start-up of one of Nintendo's */
	char name[PORT_HOST_PAD_NAME]; /* kept when it goes: the same path again is the same pad in the same socket */
};

#define PORT_REPORT_REFUSED_MOST 3 /* so many motor reports refused in a row: none any more */

extern const struct port_report_kind port_playstation_kind;
extern const struct port_report_kind port_switch_kind;
extern const struct port_report_kind port_joy_con_kind;

/* one of the buttons that are down or up, by where it is on the pad: bits of
   a mask that a kind's file fills, turned into the state here */
#define PORT_PLACE_SOUTH 0x0001 /* A on the console's pad */
#define PORT_PLACE_EAST 0x0002  /* B */
#define PORT_PLACE_WEST 0x0004  /* X */
#define PORT_PLACE_NORTH 0x0008 /* Y */
#define PORT_PLACE_LEFT_BUMPER 0x0010
#define PORT_PLACE_RIGHT_BUMPER 0x0020
#define PORT_PLACE_BACK 0x0040
#define PORT_PLACE_START 0x0080
#define PORT_PLACE_LEFT_STICK 0x0100
#define PORT_PLACE_RIGHT_STICK 0x0200
/* the state of these buttons and of a direction pad as a number, 0 up and
   then clockwise to 7, more for none; the rest of STATE is empty after it */
void port_report_places(const struct port_report_pad *pad, unsigned places, unsigned direction, struct port_report_state *state);

/* a value or the pressed buttons of the pad's report by the uses the pad
   itself gives them (the system's library for such devices): 1 when the
   report has it. LENGTH is the longest report's, pad->length */
int port_report_value(const struct port_report_pad *pad, const void *report, unsigned short use, unsigned long *value);
int port_report_buttons(const struct port_report_pad *pad, const void *report, unsigned short *pressed, unsigned long *count);

#endif
