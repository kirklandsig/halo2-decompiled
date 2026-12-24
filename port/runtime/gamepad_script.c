/* port/runtime/gamepad_script.c: scripted gamepads for runs with no input
   device (a headless run, a test). With HALO2_PORT_GAMEPAD_SCRIPT naming a
   plain-text file, the game's XInitDevices starts the script in place of
   the event-device search (gamepad_evdev.c): a gamepad is plugged into the
   first port at once, and its buttons and sticks change at the times the
   file gives, through the same slot calls a host backend uses (input.c).
   The file may drive the other three ports too (pad N, below).

   The file: one step per line; a '#' starts a comment; blank lines are
   skipped. Each step is a time, an optional pad, and an action:

       TIME [pad N] ACTION

       press BUTTON [HOLD]     down at TIME, up HOLD later (default 0.5 s)
       down BUTTON [AMOUNT]    held from TIME; AMOUNT 0 to 1 for an analog
                               button (default 1, fully down)
       up BUTTON
       tap BUTTON              down at TIME for exactly one of the game's
                               reads of the gamepad (its next XInputGetState
                               of the port), then up
       stick left|right X Y    a stick's position, X and Y from -1 to 1,
                               right and up positive; it stays there until
                               the next stick step
       release                 every button up, both sticks centred
       unplug                  the gamepad taken out of the port
       plug                    and put back (with its last state)
       mark                    nothing changes: a time the next line's
                               +TIME counts from
       focus ROW               the direction pad tapped, up or down, until
                               the focus is on this row of the list in
                               front (1 the first), and again when the
                               game moves it back, until the pad's next
                               step or another screen
       drop                    the pad's steps from the lines before this
                               one that are not made yet are dropped, never
                               to be made (a press made already keeps its
                               release); nothing else changes

   pad N (1 to 4) gives the step to the gamepad in port N; without it a
   step is the first pad's. A pad other than the first is out until its
   first step, which plugs it in (the game sees an insertion at its next
   XGetDeviceChanges) unless that step is plug or unplug itself. So a
   second player's presses are "300 pad 2 tap a-button".

   TIME and HOLD count seconds, the game's reads of the gamepad with an 'r'
   after a whole number, or the game's ticks with a 't':

       SECONDS      after the script starts (the game's XInitDevices, early
                    in its start-up)
       +SECONDS     after the time of the line before
       now          the moment the script read this line, whatever the
                    lines before it wait for: in the file as it was at the
                    script's start that start, in a line added to a
                    followed file (below) the read that found it
       now+SECONDS  after that moment
       READSr       after the game has read the first pad READS times
                    since the script started: the step is made just before
                    the next read, so that read is the first to see it
       +READSr      READS reads after the line before was made (or after
                    its time, when that is in reads too)
       now+READSr   READS reads after the script read this line
       TICKSt       after the game has run TICKS ticks since the script
                    started (its game time, counted level by level)
       +TICKSt      TICKS ticks after the line before was made (or after
                    its time, when that is in ticks too)
       now+TICKSt   TICKS ticks after the script read this line
       level        the start of the next level after the line before was
                    made: the moment the game sets up its tick count for a
                    new level, at the level's tick 0, or begins a level
                    again from the state it saved at the level's start
       levelN       the start of the Nth level since the script started
                    (1 is the first level the script sees begin; one the
                    script starts in counts as 1 too; a level with an
                    opening scene counts twice, its play's start as the
                    next level)

       screen:ID    the line before made, and the game's screen ID in
                    front (its number, 0x9 or 9) and taking buttons, by
                    the game's own rule: not while it opens or closes,
                    and not while a film plays
       screen:ID:ROW   the same, and the focus on this row of its list
       maybe:ID, maybe:ID:ROW   the same for a screen that not every build
                    of the game has: the line is passed over once the
                    screen of the next screen: line is there instead
       players:N    the line before made, and N players in the game's
                    session (a lobby another copy has joined)

   A hold in reads ("press a-button 3r") keeps the button down for exactly
   that many reads; a hold in ticks for that many of the game's ticks. The
   game reads the gamepad once a frame or so, so read counts follow the
   game however slow its frames are; a time in reads is made by the game's
   own read (the runtime's call before each read, port_gamepad_port_calls),
   never early or late by one. The reads counted are the first pad's (the
   game reads every port it has a gamepad in, in one pass a frame). The
   game does not read an empty port, so the first pad's plug takes a time
   that is not in reads.

   The game's ticks are its own clock (include/globals.h: the game time
   globals, g_game_time_globals, whose game_time counts a level's ticks from 0; the
   game runs 30 a second on the console and slower on a slow host). A step
   after a level ("level mark", then "+525t tap a-button") so comes at the
   level's tick 525 whatever the frame rate. The script counts a level when
   the game's time globals are set up again after the last level ended (the
   game clears them at each level's end and sets them up, tick 0, at the
   next one's start, the main menu's among them), and ticks as the game
   counts them. The end and the next start can both come between two looks
   (on a fast load the globals are clear for well under 50 ms), so a level
   also begins when the tick count goes back to no more than the ticks the
   game can have run since the last look (its pace, the ticks a second
   times its speed scale, over that time, and one frame's most). And a
   level begins when the tick count goes back into a level's first 30
   ticks (its first second at the game's own pace; to no more than those
   30 and what the game can have run since the last look): the game has
   restored a state it saved at the level's start, which is how a level
   with an opening scene begins its play (the game's state is saved at
   the level's first ticks, the opening plays, and the save is restored
   when the opening ends: the time globals are part of the saved state),
   so that level counts twice, once at its opening and once at its play,
   and "level mark" then "+525t" after the second comes at the play's
   tick 525. A tick count that goes back further (a later saved state
   restored, a checkpoint) is not a new level: its replayed ticks count
   again, and the log says the count went back. A checkpoint made within
   a level's first second and restored later counts as a level too. The
   script reads the game's tick every 10 ms while a step waits on it, and
   at each of the game's reads of a pad, so a step is made at the first
   look at or past its tick (a slow frame runs several ticks at once; the
   log gives the tick it was made at); it counts the levels from its
   start (every 50 ms) when the file has a step timed on the game or is
   followed. Each level start is written to the log. In a program without
   the game (the runtime's tests) such steps never come.

   The screens are looked at just before each of the game's reads of the
   first pad, on the game's thread, which is the one that changes them: so
   the read a step is made for is the first that finds the screen ready,
   and a tap there is one press, however slow the game is. A step that has
   waited for half a minute says so in the log, with the screen that is in
   front instead. The screens' numbers are in port/menus/README.md.

   Steps run in the order of their times (a press's release is a step of
   its own, so presses may overlap); steps at one time reach the game
   together, as one state; the file's order breaks ties. Seconds, reads,
   ticks and levels are four clocks: each runs its own steps in its own
   order, and a line timed after a line of another clock (+2 after 120r,
   +525t after level) counts from the moment that line was made (a level
   step's ticks from its level's tick 0). Taps come one at a time on each
   pad: the steps at a time that has a tap wait, while an earlier tap's
   button on that tap's pad is still down or its release has not been read
   yet, so two taps never merge into one press (a tap one read after
   another comes two reads after it: the release needs a read of its own).
   Other steps do not wait; a later step's time stays the file's. BUTTON
   is one of the game's own button names, the text parser's list
   (user_interface_text_parser.cpp), in the order the game numbers them:
   a-button, b-button, x-button, y-button, black-button, white-button,
   left-trigger, right-trigger (analog), dpad-up, dpad-down, dpad-left,
   dpad-right, start-button, back-button, left-thumb, right-thumb
   (digital). The state is in the game's terms (host_input.h): analog
   buttons 0 to 255 by index, digital buttons by bit (dpad up 0x01 ...
   right thumb 0x80), sticks -32767 to 32767 with y up.

   With HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1 the script follows its file:
   lines added to it while the program runs become steps (every 50 ms the
   file is read again from the end of its last whole line; a line without
   its end of line waits for it). A new line's +TIME counts from the moment
   it was read (the first of the lines read together; the others count from
   the line before, as in the file), and a time that has passed is made at
   once. So a program outside the game can append "+0 tap a-button" when it
   sees the screen it waits for. A program that appends again and again
   cannot know which of its lines are read together, and a +TIME at the
   start of one lot then counts from the last line of the lot before, late
   by all the times in it: "now" and "now+TIME" count from the read itself,
   so each lot begins with one and goes on
   with +TIME. "now mark" makes the same of a level: "level" on the next
   line is the next one to begin after the read. An added line is made at
   its own time, whatever the lines before it still wait for, but those
   lines are made at theirs too, on top of the added ones; "now drop"
   first drops them, so the program takes the pad over from that moment.
   The followed script never ends.

   A line the script cannot read is reported on the standard error with
   its number and left out; the rest still runs. Each step is written to
   the standard error as it is made ("port runtime: gamepad script: ..."),
   with its time and line, the read count for a step timed in reads, the
   level and its tick for a step timed on the game, and its pad when not
   the first, so a run's log shows what the game was given and when (a
   tap's release as "BUTTON up (read by the game)"). After the last step,
   and the last tap's release, each gamepad stays as its last step left it.

   The script owns its ports from the start of the program: while
   HALO2_PORT_GAMEPAD_SCRIPT names a file that can be opened,
   port_gamepad_claim never hands the first port, or the port of any pad
   the file names, to another source (the window's keyboard and mouse,
   which claims a port at the game's first frame, before XInitDevices),
   which gets the next free one; port_gamepad_script_port (host_input.h)
   gives the first port, or -1, and port_gamepad_script_ports (runtime.h)
   every port the script owns. A file that cannot be read is reported, and
   no gamepad is plugged in (the event devices are not searched either);
   its ports are free for a claim. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#endif

#include "runtime.h"
#include "host_settings.h"
#include "game_screens.h"
#include "host_faults.h" /* port_host_fault_stack */

