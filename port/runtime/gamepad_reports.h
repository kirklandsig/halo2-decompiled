/* port/runtime/gamepad_reports.h defines what the Windows gamepad report
   readers share. Start with port_report_kind for the operations each kind
   of pad supplies. Each port_report_pad reads one path of a port_report_player.
   The lock declarations below the pad table give the locking order.

   gamepad_reports.c finds pads, reads their reports and assigns ports.
   gamepad_reports_send.c sends commands, gamepad_reports_halves.c pairs
   Joy-Con and gamepad_reports_twice.c checks for duplicate pads.
   gamepad_playstation.c and gamepad_nintendo.c handle the report formats
   for each kind of pad. */

#ifndef PORT_GAMEPAD_REPORTS_H
#define PORT_GAMEPAD_REPORTS_H

#include "runtime.h"
#include "host_windows.h"

#define PORT_REPORT_MOST 2048 /* largest report the reader or sender accepts, in bytes */

/* a pad's state in the game's terms */
struct port_report_state
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short stick[4]; /* left x and y, right x and y; right and up positive */
};

/* Results of port_report_kind.read. Only PORT_REPORT_READ supplies a state. */
#define PORT_REPORT_UNREADABLE 0
#define PORT_REPORT_READ 1
#define PORT_REPORT_NOTHING 2 /* known, and nothing in it for the game */
#define PORT_REPORT_NOBODY 3  /* a wireless adapter's, with no pad at its other end */

/* a gamepad, or one of the two halves that Nintendo's Joy-Con are */
enum port_report_half
{
	PORT_REPORT_WHOLE, /* also a charging grip whose half is still unknown */
	PORT_REPORT_LEFT_HALF,
	PORT_REPORT_RIGHT_HALF
};

/* the part of a pad's record that Nintendo's have (gamepad_nintendo.c).
   The sending side goes through the start-up's steps; the pad's thread says
   what the pad has answered, and has the measures to itself */
struct port_switch_pad
{
	int step, tries;   /* the step, and how often it or the lamp report was tried */
	long long sent_at;
	int answered;      /* 1 more than the last step that was answered */
	int told_silent;   /* the log has warned that the pad does not answer */
	int speaks;        /* the pad reports by itself */
	int full;          /* and did so in full before it was asked to */
	int sits;          /* what sits in this side of the charging grip: 1 a left half, 2 a right one */
	int lamps, lamps_shown; /* requested player number, from 1, and its value at the last lamp reply */
	unsigned char turn; /* its reports are numbered */
	unsigned char measures[2][22], measured[2]; /* what it told of its sticks: the maker's and the player's */
	int ends[4][3];    /* and from that each axis's least, middle and most */
};

struct port_report_pad;

/* a kind of pad: what its file knows */
struct port_report_kind
{
	const char *name; /* in the lines of the log, "a NAME" */
	/* Decode GOT bytes on the pad's reader thread. Return a PORT_REPORT_*
	   result and fill STATE on PORT_REPORT_READ. */
	int (*read)(struct port_report_pad *pad, const unsigned char *report, unsigned long got,
		struct port_report_state *state);
	/* Build a motor report in the zeroed buffer REPORT. SPEEDS holds the
	   weak motor in bits 0 to 7 and the strong motor in bits 8 to 15.
	   Return the report length in bytes or 0 if it will not fit. */
	unsigned long (*motors)(struct port_report_pad *pad, unsigned speeds, unsigned char *report);
	/* Return 1 if this path is the pad's cable, 0 if it is Bluetooth. */
	int (*cable)(const struct port_report_pad *pad);
	/* Optional. Ask a pad on its cable for its Bluetooth address. Return 0
	   if it does not tell. A pad may tell later instead, in an answer. */
	uint64_t (*address)(const struct port_report_pad *pad);
	int held_ms; /* minimum interval in milliseconds between repeats of a held speed */
	int stops;   /* number of stop reports to send during play, with 0 meaning send once */
	/* Optional. Build the next start-up or lamp report in the zeroed buffer.
	   PORT is the game's current player number (0 to 3), or -1 without a port.
	   NOW is the steady clock in milliseconds. Return the length in bytes,
	   0 to wait, or -1 to let the caller send motor reports. */
	long (*begin)(struct port_report_pad *pad, int port, long long now, unsigned char *report);
	/* Build a report in the zeroed buffer REPORT to restore the pad's
	   report format if needed. Return its length in bytes or 0 if
	   there is nothing to send. The callback itself may be NULL. */
	unsigned long (*leave)(struct port_report_pad *pad, unsigned char *report);
	/* NULL for a whole pad. For a Joy-Con, identify the side from the
	   model or the grip's reply. Return PORT_REPORT_WHOLE until known. */
	enum port_report_half (*half)(const struct port_report_pad *pad);
	/* Reports sent many times a second, and the short form a pad can
	   return to after losing power. */
	unsigned char steady[2];
	unsigned char short_report; /* comes on a change, as after a power cycle */
	/* Called on falling silent and on waking, with the sender and reader locked. */
	void (*restart)(struct port_report_pad *pad);
};