#define PORT_SCRIPT_PORT 0          /* the first pad's port */
#define PORT_SCRIPT_PADS 4          /* the game's four ports */
#define PORT_SCRIPT_LINE 512        /* the longest line read whole */
#define PORT_SCRIPT_ROWS 0x2000     /* the most rows a list can have */
#define PORT_SCRIPT_DEFAULT_HOLD 0.5
#define PORT_SCRIPT_POLL 0.002      /* how often the thread looks again while
                                       something waits on the game */
#define PORT_SCRIPT_READS_POLL 0.01 /* and while a step waits on the reads */
#define PORT_SCRIPT_GAME_POLL 0.01  /* or on the game's ticks or levels */
#define PORT_SCRIPT_LEVELS_POLL 0.05 /* how often the levels are counted
                                       when nothing waits on them yet */
#define PORT_SCRIPT_FOLLOW_POLL 0.05 /* how often a followed file is read */
#define PORT_SCRIPT_WAIT_TOLD 30.0  /* how often the log says what a step
                                       that waits for a screen waits for */

enum port_script_action
{
	PORT_SCRIPT_DOWN,
	PORT_SCRIPT_UP,
	PORT_SCRIPT_STICK,
	PORT_SCRIPT_RELEASE,
	PORT_SCRIPT_UNPLUG,
	PORT_SCRIPT_PLUG,
	PORT_SCRIPT_TAP,
	PORT_SCRIPT_MARK,
	PORT_SCRIPT_DROP,
	PORT_SCRIPT_FOCUS
};

/* what a step waits for beside its time */
enum port_script_wait
{
	PORT_SCRIPT_NO_WAIT,
	PORT_SCRIPT_WAIT_SCREEN,
	PORT_SCRIPT_WAIT_PLAYERS
};

/* the clocks a time counts on */
enum port_script_clock
{
	PORT_SCRIPT_SECONDS,
	PORT_SCRIPT_READS,
	PORT_SCRIPT_TICKS,
	PORT_SCRIPT_LEVELS,
	PORT_SCRIPT_CLOCKS
};

/* the game's button names in its own order: analog buttons 0-7, then the
   digital buttons' bits */
static const struct
{
	const char *name;
	int analog;          /* the analog button's index, or -1 */
	unsigned short bit;  /* the digital button's bit */
} port_script_buttons[] = {
	{"a-button", 0, 0}, {"b-button", 1, 0}, {"x-button", 2, 0}, {"y-button", 3, 0},
	{"black-button", 4, 0}, {"white-button", 5, 0}, {"left-trigger", 6, 0}, {"right-trigger", 7, 0},
	{"dpad-up", -1, 0x01}, {"dpad-down", -1, 0x02}, {"dpad-left", -1, 0x04}, {"dpad-right", -1, 0x08},
	{"start-button", -1, 0x10}, {"back-button", -1, 0x20}, {"left-thumb", -1, 0x40},
	{"right-thumb", -1, 0x80},
};
#define PORT_SCRIPT_BUTTONS ((int)(sizeof(port_script_buttons) / sizeof(port_script_buttons[0])))

/* what a time counts from: its clock's start, the line before (+TIME, or
   level), or the moment the line was read (now) */
enum port_script_from
{
	PORT_SCRIPT_FROM_START,
	PORT_SCRIPT_FROM_LINE,
	PORT_SCRIPT_FROM_READ
};

/* a time as the file gives it */
struct port_script_time
{
	enum port_script_from from;
	int clock;       /* enum port_script_clock */
	double value;
	enum port_script_wait wait;
	unsigned wanted; /* the screen's number, or how many players */
	int row;         /* the row that has the focus, from 1; 0 for any */
	int maybe;       /* passed over when the next screen comes instead */
};

struct port_script_step
{
	int line;
	enum port_script_action action;
	int pad;         /* its port, 0-3 */
	int button;      /* index into port_script_buttons */
	int stick;       /* 0 left, 1 right; a focus: the row, from 1 */
	double x, y;     /* a stick's position, or a button's amount in x */
	int clock;       /* the clock its time counts on */
	int resolved;    /* its time is known: at */
	double at;       /* seconds after the script's start, reads, ticks or
	                    levels */
	int anchor;      /* not resolved yet: the step whose making sets the
	                    time (its index), offset later in this clock */
	double offset;
	/* a step that waits for a screen or for players: its time is the
	   game's read that finds them, known only then */
	enum port_script_wait wait;
	unsigned wanted;
	int row, maybe;
	double waits_since; /* the first look at it, in seconds; 0 before */
	int told;           /* how often the log has said what it waits for */
	int made;
	int dropped;     /* made by a drop, or passed over: nothing done */
	/* when it was made, on each clock (a level step's ticks: its level's
	   tick 0) */
	double made_at[PORT_SCRIPT_CLOCKS];
};

struct port_script
{
	struct port_script_step *steps;
	int count;
	int capacity;
	/* the line before (its first step), which a +TIME counts from; -1:
	   the moment the lines were read, at base on each clock, which a now
	   counts from on every line */
	int previous;
	double base[PORT_SCRIPT_CLOCKS];
	int quiet;       /* lines it cannot read not reported (the ports' look) */
	unsigned pads;   /* the ports its steps name, by bit */
	int game_steps;  /* its steps timed on the game's ticks or levels */
};

/* ---- reading the file ---- */

static void port_script_report(const struct port_script *script, const char *path, int line, const char *what,
	const char *text)
{
	if (script->quiet)
		return;
	fprintf(stderr, "port runtime: gamepad script: %s, line %d: %s%s%s; left out\n", path, line, what,
		text ? ": " : "", text ? text : "");
}

static int port_script_add(struct port_script *script, const struct port_script_step *step)
{
	if (script->count == script->capacity)
	{
		int capacity = script->capacity ? script->capacity * 2 : 64;
		struct port_script_step *steps =
			(struct port_script_step *)realloc(script->steps, (size_t)capacity * sizeof(*steps));
		if (!steps)
			return -1;
		script->steps = steps;
		script->capacity = capacity;
	}
	script->steps[script->count] = *step;
	script->count++;
	return 0;
}

/* a number, the whole word; 0 when the word is not one */
static int port_script_number(const char *word, double *value)
{
	char *end;
	if (!word || !*word)
		return 0;
	errno = 0;
	*value = strtod(word, &end);
	return *end == 0 && errno == 0 && *value == *value;
}

/* a whole number of digits alone (no sign, no point); 0 when the word is
   not one */
static int port_script_whole(const char *word, size_t length, double *value)
{
	char digits[32];
	size_t i;
	if (length < 1 || length >= sizeof(digits))
		return 0;
	for (i = 0; i < length; i++)
		if (word[i] < '0' || word[i] > '9')
			return 0;
	memcpy(digits, word, length);
	digits[length] = 0;
	return port_script_number(digits, value);
}

/* a time or a hold: seconds, or a whole number of reads with an 'r' after
   it, or of ticks with a 't'; 0 when the word is none of them */
static int port_script_amount(const char *word, struct port_script_time *time)
{
	size_t length = word ? strlen(word) : 0;
	time->clock = PORT_SCRIPT_SECONDS;
	if (length >= 2 && (word[length - 1] == 'r' || word[length - 1] == 't'))
	{
		time->clock = word[length - 1] == 'r' ? PORT_SCRIPT_READS : PORT_SCRIPT_TICKS;
		return port_script_whole(word, length - 1, &time->value);
	}
	return port_script_number(word, &time->value);
}

/* screen:ID, screen:ID:ROW, the same with maybe, or players:N; 0 when the
   word is none of them */
static int port_script_waiting(const char *word, struct port_script_time *time)
{
	const char *rest = strchr(word, ':');
	char *end;
	double row = 0;
	unsigned long wanted;
	time->from = PORT_SCRIPT_FROM_LINE;
	time->clock = PORT_SCRIPT_READS;
	time->value = 0;
	time->maybe = strncmp(word, "maybe:", 6) == 0;
	time->wait = strncmp(word, "players:", 8) == 0 ? PORT_SCRIPT_WAIT_PLAYERS : PORT_SCRIPT_WAIT_SCREEN;
	if (!rest || (time->wait == PORT_SCRIPT_WAIT_SCREEN && !time->maybe && strncmp(word, "screen:", 7) != 0) ||
		rest[1] < '0' || rest[1] > '9')
		return 0;
	errno = 0;
	wanted = strtoul(rest + 1, &end, rest[1] == '0' && rest[2] == 'x' ? 16 : 10);
	if (*end == ':' && time->wait == PORT_SCRIPT_WAIT_SCREEN)
	{
		if (!port_script_whole(end + 1, strlen(end + 1), &row) || row < 1 || row > PORT_SCRIPT_ROWS)
			return 0;
	}
	else if (*end)
		return 0;
	time->wanted = (unsigned)wanted;
	time->row = (int)row;
	return errno == 0 && wanted <= 0xffff && (time->wait != PORT_SCRIPT_WAIT_PLAYERS || wanted >= 1);
}

/* a step's time: an amount, +amount, now, now+amount, level, levelN or
   something to wait for; 0 when the word is none of them */
static int port_script_when(const char *word, struct port_script_time *time)
{
	memset(time, 0, sizeof(*time));
	if (strchr(word, ':'))
		return port_script_waiting(word, time);
	time->from = word[0] == '+' ? PORT_SCRIPT_FROM_LINE : PORT_SCRIPT_FROM_START;
	if (strncmp(word, "now", 3) == 0)
	{
		time->from = PORT_SCRIPT_FROM_READ;
		time->clock = PORT_SCRIPT_SECONDS;
		time->value = 0;
		return !word[3] || (word[3] == '+' && port_script_amount(word + 4, time) && time->value >= 0);
	}
	if (strncmp(word, "level", 5) == 0)
	{
		time->clock = PORT_SCRIPT_LEVELS;
		if (!word[5])
		{
			/* the next level: one level after the line before */
			time->from = PORT_SCRIPT_FROM_LINE;
			time->value = 1;
			return 1;
		}
		return port_script_whole(word + 5, strlen(word + 5), &time->value) && time->value >= 1;
	}
	return port_script_amount(word + (word[0] == '+'), time) && time->value >= 0;
}

static int port_script_button(const char *word)
{
	int i;
	for (i = 0; word && i < PORT_SCRIPT_BUTTONS; i++)
		if (strcmp(word, port_script_buttons[i].name) == 0)
			return i;
	return -1;
}

/* reads one line's words into a step (two for a press: its release's time
   is the hold, after the press); the number of steps it gave, or 0 with
   *problem set; -1 for a line with nothing on it */
static int port_script_parse_line(char *text, struct port_script_step *steps, struct port_script_time *when,
	struct port_script_time *hold, const char **problem, const char **word_at)
{
	char *words[8], **action;
	int count = 0, extra, pad = PORT_SCRIPT_PORT;
	char *save = NULL, *word;
	struct port_script_step *step = &steps[0];
	char *comment = strchr(text, '#');
	if (comment)
		*comment = 0;
	for (word = strtok_r(text, " \t\r\n", &save); word && count < 8; word = strtok_r(NULL, " \t\r\n", &save))
		words[count++] = word;
	*problem = NULL;
	*word_at = NULL;
	if (count == 0)
		return -1; /* nothing on the line */
	if (word)
	{
		*problem = "too many words";
		return 0;
	}
	if (!port_script_when(words[0], when))
	{
		*problem = "not a time (seconds; a whole number of reads or ticks with an r or a t after it; now, or now+ and "
			"one of those; level, or levelN from 1; screen:ID or maybe:ID, and :ROW after it; players:N)";
		*word_at = words[0];
		return 0;
	}
	action = &words[1];
	extra = count - 2;
	if (count >= 2 && strcmp(words[1], "pad") == 0)
	{
		double number;
		if (count < 3 || !port_script_whole(words[2], strlen(words[2]), &number) || number < 1 ||
			number > PORT_SCRIPT_PADS)
		{
			*problem = "pad takes a number from 1 to 4";
			*word_at = count < 3 ? words[1] : words[2];
			return 0;
		}
		pad = (int)number - 1;
		action = &words[3];
		extra = count - 4;
	}
	if (extra < 0)
	{
		*problem = "no action";
		return 0;
	}
	memset(step, 0, sizeof(*step));
	step->pad = pad;
	if (strcmp(action[0], "press") == 0 || strcmp(action[0], "down") == 0)
	{
		int press = action[0][0] == 'p';
		double value = 1.0;
		if (extra < 1 || extra > 2)
		{
			*problem = press ? "press takes a button and a hold time" : "down takes a button and an amount";
			return 0;
		}
		step->button = port_script_button(action[1]);
		if (step->button < 0)
		{
			*problem = "not one of the game's button names";
			*word_at = action[1];
			return 0;
		}
		memset(hold, 0, sizeof(*hold));
		hold->from = PORT_SCRIPT_FROM_LINE;
		hold->clock = PORT_SCRIPT_SECONDS;
		hold->value = PORT_SCRIPT_DEFAULT_HOLD;
		if (extra == 2 && (press ? !port_script_amount(action[2], hold) || hold->value <= 0 :
			!port_script_number(action[2], &value) || value < 0 || value > 1))
		{
			*problem = press ? "the hold time is not a number above 0 (seconds, or reads or ticks with an r or a t)" :
				"the amount is not a number from 0 to 1";
			*word_at = action[2];
			return 0;
		}
		step->action = PORT_SCRIPT_DOWN;
		step->x = press ? 1.0 : value;
		if (!press)
			return 1;
		steps[1] = *step;
		steps[1].action = PORT_SCRIPT_UP;
		return 2;
	}
	if (strcmp(action[0], "tap") == 0 || strcmp(action[0], "up") == 0)
	{
		int tap = action[0][0] == 't';
		if (extra != 1)
		{
			*problem = tap ? "tap takes a button" : "up takes a button";
			return 0;
		}
		step->button = port_script_button(action[1]);
		if (step->button < 0)
		{
			*problem = "not one of the game's button names";
			*word_at = action[1];
			return 0;
		}
		step->action = tap ? PORT_SCRIPT_TAP : PORT_SCRIPT_UP;
		step->x = tap ? 1.0 : 0.0;
		return 1;
	}
	if (strcmp(action[0], "stick") == 0)
	{
		if (extra != 3 || (strcmp(action[1], "left") != 0 && strcmp(action[1], "right") != 0))
		{
			*problem = "stick takes left or right and two numbers";
			return 0;
		}
		if (!port_script_number(action[2], &step->x) || !port_script_number(action[3], &step->y) ||
			step->x < -1 || step->x > 1 || step->y < -1 || step->y > 1)
		{
			*problem = "a stick's position is two numbers from -1 to 1";
			return 0;
		}
		step->action = PORT_SCRIPT_STICK;
		step->stick = action[1][0] == 'r';
		return 1;
	}
	if (strcmp(action[0], "focus") == 0)
	{
		double row;
		if (extra != 1 || !port_script_whole(action[1], strlen(action[1]), &row) || row < 1 || row > PORT_SCRIPT_ROWS)
		{
			*problem = "focus takes the number of a row, from 1";
			return 0;
		}
		step->action = PORT_SCRIPT_FOCUS;
		step->stick = (int)row;
		return 1;
	}
	if (strcmp(action[0], "release") == 0 || strcmp(action[0], "unplug") == 0 || strcmp(action[0], "plug") == 0 ||
		strcmp(action[0], "mark") == 0 || strcmp(action[0], "drop") == 0)
	{
		if (extra != 0)
		{
			*problem = "this action takes nothing more";
			return 0;
		}
		step->action = action[0][0] == 'r' ? PORT_SCRIPT_RELEASE : action[0][0] == 'u' ? PORT_SCRIPT_UNPLUG :
			action[0][0] == 'm' ? PORT_SCRIPT_MARK : action[0][0] == 'd' ? PORT_SCRIPT_DROP : PORT_SCRIPT_PLUG;
		if (step->action == PORT_SCRIPT_PLUG && pad == PORT_SCRIPT_PORT && when->clock == PORT_SCRIPT_READS)
		{
			*problem = "the first pad's plug takes a time not in reads (the reads counted are its own, and the "
				"game does not read an empty port)";
			*word_at = words[0];
			return 0;
		}
		return 1;
	}
	*problem = "not an action (press, down, up, tap, stick, focus, release, unplug, plug, mark, drop)";
	*word_at = action[0];
	return 0;
}

/* a step's time from the file's: an absolute time is known at once, and so
   is one that counts from the moment the lines were read; a relative one
   counts from the step it follows (anchor, or that moment too when -1):
   from its time when that is known and on the
   same clock, from the moment it was made when it has been, and otherwise
   once it is made (port_script_resolve) */
static void port_script_place(struct port_script *script, struct port_script_step *step,
	const struct port_script_time *time, int anchor)
{
	const struct port_script_step *a = anchor >= 0 ? &script->steps[anchor] : NULL;
	step->clock = time->clock;
	step->resolved = 1;
	step->anchor = -1;
	step->offset = 0;
	step->wait = time->wait;
	step->wanted = time->wanted;
	step->row = time->row;
	step->maybe = time->maybe;
	if (time->wait)
	{
		step->resolved = 0;
		step->anchor = anchor;
	}
	else if (time->from == PORT_SCRIPT_FROM_START)
		step->at = time->value;
	else if (time->from == PORT_SCRIPT_FROM_READ || !a)
		step->at = script->base[time->clock] + time->value;
	else if (a->resolved && a->clock == time->clock)
		step->at = a->at + time->value;
	else if (a->made)
		step->at = a->made_at[time->clock] + time->value;
	else
	{
		step->resolved = 0;
		step->anchor = anchor;
		step->offset = time->value;
	}
}

/* one line of the file read into steps; 1 when the line gave steps */
static int port_script_take_line(struct port_script *script, const char *path, char *text, int line)
{
	struct port_script_step steps[2];
	struct port_script_time when, hold;
	const char *problem, *word;
	int n, first, i;
	n = port_script_parse_line(text, steps, &when, &hold, &problem, &word);
	if (n < 0)
		return 0;
	if (n == 0)
	{
		port_script_report(script, path, line, problem, word);
		return 0;
	}
	steps[0].line = line;
	port_script_place(script, &steps[0], &when, script->previous);
	if (port_script_add(script, &steps[0]) != 0)
	{
		port_script_report(script, path, line, "no memory for it", NULL);
		return 0;
	}
	first = script->count - 1;
	if (n == 2)
	{
		/* the press's release, its hold after the press */
		steps[1].line = line;
		port_script_place(script, &steps[1], &hold, first);
		if (port_script_add(script, &steps[1]) != 0)
		{
			port_script_report(script, path, line, "no memory for it", NULL);
			script->count--;
			return 0;
		}
	}
	for (i = first; i < script->count; i++)
	{
		script->pads |= 1u << script->steps[i].pad;
		if (script->steps[i].clock == PORT_SCRIPT_TICKS || script->steps[i].clock == PORT_SCRIPT_LEVELS)
			script->game_steps++;
	}
	script->previous = first;
	return 1;
}