/* Windows uses five words for an OVERLAPPED record on 32-bit systems.
   The sender polls status until the asynchronous write finishes. */
struct port_report_overlapped
{
	volatile unsigned long status;
	unsigned long transferred, offset_low, offset_high;
	void *event;
};

/* All paths of one pad share this record. The turn lock protects it.
   Changes visible to the search also take the table lock. */
struct port_report_player
{
	unsigned long model;
	uint64_t number; /* Bluetooth address, or 0 for a pad known only by its path */
	struct port_report_pad *link[2]; /* the open paths that have reported, Bluetooth and cable */
	struct port_report_pad *active;  /* which one plays, or NULL */
	int port; /* the player's current or last port, including one held by the copy */
	int copy; /* the Xbox copy took over */
	int apart; /* the pad made a press the library's pads did not share */
	long long gone; /* when the last link left the port */
	struct port_report_state last; /* last state given to the game */
};

struct port_report_pad
{
	const struct port_report_kind *kind;
	int open;      /* a thread reads it, */
	long long opened; /* since then, */
	unsigned arrival; /* its place in the order in which the paths were found */
	uint64_t number; /* what this path reports at startup (port_report_number) */
	struct port_report_player *player;
	long long reported; /* when its last state came */
	int spoke;     /* and has had a state from it, or heard that no pad is there */
	int in_line;   /* waiting for an earlier entry or for halves to report */
	int swap_xy;
	int told_out;  /* it was said why it does not play */
	/* Each reader compares its own presses with the library's pads. */
	int shared;        /* consecutive presses matching the same library pad */
	int pushed;        /* matching presses with a stick pushed */
	int least, most;   /* smallest and largest delays in this run of matches */
	int distance;      /* library press time minus this pad's press time, in ms */
	int push;          /* a stick was pushed at the last check for a match */
	int like;          /* number of the matching library pad, or -1 */
	int like_before;   /* library pad that matched the first press of the run */
	unsigned presses;  /* press count for this place in the table */
	unsigned ahead;    /* library count minus this pad's count at the first match */
	long long pressed; /* start time of the press under comparison, or 0 */
	struct port_report_state press; /* the state at that press */
	struct port_report_state compared; /* the last state that port_report_compare was given */
	int by_press;      /* that press is what brings the pad into a port */
	unsigned down;     /* buttons in the last state compared, cleared on leaving */
	unsigned long model;
	void *file;
	void *preparsed_data; /* Windows' description of the controls in this pad's reports */
	unsigned long length;     /* the longest input report's, with its number */
	/* The turn lock covers a report and the check for silence. */
	unsigned heard;          /* start of the silence timer in milliseconds, 0 for short reports */
	int silent;              /* waiting for a report or a restart */
	/* a half's: which one it is, once its first state was read, its other half,
	   and its own share of the state (gamepad_reports_halves.c) */
	enum port_report_half half;
	struct port_report_pad *other_half;
	struct port_report_pad *last_half; /* kept until either path changes hands or either half pairs anew */
	int told_alone;                    /* the player was told that it waits for the other one */
	struct port_report_state share;
	/* the sending side: the sending lock's, but for the length */
	unsigned long out_length; /* the longest output report's */
	void *out;                /* the pad opened for writing, or NULL */
	unsigned sent;            /* the speeds last sent */
	long long sent_at;
	int stops;                /* a stop is to be sent so many times more */
	int ended;                /* normal sending has ended for this pad */
	long long looked_at;      /* last check for silence */
	int waits;                /* the pad has not taken the last report yet, */
	int waits_motors;         /* one for its motors, */
	unsigned sent_before;     /* and before it the speeds were these */
	long long waits_since;
	struct port_report_overlapped pending_write;
	unsigned char report[PORT_REPORT_MOST]; /* the report, which has to stay until then */
	int refused;              /* consecutive motor report failures, or the limit if the pad does not open */
	int stop_tries;           /* attempts to stop the last running speeds */
	unsigned char turn;       /* a PlayStation 5 pad without a cable wants its reports numbered */
	struct port_switch_pad begun; /* the start-up of one of Nintendo's */
	char name[PORT_HOST_PAD_NAME]; /* path kept for a returning pad's port and partner */
};