/* a file's bytes from offset to its end, with a 0 after them; NULL when
   the file cannot be read (reported when loud) */
static char *port_script_load(const char *path, long offset, long *size, int loud)
{
	FILE *file = path ? fopen(path, "rb") : NULL;
	char *data = NULL;
	long length = 0, capacity = 0;
	if (!file)
	{
		if (loud)
			fprintf(stderr, "port runtime: gamepad script: %s cannot be read (%s); no gamepad plugged in\n",
				path ? path : "(none)", strerror(errno));
		return NULL;
	}
	if (offset > 0 && fseek(file, offset, SEEK_SET) != 0)
		length = -1; /* nothing past the offset */
	for (;;)
	{
		size_t got;
		if (capacity - length < 4096)
		{
			long more = capacity * 2 + 4096;
			char *grown = (char *)realloc(data, (size_t)more);
			if (!grown)
				break;
			data = grown;
			capacity = more;
		}
		if (length < 0)
		{
			length = 0;
			break;
		}
		got = fread(data + length, 1, (size_t)(capacity - length - 1), file);
		if (got == 0)
			break;
		length += (long)got;
	}
	fclose(file);
	if (!data)
		return NULL;
	data[length] = 0;
	*size = length;
	return data;
}

/* a file's text read into steps, a line at a time; the number of lines
   read as steps. *used is the end of the last line taken: when following,
   a last line without its end of line is left for the next read */
static int port_script_take_text(struct port_script *script, const char *path, const char *data, long size,
	long *used, int *line, int following)
{
	char text[PORT_SCRIPT_LINE];
	long start = 0;
	int lines = 0;
	while (start < size)
	{
		const char *end = (const char *)memchr(data + start, '\n', (size_t)(size - start));
		long length = end ? (long)(end - (data + start)) : size - start;
		if (!end && following)
			break; /* its end of line is still to come */
		(*line)++;
		if (length >= (long)sizeof(text) - 1)
			port_script_report(script, path, *line, "longer than the script reads", NULL);
		else
		{
			memcpy(text, data + start, (size_t)length);
			text[length] = 0;
			lines += port_script_take_line(script, path, text, *line);
		}
		start += length + (end ? 1 : 0);
	}
	*used = start;
	return lines;
}

/* reads a script file into steps; the number of lines read as steps, or
   -1 when the file cannot be read (both reported unless quiet) */
static int port_script_read(const char *path, struct port_script *script, int following, long *used, int *line,
	int quiet)
{
	long size = 0;
	char *data = port_script_load(path, 0, &size, !quiet);
	int lines;
	memset(script, 0, sizeof(*script));
	script->previous = -1;
	script->quiet = quiet;
	*used = 0;
	*line = 0;
	if (!data)
		return -1;
	lines = port_script_take_text(script, path, data, size, used, line, following);
	free(data);
	return lines;
}

/* ---- the game's ticks and levels ---- */

/* The game's time globals (include/globals.h, s_game_time_globals): the
   game's own g_game_time_globals points to them once its start-up has made them. Their
   first byte (active) is set while a level runs: the game sets them up at
   each level's start (game_time_globals_initialize, its tick count at 0)
   and clears the byte at the level's end (game_time_stop). The long at +8
   (game_time) counts the level's ticks. Named by the game's symbol in its
   Microsoft form, as port/library names the globals it fills, and defined
   here weakly, null: in the game's image the game's own definition (the
   same four zero bytes) takes its place and the game fills it, and a
   program without the game (the runtime's tests) links with this one,
   which stays null. A definition, not a weak reference: GNU ld takes a
   name with "@@" for a symbol version, and an undefined one without a
   version section stops the link. Either way the game and the script
   read one pointer. A GCC-built game names it g_game_time_globals, so there the
   script's stays null. */
volatile port_game_address port_script_game_time __asm__("?g_game_time_globals@@3PAUs_game_time_globals@@A")
	__attribute__((weak)) = 0;
#define PORT_SCRIPT_GAME_TICK 8 /* game_time's offset in the globals */
#define PORT_SCRIPT_GAME_RATE 2 /* the ticks a second (a short) */
#define PORT_SCRIPT_GAME_SCALE 12 /* the game's speed scale (a float) */
/* A level's start: its first second at the game's own 30 ticks a second. A
   tick count that goes back into these ticks is a level begun again (a
   state saved at the level's start restored: the play after an opening
   scene). The one such save seen in the whole game was made at its
   level's tick 1 (the count back to 1 from 6,416);
   a save made at a level's ticks 2 to 4 would be counted or not by the
   look's timing without these ticks. */
#define PORT_SCRIPT_LEVEL_START_TICKS 30

/* ---- the game's screens ---- */

/* The game's window manager (g_window_manager) and its count of the players in its
   session, named by the game's symbols and defined here weakly, as the time
   globals above: a program without the game has no screen and no session. */
unsigned char port_script_windows[PORT_GAME_WINDOWS_SIZE] __asm__("?g_window_manager@@3Vc_window_manager@@A")
	__attribute__((weak)) = {0};
#ifdef __APPLE__
#define PORT_SCRIPT_PLAYERS int /* the game's long */
#else
#define PORT_SCRIPT_PLAYERS long
#endif
PORT_SCRIPT_PLAYERS __attribute__((fastcall)) port_script_players(void) __asm__("?session_party_player_count@@Y" PORT_CC("I") "JXZ")
	__attribute__((weak));
PORT_SCRIPT_PLAYERS __attribute__((fastcall)) port_script_players(void)
{
	return 0;
}

/* the screen in front, as a button would find it now */
struct port_script_front
{
	int screen;    /* its number, or -1 for none (or one still to come) */
	int ready;     /* it takes buttons */
	int row, rows; /* the row with the focus, from 1, of so many; 0 for none */
};

static const unsigned char *port_script_pointer(const unsigned char *record, unsigned offset)
{
	return (const unsigned char *)(uintptr_t)*(const volatile port_game_address *)(record + offset);
}

static int port_script_long(const unsigned char *record, unsigned offset)
{
	return *(const volatile int *)(record + offset);
}

/* the row of a list's record and how many there are; none while the list is
   being made anew */
static void port_script_list_row(const unsigned char *list, int record, struct port_script_front *front)
{
	const unsigned char *pool = port_script_pointer(list, PORT_GAME_LIST_ROWS);
	const unsigned char *used;
	int i, end, at = record & 0xffff;
	if (!pool || record == -1)
		return;
	used = port_script_pointer(pool, PORT_GAME_ROWS_USED);
	end = port_script_long(pool, PORT_GAME_ROWS_END);
	if (!used || end < 0 || end > port_script_long(pool, PORT_GAME_ROWS_ROOM) || end > PORT_SCRIPT_ROWS || at >= end ||
		!(used[at >> 3] >> (at & 7) & 1))
		return;
	for (i = 0; i < end; i++)
		if (used[i >> 3] >> (i & 7) & 1)
		{
			front->rows++;
			front->row += i <= at;
		}
}

/* Which screen is in front. Only on the game's thread, just before it reads
   its gamepads: it makes and frees its screens later in the same frame. */
static void port_script_look_front(struct port_script_front *front)
{
	static const unsigned short windows[] = {
#define X(offset, member) offset,
		PORT_GAME_WINDOWS(X)
#undef X
	};
	const unsigned char *screen = NULL, *widget = NULL, *root, *item = NULL;
	int i, depth, type;
	front->screen = -1;
	front->ready = front->row = front->rows = 0;
	for (i = 0; i < (int)(sizeof(windows) / sizeof(windows[0])); i++)
	{
		const unsigned char *window = port_script_windows + windows[i];
		screen = port_script_pointer(window, PORT_GAME_WINDOW_SCREEN);
		widget = port_script_pointer(window, PORT_GAME_WINDOW_FOCUS);
		if (screen || port_script_pointer(window, PORT_GAME_WINDOW_NEXT))
			break;
	}
	if (!screen)
		return;
	front->screen = port_script_long(screen, PORT_GAME_SCREEN_ID);
	/* the game's own rule (window_channel_can_accept_input) */
	for (root = widget, depth = 0; root && root != screen && depth < 32; depth++)
	{
		type = port_script_long(root, PORT_GAME_WIDGET_TYPE);
		if (!item && (type == PORT_GAME_TYPE_ITEM || type == PORT_GAME_TYPE_BUTTON))
			item = root;
		root = port_script_pointer(root, PORT_GAME_WIDGET_PARENT);
	}
	if (root != screen)
		return;
	front->ready = !(*(const volatile unsigned short *)(screen + PORT_GAME_WIDGET_MOVES) & PORT_GAME_WIDGET_MOVING);
	if (!item)
		return;
	type = port_script_long(item, PORT_GAME_WIDGET_TYPE);
	root = port_script_pointer(item, PORT_GAME_WIDGET_PARENT);
	if (type == PORT_GAME_TYPE_ITEM && root != screen && port_script_pointer(root, PORT_GAME_LIST_ROWS))
	{
		port_script_list_row(root, port_script_long(item, PORT_GAME_ITEM_ROW), front);
		return;
	}
	/* buttons, and the items of a list that never changes: their place */
	for (widget = port_script_pointer(root, PORT_GAME_WIDGET_CHILD), i = 0; widget && i < 256;
		widget = port_script_pointer(widget, PORT_GAME_WIDGET_NEXT), i++)
		if (port_script_long(widget, PORT_GAME_WIDGET_TYPE) == type)
		{
			front->rows++;
			if (widget == item)
				front->row = front->rows;
		}
}

/* ---- running it ---- */

/* the script and its gamepads, shared by the script's thread and the
   game's reads (port_script_before_read), under port_script_lock; the
   lock is taken before input.c's, never after */
static pthread_mutex_t port_script_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_script port_script_running;
static const char *port_script_path;  /* the start's own copy of the name */
static struct timespec port_script_start_time;
static int port_script_follow;
static long port_script_offset;  /* a followed file: the end of its last whole line */
static int port_script_lines;    /* its lines so far */
static int port_script_first;    /* every step before it is made */
/* the port the script's start gave (port_gamepad_script_port, read with
   no lock): the first, or -1 when the file could not be read; written
   once, by the start */
#define PORT_SCRIPT_NOT_STARTED (-2)
static int port_script_started_port = PORT_SCRIPT_NOT_STARTED;
/* the ports the script owns once started (port_gamepad_script_ports, read
   with no lock): the first, and every pad its steps have named so far */
static unsigned port_script_owned;
/* the game's reads of the first port since the script started: calls of
   port_script_before_read for it */
static unsigned long port_script_reads;
/* the game's ticks and levels as the script has counted them: ticks since
   its start, levels begun since its start, whether a level runs now, the
   level's tick last seen, and the ticks counted at the level's tick 0 */
static int port_script_game_seen, port_script_in_level, port_script_levels;
static double port_script_ticks, port_script_level_base;
static long port_script_level_tick;
/* when the script last looked at them (its seconds; below 0 before the
   first look) */
static double port_script_last_look = -1.0;

struct port_script_state
{
	unsigned short buttons;
	unsigned char analog[8];
	short sticks[4];
	int plugged;
	int begun;       /* a step has named it (the first pad: from the start) */
};

static struct port_script_state port_script_pads[PORT_SCRIPT_PADS];
/* the taps, for each pad: the lines of the buttons still down until the
   game's read (by button, 0 for none; a line, not a step, since a followed
   file's steps move when they grow), and whether the release of the last
   ones waits for a read too (a next tap waits for it) */
static int port_script_tapped[PORT_SCRIPT_PADS][PORT_SCRIPT_BUTTONS];
static int port_script_taps_down[PORT_SCRIPT_PADS], port_script_release_unread[PORT_SCRIPT_PADS];

/* a focus step's order: this pad's direction pad brings the focus of this
   screen's list to this row; its line, 0 for no order */
static struct
{
	int line, pad, screen, row;
} port_script_focus;

static double port_script_now(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)(now.tv_sec - port_script_start_time.tv_sec) +
		(double)(now.tv_nsec - port_script_start_time.tv_nsec) / 1e9;
}

static void port_script_sleep_until(double at)
{
	double left = at - port_script_now();
	struct timespec wait;
	if (left <= 0)
		return;
	wait.tv_sec = (time_t)left;
	wait.tv_nsec = (long)((left - (double)wait.tv_sec) * 1e9);
	while (nanosleep(&wait, &wait) != 0 && errno == EINTR)
		;
}

/* The most ticks the game can have run in SECONDS of the host's time: at
   its pace, the ticks a second times its speed scale (the game's frame
   update, src/game_time_and_random.cpp's game_time_compute_frame_ticks; 30 a second at its
   own speed, and 30 when the globals give no pace), one more for the part
   of a tick a frame carries to the next, and one frame's most, twice the
   scale held to 1..5 (a game not on the network's ticks), since a frame's
   ticks count the time from the frame before it, which may have begun
   before the last look. A frame the game lets run without that most (the
   network's ticks, or the game's unlimited flag) can run more. */
static double port_script_ticks_within(const unsigned char *globals, double seconds)
{
	short per_second = *(const volatile short *)(globals + PORT_SCRIPT_GAME_RATE);
	float scale = *(const volatile float *)(globals + PORT_SCRIPT_GAME_SCALE);
	double pace = per_second > 0 && scale > 0.0f ? (double)per_second * (double)scale : 30.0;
	double frame = scale >= 1.0f ? (scale <= 5.0f ? (double)scale : 5.0) : 1.0;
	return pace * (seconds > 0 ? seconds : 0.0) + 1.0 + 2.0 * frame;
}

/* the game's ticks and levels brought up to now. A level begins:
   - when the time globals are set up after none ran (the first one seen
     too);
   - when a level's end and the next one's start both came between two
     looks (the game clears the globals' first byte at a level's end and
     sets every field up again at the next one's start, its tick count at
     0, so the byte can be clear for less than a look's time): the tick
     count goes back to no more than the ticks the game can have run since
     the last look;
   - when the game restores a state saved at a level's start (the play's
     start after an opening scene: the save made at the level's first
     ticks is restored when the opening ends): the tick count goes back to
     no more than a level's first PORT_SCRIPT_LEVEL_START_TICKS ticks and
     the ticks the game can have run since the last look.
   A tick count that grows adds to the ticks; one that goes back further
   (a later saved state restored) adds nothing and is written to the log.
   The lock is held. */
static void port_script_game_look(void)
{
	const unsigned char *globals = (const unsigned char *)(uintptr_t)port_script_game_time;
	long tick;
	double now = port_script_now();
	double since = port_script_last_look >= 0 ? now - port_script_last_look : 0.0;
	/* how the level seen now began: 0 not a new one, 1 the globals set up
	   after none ran, 2 the last level's end not seen, 3 a state saved at
	   the level's start restored */
	int began = 0;
	port_script_last_look = now;
	if (!globals || !*(const volatile unsigned char *)globals)
	{
		port_script_in_level = 0;
		port_script_game_seen = 1;
		return;
	}
#ifdef __APPLE__
	/* the game's long has 4 bytes; this one has 8 */
	tick = *(const volatile int *)(globals + PORT_SCRIPT_GAME_TICK);
#else
	tick = *(const volatile long *)(globals + PORT_SCRIPT_GAME_TICK);
#endif
	if (!port_script_in_level)
		began = 1;
	else if (tick < port_script_level_tick)
	{
		double within = port_script_ticks_within(globals, since);
		if ((double)tick <= within)
			began = 2;
		else if ((double)tick <= (double)PORT_SCRIPT_LEVEL_START_TICKS + within)
			began = 3;
		else
			fprintf(stderr, "port runtime: gamepad script: %.2f s: the game's tick count went back to %ld from %ld in "
				"%.3f s, past a level's first %d ticks: a saved state restored, not a new level (level %d goes on; "
				"%.0f ticks counted)\n", now, tick, port_script_level_tick, since, PORT_SCRIPT_LEVEL_START_TICKS,
				port_script_levels, port_script_ticks);
	}
	if (began)
	{
		long before = port_script_level_tick;
		/* the ticks of a new level so far count, but not those of a level
		   that ran before the script started */
		if (port_script_game_seen && tick > 0)
			port_script_ticks += (double)tick;
		port_script_in_level = 1;
		port_script_levels++;
		port_script_level_tick = tick;
		port_script_level_base = port_script_ticks - (double)tick;
		if (began == 2)
			fprintf(stderr, "port runtime: gamepad script: %.2f s: level %d began (the game's tick count back to %ld "
				"from %ld in %.3f s, no more than the game runs in that time: the last level's end not seen; "
				"%.0f ticks counted)\n", now, port_script_levels, tick, before, since, port_script_ticks);
		else if (began == 3)
			fprintf(stderr, "port runtime: gamepad script: %.2f s: level %d began (the game's tick count back to %ld "
				"from %ld in %.3f s, within a level's first %d ticks: a state saved at the level's start restored, "
				"the play's start after an opening; %.0f ticks counted)\n", now, port_script_levels, tick, before,
				since, PORT_SCRIPT_LEVEL_START_TICKS, port_script_ticks);
		else
			fprintf(stderr, "port runtime: gamepad script: %.2f s: level %d began (the game's tick count set up "
				"again; its tick %ld when seen, %.0f ticks counted)\n", now, port_script_levels, tick,
				port_script_ticks);
	}
	else if (tick > port_script_level_tick)
		port_script_ticks += (double)(tick - port_script_level_tick);
	port_script_level_tick = tick;
	port_script_game_seen = 1;
}

/* whether the script keeps count of the game's levels: it has a step timed
   on them or on the ticks, or more lines may come */
static int port_script_counts_game(const struct port_script *script)
{
	return script->game_steps > 0 || port_script_follow;
}