#define PORT_REPORT_REFUSED_MOST 3 /* failures before resting, with a fresh allowance to stop running motors */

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
/* Clear STATE, then fill the buttons from PLACES and the direction pad
   from DIRECTION (0 up, clockwise to 7, anything higher for neutral).
   Fill sticks and triggers after this call. */
void port_report_places(const struct port_report_pad *pad, unsigned places, unsigned direction,
	struct port_report_state *state);

/* Ask hid.dll for one usage value or the list of pressed button numbers.
   Both calls pass pad->length bytes and return 1 on success.
   *COUNT gives the capacity of PRESSED on entry and the number filled on success. */
int port_report_value(const struct port_report_pad *pad, const void *report, unsigned short use, unsigned long *value);
int port_report_buttons(const struct port_report_pad *pad, const void *report, unsigned short *pressed,
	unsigned long *count);

/* ---- what the files of gamepad_reports*.c share ---- */

#define PORT_REPORT_PADS 8 /* four that play, each in two halves */
extern struct port_report_pad port_report_pads[PORT_REPORT_PADS]; /* (one with no name yet was never used) */
extern int port_report_beside; /* a library pad had a port at the last update */

/* The locks, in the order in which they are taken: */
/* One sender at a time. Emergency shutdown can send without the lock after a short wait. */
extern pthread_mutex_t port_report_send_lock;
/* Decoding and handing on a report is one turn. A timeout must not clear
   the measures of a stick or part two halves in the middle of it. */
extern pthread_mutex_t port_report_turn_lock;
/* The table's: taken before the runtime's own locks, and never with
   gamepad_windows.c's. Which halves belong together is changed with the turn
   lock held as well, so either is enough to read it. */
extern pthread_mutex_t port_report_lock;