static short port_script_axis(double value)
{
	double scaled = value * 32767.0;
	return (short)(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

static void PORT_HOST_CALL port_script_before_read(int port);

/* a pad into its port: plugged in, with the call before its reads */
static void port_script_plug(int pad)
{
	port_gamepad_connect(pad);
	port_gamepad_port_calls(pad, port_script_before_read);
}

static void port_script_apply(struct port_script_state *state, const struct port_script_step *step)
{
	int button = step->action == PORT_SCRIPT_DOWN || step->action == PORT_SCRIPT_UP || step->action == PORT_SCRIPT_TAP;
	int analog = button ? port_script_buttons[step->button].analog : -1;
	unsigned short bit = button ? port_script_buttons[step->button].bit : 0;
	switch (step->action)
	{
	case PORT_SCRIPT_DOWN:
	case PORT_SCRIPT_TAP:
		if (analog >= 0)
			state->analog[analog] = (unsigned char)(step->x * 255.0 + 0.5);
		else if (step->x > 0)
			state->buttons |= bit;
		else
			state->buttons &= (unsigned short)~bit;
		break;
	case PORT_SCRIPT_UP:
		if (analog >= 0)
			state->analog[analog] = 0;
		else
			state->buttons &= (unsigned short)~bit;
		break;
	case PORT_SCRIPT_STICK:
		state->sticks[step->stick * 2] = port_script_axis(step->x);
		state->sticks[step->stick * 2 + 1] = port_script_axis(step->y);
		break;
	case PORT_SCRIPT_RELEASE:
		state->buttons = 0;
		memset(state->analog, 0, sizeof(state->analog));
		memset(state->sticks, 0, sizeof(state->sticks));
		break;
	case PORT_SCRIPT_UNPLUG:
		if (state->plugged)
			port_gamepad_disconnect(step->pad); /* also drops the call before a read */
		state->plugged = 0;
		break;
	case PORT_SCRIPT_PLUG:
		if (!state->plugged)
			port_script_plug(step->pad);
		state->plugged = 1;
		break;
	case PORT_SCRIPT_MARK:
	case PORT_SCRIPT_DROP:
	case PORT_SCRIPT_FOCUS:
		break;
	}
}

static void port_script_describe(const struct port_script_step *step, char *text, size_t size)
{
	char pad[16] = "";
	if (step->pad != PORT_SCRIPT_PORT)
		snprintf(pad, sizeof(pad), "pad %d: ", step->pad + 1);
	switch (step->action)
	{
	case PORT_SCRIPT_DOWN:
		if (port_script_buttons[step->button].analog >= 0 && step->x < 1)
			snprintf(text, size, "%s%s down %.2f", pad, port_script_buttons[step->button].name, step->x);
		else
			snprintf(text, size, "%s%s down", pad, port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_UP:
		snprintf(text, size, "%s%s up", pad, port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_TAP:
		snprintf(text, size, "%s%s tap (down for one read of the game)", pad, port_script_buttons[step->button].name);
		break;
	case PORT_SCRIPT_STICK:
		snprintf(text, size, "%s%s stick %.2f %.2f", pad, step->stick ? "right" : "left", step->x, step->y);
		break;
	case PORT_SCRIPT_RELEASE:
		snprintf(text, size, "%srelease", pad);
		break;
	case PORT_SCRIPT_UNPLUG:
		snprintf(text, size, "%sunplug", pad);
		break;
	case PORT_SCRIPT_PLUG:
		snprintf(text, size, "%splug", pad);
		break;
	case PORT_SCRIPT_MARK:
		snprintf(text, size, "%smark", pad);
		break;
	case PORT_SCRIPT_DROP:
		snprintf(text, size, "%sdrop", pad);
		break;
	case PORT_SCRIPT_FOCUS:
		snprintf(text, size, "%sfocus to row %d", pad, step->stick);
		break;
	}
}

static void port_script_send(int pad)
{
	const struct port_script_state *state = &port_script_pads[pad];
	if (state->plugged)
		port_gamepad_set_state(pad, state->buttons, state->analog, state->sticks[0], state->sticks[1],
			state->sticks[2], state->sticks[3]);
}

/* a pad's first step plugs it in, unless the step plugs or unplugs it
   itself; a port another source has plugged in already is shared, and the
   log says so. The lock is held. */
static void port_script_begin_pad(const struct port_script_step *step, double now)
{
	struct port_script_state *state = &port_script_pads[step->pad];
	if (state->begun)
		return;
	state->begun = 1;
	if (step->action == PORT_SCRIPT_PLUG || step->action == PORT_SCRIPT_UNPLUG)
		return;
	if (port_gamepad_connected(step->pad))
		fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): port %d has another source's gamepad "
			"(a window's, or one plugged in before the script started): pad %d shares it\n", now, step->line,
			step->pad + 1, step->pad + 1);
	else
		fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): pad %d plugged in (its first step)\n",
			now, step->line, step->pad + 1);
	port_script_plug(step->pad);
	state->plugged = 1;
}

/* a drop (the step at AT, being made): every step of its pad from a line
   before it that is not made yet is dropped, made with nothing done, but
   the release of a press whose press was made (it would leave the button
   down). Its text for the log. The lock is held. */
static void port_script_drop(struct port_script *script, int at, double now, char *text, size_t size)
{
	const struct port_script_step *drop = &script->steps[at];
	int i, count = 0, kept = 0, first_line = 0, last_line = 0;
	char pad[16] = "";
	for (i = port_script_first; i < at; i++)
	{
		struct port_script_step *step = &script->steps[i];
		const struct port_script_step *before = i > 0 ? &script->steps[i - 1] : NULL;
		if (step->made || step->pad != drop->pad)
			continue;
		if (step->action == PORT_SCRIPT_UP && before && before->line == step->line &&
			before->action == PORT_SCRIPT_DOWN && before->made && !before->dropped)
		{
			kept++;
			continue;
		}
		step->made = 1;
		step->dropped = 1;
		step->made_at[PORT_SCRIPT_SECONDS] = now;
		step->made_at[PORT_SCRIPT_READS] = (double)port_script_reads;
		step->made_at[PORT_SCRIPT_TICKS] = port_script_ticks;
		step->made_at[PORT_SCRIPT_LEVELS] = (double)port_script_levels;
		if (!count)
			first_line = step->line;
		last_line = step->line;
		count++;
	}
	if (drop->pad != PORT_SCRIPT_PORT)
		snprintf(pad, sizeof(pad), "pad %d: ", drop->pad + 1);
	if (!count)
		snprintf(text, size, "%sdrop (no step of the lines before it waits)%s", pad,
			kept ? "; a press's release kept" : "");
	else
		snprintf(text, size, "%sdrop (%d step%s not made yet dropped, of lines %d to %d)%s", pad, count,
			count == 1 ? "" : "s", first_line, last_line, kept ? "; a press's release kept" : "");
}

/* the steps whose time waited for a step just made get it (and the steps
   that wait on those, when on the same clock) */
static void port_script_resolve(struct port_script *script)
{
	int changed = 1, i;
	while (changed)
	{
		changed = 0;
		for (i = port_script_first; i < script->count; i++)
		{
			struct port_script_step *step = &script->steps[i];
			const struct port_script_step *a;
			if (step->resolved || step->wait)
				continue; /* (a waiting step: port_script_look_waiting) */
			a = &script->steps[step->anchor];
			if (a->resolved && a->clock == step->clock)
				step->at = a->at + step->offset;
			else if (a->made)
				step->at = a->made_at[step->clock] + step->offset;
			else
				continue;
			step->resolved = 1;
			changed = 1;
		}
	}
}

/* the first step of a clock still to be made whose time is known, by
   time and then the file's order; -1 when there is none */
static int port_script_next(const struct port_script *script, int clock)
{
	int i, best = -1;
	for (i = port_script_first; i < script->count; i++)
	{
		const struct port_script_step *step = &script->steps[i];
		if (step->made || !step->resolved || step->clock != clock)
			continue;
		if (best < 0 || step->at < script->steps[best].at)
			best = i;
	}
	return best;
}

/* whether a step still to be made waits on the game's reads, or on its
   ticks or levels (wanted: those clocks): timed on one of them, or its
   time not known yet */
static int port_script_waits_on(const struct port_script *script, int game)
{
	int i;
	for (i = port_script_first; i < script->count; i++)
	{
		const struct port_script_step *step = &script->steps[i];
		if (step->made)
			continue;
		if (!step->resolved)
			return 1;
		if (game ? step->clock == PORT_SCRIPT_TICKS || step->clock == PORT_SCRIPT_LEVELS :
			step->clock == PORT_SCRIPT_READS)
			return 1;
	}
	return 0;
}

/* whether what a waiting step wants is there */
static int port_script_is_there(const struct port_script_step *step, const struct port_script_front *front,
	long players)
{
	if (step->wait == PORT_SCRIPT_WAIT_PLAYERS)
		return players >= (long)step->wanted;
	return front->ready && front->screen == (int)step->wanted && (!step->row || front->row == step->row);
}

static void port_script_say_front(const struct port_script_front *front, char *text, size_t size)
{
	if (front->screen < 0)
		snprintf(text, size, "no screen is in front");
	else if (front->row)
		snprintf(text, size, "screen 0x%x is in front, its focus on row %d of %d%s", (unsigned)front->screen, front->row,
			front->rows, front->ready ? "" : ", opening or closing");
	else
		snprintf(text, size, "screen 0x%x is in front%s", (unsigned)front->screen,
			front->ready ? "" : ", opening or closing");
}

/* a screen of a maybe that did not come: its line's steps count as made */
static void port_script_pass_over(struct port_script *script, int at, double now, int screen)
{
	int line = script->steps[at].line;
	fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): passed over (screen 0x%x is there without its own)\n", now,
		line, (unsigned)screen);
	for (; at < script->count && script->steps[at].line == line; at++)
	{
		struct port_script_step *step = &script->steps[at];
		step->made = step->resolved = step->dropped = 1;
		step->made_at[PORT_SCRIPT_SECONDS] = now;
		step->made_at[PORT_SCRIPT_READS] = (double)port_script_reads;
		step->made_at[PORT_SCRIPT_TICKS] = port_script_ticks;
		step->made_at[PORT_SCRIPT_LEVELS] = (double)port_script_levels;
	}
}

/* The steps that wait for a screen or for players, just before a read of
   the first pad: one whose line before is made, and that finds what it
   wants, gets this read for its time. The lock is held. */