/* the system's calls, or a test's stand-ins for them */
extern struct port_report_calls
{
	unsigned char (__stdcall *serial)(void *file, void *data, unsigned long bytes);
	unsigned char (__stdcall *feature)(void *file, void *data, unsigned long bytes);
	unsigned char (__stdcall *describe)(void *file, void **preparsed_data);
	unsigned char (__stdcall *forget)(void *preparsed_data);
	long (__stdcall *sizes)(void *preparsed_data, unsigned short *sizes);
	/* KIND 0: an input report; GROUP 0: the whole report */
	long (__stdcall *value)(int kind, unsigned short page, unsigned short group, unsigned short use, unsigned long *value,
		void *preparsed_data, const char *report, unsigned long length);
	long (__stdcall *buttons)(int kind, unsigned short page, unsigned short group, unsigned short *pressed,
		unsigned long *count, void *preparsed_data, const char *report, unsigned long length);
	void *(__stdcall *open)(const unsigned short *path, unsigned long access, unsigned long share, void *security,
		unsigned long disposition, unsigned long flags, void *template_file);
	int (__stdcall *read)(void *file, void *data, unsigned long size, unsigned long *got, void *overlapped);
	int (__stdcall *write)(void *file, const void *data, unsigned long size, unsigned long *put, void *overlapped); /* or NULL */
	int (__stdcall *cancel)(void *file, void *overlapped); /* or NULL */
	int (__stdcall *close)(void *file);
} port_report_calls;

/* gamepad_reports.c */
/* The port this path plays in, or -1. The caller holds the turn lock. */
int port_report_port(const struct port_report_pad *pad);
/* Open an existing pad for shared access, to read (PORT_ACCESS_READ) or to
   write (PORT_ACCESS_WRITE). Each byte of its name gives one wide character.
   Returns NULL if the open fails. */
void *port_report_open_file(const char *name, unsigned long access, unsigned long flags);
/* Return 1 if a pad that sends steady reports has fallen silent.
   It may be out of reach, have an empty battery or lack a half in the grip.
   Windows can take a long time to report this, so the game would keep
   using the last state. On timeout the pad leaves its port. The sender
   skips normal writes while it is silent. A new state can reclaim its
   port. The caller holds the sending and turn locks. */
int port_report_is_silent(struct port_report_pad *pad, long long now);
/* Return 1 if the pad is open, still within its startup time limit
   and has supplied neither a game state nor a report that its wireless
   adapter has no pad. The caller holds the turn and table locks. */
int port_report_begins(const struct port_report_pad *pad);

/* gamepad_reports_send.c: stop sending and close the writer after a read fails */
void port_report_send_no_more(struct port_report_pad *pad);

/* gamepad_reports_twice.c. Whether a gamepad of the library shares this pad's
   presses: 1 when it has shown itself to be this one. The turn lock held: the
   thread that reads the pad calls it, and so does the sender for a press whose
   time is up (port_report_judge_press) */
int port_report_compare(struct port_report_pad *pad, const struct port_report_state *state);
/* Let the matching library pad play at the player's port. */
void port_report_give_way(struct port_report_pad *pad);
/* Whether a press has waited long enough for the sender to end the comparison. A pad that goes on reporting can be
   judged sooner, by its first state report at least PORT_REPORT_AFTER_MS after the press (port_report_compare).
   The extra wait gives the library more time to report the press on a busy PC. */
int port_report_press_is_due(const struct port_report_pad *pad);
/* If the comparison is due, finish it and try to publish the last state. The sender calls this
   since a pad that reports only changes may say nothing more. The turn lock held (gamepad_reports.c) */
void port_report_judge_press(struct port_report_pad *pad);
/* Cancel pending comparisons and claims. Keep the last button state. */
void port_report_forget_presses(struct port_report_pad *pad);

/* gamepad_reports_halves.c: the record that has a pad's port */
struct port_report_pad *port_report_front(struct port_report_pad *pad);
/* Save this half's input and try to pair it if it is alone. The caller
   holds the turn lock. Return NULL if the half still has no partner.
   Otherwise combine both halves in STATE and return the record that
   holds their port. Each control belongs to just one half, so a bitwise
   OR combines their values. */
struct port_report_pad *port_report_join(struct port_report_pad *pad, struct port_report_state *state);
/* Clear the remembered pairing at both ends. Each path has at most one
   partner. Call this when a table entry changes hands or a half takes
   a new partner. The caller holds the table lock. */
void port_report_forget_half(struct port_report_pad *pad);
/* Split a pair and tell the player how the remaining half can play. Both locks held. */
void port_report_part(struct port_report_pad *pad);

#endif