static void port_script_look_waiting(struct port_script *script)
{
	struct port_script_front front;
	int i, k, looked = 0;
	long players = 0;
	double now = port_script_now();
	for (i = port_script_first; i < script->count; i++)
	{
		struct port_script_step *step = &script->steps[i];
		char text[128];
		if (!step->wait || step->made || step->resolved || (step->anchor >= 0 && !script->steps[step->anchor].made))
			continue;
		if (!looked)
		{
			if (port_gamepad_film_shown())
				return; /* the buttons are the film's */
			port_script_look_front(&front);
			players = port_script_players();
			looked = 1;
		}
		if (port_script_is_there(step, &front, players))
		{
			step->at = (double)port_script_reads;
			step->resolved = 1;
			continue;
		}
		for (k = i + 1; step->maybe && k < script->count; k++)
			if (script->steps[k].wait == PORT_SCRIPT_WAIT_SCREEN && !script->steps[k].maybe)
			{
				if (front.ready && front.screen == (int)script->steps[k].wanted)
					port_script_pass_over(script, i, now, front.screen);
				break;
			}
		if (step->made)
		{
			i = port_script_first - 1; /* the next one waits for its own now */
			continue;
		}
		if (step->waits_since <= 0)
			step->waits_since = now;
		if (now - step->waits_since < PORT_SCRIPT_WAIT_TOLD * (step->told + 1))
			continue;
		step->told++;
		port_script_say_front(&front, text, sizeof(text));
		if (step->wait == PORT_SCRIPT_WAIT_PLAYERS)
			fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): still waits for %u players (%ld are there; %s)\n",
				now, step->line, step->wanted, players, text);
		else if (step->row)
			fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): still waits for row %d of screen 0x%x (%s)\n", now,
				step->line, step->row, step->wanted, text);
		else
			fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): still waits for screen 0x%x (%s)\n", now,
				step->line, step->wanted, text);
	}
}

/* a clock's count now */
static double port_script_clock_now(int clock, double seconds)
{
	switch (clock)
	{
	case PORT_SCRIPT_SECONDS:
		return seconds;
	case PORT_SCRIPT_READS:
		return (double)port_script_reads;
	case PORT_SCRIPT_TICKS:
		return port_script_ticks;
	default:
		return (double)port_script_levels;
	}
}

/* the steps of one clock that are due (seconds: their time has come;
   reads: the game has read the first pad that many times, only just
   before its read; ticks and levels: the game has run that many, as last
   looked), a time's steps together as one state. The lock is held. */
static void port_script_make_due(struct port_script *script, int clock, int before_read)
{
	for (;;)
	{
		int next = port_script_next(script, clock), i, pad, waits = 0;
		double at, now = port_script_now();
		unsigned changed = 0;
		if (next < 0)
			return;
		at = script->steps[next].at;
		if (clock == PORT_SCRIPT_READS ? !before_read || (double)port_script_reads < at :
			port_script_clock_now(clock, now) < at)
			return;
		/* a tap waits for the last one on its pad to be pressed, released
		   and read */
		for (i = next; i < script->count; i++)
		{
			const struct port_script_step *step = &script->steps[i];
			if (!step->made && step->resolved && step->clock == clock && step->at == at &&
				step->action == PORT_SCRIPT_TAP &&
				(port_script_taps_down[step->pad] || port_script_release_unread[step->pad]))
				waits = 1;
		}
		if (waits)
			return;
		for (i = next; i < script->count; i++)
		{
			struct port_script_step *step = &script->steps[i];
			char what[160];
			int b;
			if (step->made || !step->resolved || step->clock != clock || step->at != at)
				continue;
			pad = step->pad;
			if (step->action != PORT_SCRIPT_MARK && port_script_focus.line && port_script_focus.pad == pad)
				port_script_focus.line = 0; /* the pad does something else now */
			if (step->action == PORT_SCRIPT_DROP)
				/* the pad itself untouched: not plugged in, nothing sent */
				port_script_drop(script, i, now, what, sizeof(what));
			else
			{
				port_script_begin_pad(step, now);
				port_script_apply(&port_script_pads[pad], step);
				port_script_describe(step, what, sizeof(what));
				changed |= 1u << pad;
			}
			if (step->action == PORT_SCRIPT_FOCUS)
			{
				port_script_focus.line = step->line;
				port_script_focus.pad = pad;
				port_script_focus.row = step->stick;
				port_script_focus.screen = -1; /* the one in front at the next look */
			}
			if (step->wait == PORT_SCRIPT_WAIT_SCREEN)
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d, read %lu, screen 0x%x): %s\n", now, step->line,
					port_script_reads + 1, step->wanted, what);
			else if (step->wait == PORT_SCRIPT_WAIT_PLAYERS)
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d, read %lu, %u players): %s\n", now, step->line,
					port_script_reads + 1, step->wanted, what);
			else if (clock == PORT_SCRIPT_READS)
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d, read %lu): %s\n", now, step->line,
					port_script_reads + 1, what);
			else if (clock == PORT_SCRIPT_TICKS)
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d, tick %ld of level %d): %s\n", now,
					step->line, port_script_level_tick, port_script_levels, what);
			else if (clock == PORT_SCRIPT_LEVELS)
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d, level %d, its tick %ld): %s\n", now,
					step->line, port_script_levels, port_script_level_tick, what);
			else
				fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s\n", now, step->line, what);
			step->made = 1;
			step->made_at[PORT_SCRIPT_SECONDS] = now;
			step->made_at[PORT_SCRIPT_READS] = (double)port_script_reads;
			step->made_at[PORT_SCRIPT_TICKS] = clock == PORT_SCRIPT_LEVELS ? port_script_level_base : port_script_ticks;
			step->made_at[PORT_SCRIPT_LEVELS] = (double)port_script_levels;
			/* an up or a release of a tapped button ends its tap */
			if (step->action == PORT_SCRIPT_TAP && !port_script_tapped[pad][step->button])
			{
				port_script_tapped[pad][step->button] = step->line;
				port_script_taps_down[pad]++;
			}
			else if ((step->action == PORT_SCRIPT_UP && port_script_tapped[pad][step->button]) ||
				step->action == PORT_SCRIPT_RELEASE)
				for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
					if (port_script_tapped[pad][b] && (step->action == PORT_SCRIPT_RELEASE || b == step->button))
					{
						port_script_tapped[pad][b] = 0;
						port_script_taps_down[pad]--;
					}
		}
		while (port_script_first < script->count && script->steps[port_script_first].made)
			port_script_first++;
		port_script_resolve(script);
		for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
			if (changed & (1u << pad))
				port_script_send(pad);
	}
}

/* every clock's due steps, the game's looked at first when the script
   counts it; the reads' only just before a read of the first pad. The lock
   is held. */
static void port_script_make_all_due(struct port_script *script, int first_pad_read)
{
	if (port_script_counts_game(script))
		port_script_game_look();
	port_script_make_due(script, PORT_SCRIPT_SECONDS, first_pad_read);
	port_script_make_due(script, PORT_SCRIPT_READS, first_pad_read);
	port_script_make_due(script, PORT_SCRIPT_LEVELS, first_pad_read);
	port_script_make_due(script, PORT_SCRIPT_TICKS, first_pad_read);
}

/* the taps' part of each look: a tap's button goes up once the game has
   read its pad's state with it down, and its release is what the game must
   read next. The lock is held. */
static void port_script_taps(void)
{
	int pad, b;
	for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
	{
		if (port_script_taps_down[pad] && port_gamepad_state_read(pad))
		{
			for (b = 0; b < PORT_SCRIPT_BUTTONS; b++)
			{
				struct port_script_step up;
				if (!port_script_tapped[pad][b])
					continue;
				memset(&up, 0, sizeof(up));
				up.action = PORT_SCRIPT_UP;
				up.pad = pad;
				up.button = b;
				port_script_apply(&port_script_pads[pad], &up);
				if (pad != PORT_SCRIPT_PORT)
					fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): pad %d: %s up (read by the game)\n",
						port_script_now(), port_script_tapped[pad][b], pad + 1, port_script_buttons[b].name);
				else
					fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): %s up (read by the game)\n",
						port_script_now(), port_script_tapped[pad][b], port_script_buttons[b].name);
				port_script_tapped[pad][b] = 0;
			}
			port_script_taps_down[pad] = 0;
			port_script_release_unread[pad] = 1;
			port_script_send(pad);
		}
		else if (port_script_release_unread[pad] && port_gamepad_state_read(pad))
			port_script_release_unread[pad] = 0;
	}
}

static int port_script_any_tap_waits(void)
{
	int pad;
	for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
		if (port_script_taps_down[pad] || port_script_release_unread[pad])
			return 1;
	return 0;
}

static int port_script_any_tap_down(void)
{
	int pad;
	for (pad = 0; pad < PORT_SCRIPT_PADS; pad++)
		if (port_script_taps_down[pad])
			return 1;
	return 0;
}

/* a focus step's order, just before a read of the first pad: one tap of the
   direction pad towards its row, when the last tap is over and the screen
   takes buttons. A row that is not there yet is waited for. The lock is
   held. */
static void port_script_move_focus(void)
{
	struct port_script_front front;
	struct port_script_step tap;
	int pad = port_script_focus.pad;
	if (!port_script_focus.line || port_script_taps_down[pad] || port_script_release_unread[pad] ||
		port_gamepad_film_shown())
		return;
	port_script_look_front(&front);
	if (!front.ready)
		return;
	if (port_script_focus.screen == -1)
		port_script_focus.screen = front.screen;
	if (front.screen != port_script_focus.screen)
	{
		port_script_focus.line = 0;
		return;
	}
	if (!front.row || front.row == port_script_focus.row || port_script_focus.row > front.rows)
		return;
	memset(&tap, 0, sizeof(tap));
	tap.action = PORT_SCRIPT_TAP;
	tap.pad = pad;
	tap.x = 1.0;
	tap.button = port_script_button(front.row < port_script_focus.row ? "dpad-down" : "dpad-up");
	port_script_apply(&port_script_pads[pad], &tap);
	port_script_tapped[pad][tap.button] = port_script_focus.line;
	port_script_taps_down[pad]++;
	port_script_send(pad);
	fprintf(stderr, "port runtime: gamepad script: %.2f s (line %d): the focus is on row %d of %d: %s tap\n", port_script_now(),
		port_script_focus.line, front.row, front.rows, port_script_buttons[tap.button].name);
}

/* the runtime's call before each of the game's reads of a scripted pad's
   port (port_gamepad_port_calls), on the game's thread: a tap read once
   goes up before this read, and the steps due by now, those timed in
   reads among them before a read of the first pad, are made so this read
   sees them */
static void PORT_HOST_CALL port_script_before_read(int port)
{
	pthread_mutex_lock(&port_script_lock);
	port_script_taps();
	if (port == PORT_SCRIPT_PORT)
		port_script_look_waiting(&port_script_running);
	port_script_make_all_due(&port_script_running, port == PORT_SCRIPT_PORT);
	if (port == PORT_SCRIPT_PORT)
	{
		port_script_move_focus();
		port_script_reads++;
	}
	pthread_mutex_unlock(&port_script_lock);
}

static void *port_script_thread(void *unused)
{
	struct port_script *script = &port_script_running;
	double next_follow = 0;
	(void)unused;
	port_host_fault_stack(); /* a stack overflow here is reported too */
	for (;;)
	{
		double now, wake;
		int next, ended;
		char *added = NULL;
		long added_size = 0;
		/* a followed file's bytes since the last whole line, read before
		   the lock is taken (the game's reads take it too) */
		if (port_script_follow && port_script_now() >= next_follow)
			added = port_script_load(port_script_path, port_script_offset, &added_size, 0);
		pthread_mutex_lock(&port_script_lock);
		now = port_script_now();
		if (added)
		{
			/* the lines added since: a now counts from this moment, and
			   so does a +TIME on the first of them */
			int before = script->count, i;
			long used = 0;
			if (port_script_counts_game(script))
				port_script_game_look();
			script->previous = -1;
			for (i = 0; i < PORT_SCRIPT_CLOCKS; i++)
				script->base[i] = port_script_clock_now(i, now);
			port_script_take_text(script, port_script_path, added, added_size, &used, &port_script_lines, 1);
			port_script_offset += used;
			__atomic_store_n(&port_script_owned, 1u << PORT_SCRIPT_PORT | script->pads, __ATOMIC_RELEASE);
			if (script->count > before)
				fprintf(stderr, "port runtime: gamepad script: %.2f s: %d more steps read (up to line %d)\n", now,
					script->count - before, port_script_lines);
			free(added);
		}
		if (port_script_follow && now >= next_follow)
			next_follow = now + PORT_SCRIPT_FOLLOW_POLL;
		port_script_taps();
		port_script_make_all_due(script, 0);
		/* when to look again: at the next step in seconds (soon when it is
		   due but waits for a tap before it); every 2 ms while a tap waits
		   for the game's read, every 10 ms while a step waits on the reads
		   (one in reads, or one whose time comes when another is made: the
		   game's call before a read makes those, so this is only the
		   thread's own look) or on the game's ticks or levels, and every
		   50 ms to count the levels for a step that comes later */
		next = port_script_next(script, PORT_SCRIPT_SECONDS);
		now = port_script_now();
		wake = next >= 0 ? script->steps[next].at : now + 3600.0;
		if (wake <= now || port_script_any_tap_waits())
			wake = wake > now && wake < now + PORT_SCRIPT_POLL ? wake : now + PORT_SCRIPT_POLL;
		else
		{
			if (port_script_waits_on(script, 0) && wake > now + PORT_SCRIPT_READS_POLL)
				wake = now + PORT_SCRIPT_READS_POLL;
			if (port_script_counts_game(script))
			{
				double poll = port_script_waits_on(script, 1) ? PORT_SCRIPT_GAME_POLL : PORT_SCRIPT_LEVELS_POLL;
				if (wake > now + poll)
					wake = now + poll;
			}
		}
		if (port_script_follow && wake > next_follow)
			wake = next_follow;
		ended = !port_script_follow && port_script_first >= script->count && !port_script_any_tap_down();
		pthread_mutex_unlock(&port_script_lock);
		if (ended)
			break;
		port_script_sleep_until(wake);
	}
	fprintf(stderr, "port runtime: gamepad script: %.2f s: the script ended (%d steps); the gamepad stays %s\n",
		port_script_now(), script->count, port_script_pads[PORT_SCRIPT_PORT].plugged ? "plugged in" : "out");
	return NULL;
}

static pthread_once_t port_script_once = PTHREAD_ONCE_INIT;

static void port_script_start_once(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	int lines, pad;
	char others[16];
	const char *follow = port_setting("HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW");
	/* a copy of the file's name: the thread reads the file again by it,
	   and host code may change the environment while the game runs (on
	   Windows that frees the old value) */
	const char *asked = getenv("HALO2_PORT_GAMEPAD_SCRIPT");
	size_t length = asked ? strlen(asked) + 1 : 0;
	char *copy = length ? (char *)malloc(length) : NULL;
	if (!copy)
	{
		__atomic_store_n(&port_script_started_port, -1, __ATOMIC_RELEASE);
		return;
	}
	memcpy(copy, asked, length);
	port_script_path = copy;
	clock_gettime(CLOCK_MONOTONIC, &port_script_start_time);
	port_script_follow = follow && *follow && strcmp(follow, "0") != 0;
	pthread_mutex_lock(&port_script_lock);
	/* a followed file's last line without its end of line waits for it */
	lines = port_script_read(port_script_path, &port_script_running, port_script_follow, &port_script_offset,
		&port_script_lines, 0);
	if (lines < 0)
	{
		free(copy);
		port_script_path = NULL;
		__atomic_store_n(&port_script_started_port, -1, __ATOMIC_RELEASE);
		pthread_mutex_unlock(&port_script_lock);
		return;
	}
	__atomic_store_n(&port_script_owned, 1u << PORT_SCRIPT_PORT | port_script_running.pads, __ATOMIC_RELAXED);
	__atomic_store_n(&port_script_started_port, PORT_SCRIPT_PORT, __ATOMIC_RELEASE);
	memset(port_script_pads, 0, sizeof(port_script_pads));
	port_script_pads[PORT_SCRIPT_PORT].plugged = 1;
	port_script_pads[PORT_SCRIPT_PORT].begun = 1;
	for (pad = 1, others[0] = 0; pad < PORT_SCRIPT_PADS; pad++)
		if (port_script_running.pads & (1u << pad))
			snprintf(others + strlen(others), sizeof(others) - strlen(others), "%s%d", others[0] ? ", " : "", pad + 1);
	fprintf(stderr, "port runtime: gamepad script: %s: %d lines, %d steps; a gamepad in the first port%s%s%s%s\n",
		port_script_path, lines, port_script_running.count, others[0] ? "; pads " : "", others,
		others[0] ? " at their first steps" : "", port_script_follow ? "; the file is followed" : "");
	port_script_plug(PORT_SCRIPT_PORT);
	if (port_script_counts_game(&port_script_running))
		port_script_game_look();
	pthread_mutex_unlock(&port_script_lock);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&thread, &attributes, port_script_thread, NULL) != 0)
		fprintf(stderr, "port runtime: gamepad script: no thread for it; only the steps timed in reads are made\n");
	pthread_attr_destroy(&attributes);
}

int PORT_HOST_CALL port_gamepad_script_port(void)
{
	const char *path;
	FILE *file;
	int started = __atomic_load_n(&port_script_started_port, __ATOMIC_ACQUIRE);
	if (started != PORT_SCRIPT_NOT_STARTED)
		return started;
	/* before the start: the file tested as the script's read opens it */
	path = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	file = path && *path ? fopen(path, "rb") : NULL;
	if (!file)
		return -1;
	fclose(file);
	return PORT_SCRIPT_PORT;
}

unsigned port_gamepad_script_ports(void)
{
	const char *path;
	struct port_script script;
	long used;
	int line;
	unsigned ports;
	int started = __atomic_load_n(&port_script_started_port, __ATOMIC_ACQUIRE);
	if (started != PORT_SCRIPT_NOT_STARTED)
		return started < 0 ? 0 : __atomic_load_n(&port_script_owned, __ATOMIC_ACQUIRE);
	/* before the start: the first port while the file can be opened (as
	   port_gamepad_script_port), and each pad its lines name, read
	   quietly (the start reports the lines it cannot read) */
	path = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	if (!path || !*path || port_script_read(path, &script, 0, &used, &line, 1) < 0)
		return 0;
	ports = 1u << PORT_SCRIPT_PORT | script.pads;
	free(script.steps);
	return ports;
}

int port_gamepad_script_start(void)
{
	const char *path = port_setting("HALO2_PORT_GAMEPAD_SCRIPT");
	if (!path || !*path)
		return 0;
	pthread_once(&port_script_once, port_script_start_once);
	return 1;
}

int PORT_HOST_CALL port_gamepad_script_check(const char *path)
{
	struct port_script script;
	long used;
	int line;
	int lines = port_script_read(path, &script, 0, &used, &line, 0);
	free(script.steps);
	return lines < 0 ? -1 : script.count;
}
