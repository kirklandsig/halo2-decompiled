/* port/runtime/gamepad_reports.c: gamepads on Windows that its gamepad
   library (gamepad_windows.c) does not present and that the port reads as what
   they are to Windows: devices that describe their own reports. What a report
   of a kind of pad says and what its motors want is in a file for each kind,
   gamepad_playstation.c and gamepad_nintendo.c; this one has what they share.
   This file builds only on Windows. On Linux the kernel's drivers turn
   these pads into event devices (gamepad_evdev.c).

   Start at port_report_pads_search to see how a pad gets a reader.
   Follow port_report_thread for input and port_report_pads_send for output.
   Each Joy-Con has its own reader. port_report_join combines the two
   halves into one gamepad before the game sees it.

   How one is read. The system's list of input devices has the pad's path
   (port_host_other_gamepads, host_windows.h). The path opens like a file,
   and each read of it waits for the pad's next report. A thread for each pad
   waits in the read, so a change is in the pad's port the moment the pad has
   told of it.

   How one is written to. What a pad is sent goes through a second opening of
   it, for writing: a write through the one that waits in a read would wait
   for the read. One thread sends to every pad and looks for new ones, so no
   report is waited for there: the system is given it and says later what became
   of it, and a pad that is still busy with one gets no other. (A pad without a
   cable that goes out of reach keeps a report for seconds, and the other
   players' motors would run on for as long.) At the program's end each
   report gets a tenth of a second, and on closing a pad a second.

   A pad takes a port at its first report that can be read, not when it is
   found: a program may have put it into a mode in which it reports in a
   form that cannot be read, a wireless adapter is there without its pad, and
   a pad that says nothing must not be a player.

   The same pad twice. A program that shows such a pad to Windows as an Xbox
   pad leaves the pad itself in the list, unless it hides it. One pad would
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

#include "host_windows_calls.h"
#include "monotonic.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "gamepad_reports.h"
#include "host_settings.h"

#define PORT_REPORT_PADS 8           /* four that play, each in two halves */
#define PORT_REPORT_UNREAD 500       /* reports in another form before a word about it */
#define PORT_REPORT_FINE 0x00110000l /* the library's word for "done" */
#define PORT_REPORT_BEFORE_MS 40     /* a copy seen before its press, by a busy PC */
#define PORT_REPORT_AFTER_MS 150     /* how long to wait after a press before deciding */
#define PORT_REPORT_SPREAD_MS 60     /* how far a copy's distances may differ */
#define PORT_REPORT_SHARED_LEAST 12  /* so many shared presses in a row, */
#define PORT_REPORT_PUSHED_LEAST 4   /* and so many of them with a stick pushed: the same pad */
#define PORT_REPORT_PUSHED 12000     /* pushed: past the quarter by which the two may differ */
#define PORT_HID_GENERIC_DESKTOP 1  /* usage page for axes and the direction pad */
#define PORT_HID_BUTTON 9           /* usage page for numbered buttons */
#define PORT_SHARE_READ_WRITE 3ul   /* other programs may read and write the pad */
#define PORT_REPORT_LATER 0x40000000ul /* opened so that a write does not wait, */
#define PORT_REPORT_PENDING 997      /* the system's error for a write that goes on, */
#define PORT_REPORT_GOES_ON 0x103ul  /* and what its record has until the end; then 0, or why not */
#define PORT_REPORT_LAST_MS 100      /* how long the last reports are waited for */
#define PORT_REPORT_LONGEST_MS 2000  /* after this long, ask to take the report back */
#define PORT_REPORT_SILENT_MS 2000   /* so long without a report from one that has many a second: it is gone */

/* ---- the system's calls, found by name ---- */

/* what the library says of a device's reports: 32 numbers, of which the
   third is the longest input report's length in bytes and the fourth the
   longest output report's */
typedef unsigned short port_report_sizes[32];

static struct
{
	int asked, ready;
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

/* a call of LIBRARY's (a test's stand-in), or else of the system's */
static void *port_report_call(void *library, void *system, const char *name)
{
	void *call = library ? port_host_dlsym(library, name) : NULL;
	return call || !system ? call : port_host_dlsym(system, name);
}

static int port_report_load(void *library)
{
	void *reports, *kernel;
	if (port_report_calls.asked)
		return port_report_calls.ready;
	port_report_calls.asked = 1;
	reports = port_host_dlopen("hid.dll", RTLD_NOW);
	kernel = port_host_dlopen("kernel32.dll", RTLD_NOW);
	*(void **)&port_report_calls.describe = port_report_call(library, reports, "HidD_GetPreparsedData");
	*(void **)&port_report_calls.forget = port_report_call(library, reports, "HidD_FreePreparsedData");
	*(void **)&port_report_calls.sizes = port_report_call(library, reports, "HidP_GetCaps");
	*(void **)&port_report_calls.value = port_report_call(library, reports, "HidP_GetUsageValue");
	*(void **)&port_report_calls.buttons = port_report_call(library, reports, "HidP_GetUsages");
	*(void **)&port_report_calls.open = port_report_call(library, kernel, "CreateFileW");
	*(void **)&port_report_calls.read = port_report_call(library, kernel, "ReadFile");
	*(void **)&port_report_calls.write = port_report_call(library, kernel, "WriteFile");
	*(void **)&port_report_calls.cancel = port_report_call(library, kernel, "CancelIoEx");
	*(void **)&port_report_calls.close = port_report_call(library, kernel, "CloseHandle");
	port_report_calls.ready = port_report_calls.describe && port_report_calls.forget && port_report_calls.sizes &&
		port_report_calls.value && port_report_calls.buttons && port_report_calls.open && port_report_calls.read &&
		port_report_calls.close;
	return port_report_calls.ready;
}

/* ---- the pads ---- */

static struct port_report_pad port_report_pads[PORT_REPORT_PADS]; /* (one with no name yet was never used) */
static int port_report_beside; /* a gamepad of the library plays, */
static long long port_report_newest; /* and when the last one came */
/* taken before the runtime's own locks, and never with gamepad_windows.c's */
static pthread_mutex_t port_report_lock = PTHREAD_MUTEX_INITIALIZER;
/* one sender at a time; taken before the lock above */
static pthread_mutex_t port_report_send_lock = PTHREAD_MUTEX_INITIALIZER;

static const struct port_report_kind *port_report_kind_of(unsigned long model)
{
	switch (port_host_report_pad(model))
	{
	case PORT_HOST_PAD_PLAYSTATION: return &port_playstation_kind;
	case PORT_HOST_PAD_SWITCH: return &port_switch_kind;
	case PORT_HOST_PAD_JOY_CON: return &port_joy_con_kind;
	default: return NULL;
	}
}

/* ---- what the kinds' files call ---- */

int port_report_value(const struct port_report_pad *pad, const void *report, unsigned short use, unsigned long *value)
{
	*value = 0;
	return port_report_calls.value(0, PORT_HID_GENERIC_DESKTOP, 0, use, value, pad->preparsed_data,
		report, pad->length) == PORT_REPORT_FINE;
}

int port_report_buttons(const struct port_report_pad *pad, const void *report, unsigned short *pressed, unsigned long *count)
{
	return port_report_calls.buttons(0, PORT_HID_BUTTON, 0, pressed, count, pad->preparsed_data,
		report, pad->length) == PORT_REPORT_FINE;
}

void port_report_places(const struct port_report_pad *pad, unsigned places, unsigned direction, struct port_report_state *state)
{
	static const unsigned char ways[8] = {PORT_PAD_UP, PORT_PAD_UP | PORT_PAD_RIGHT, PORT_PAD_RIGHT, PORT_PAD_DOWN | PORT_PAD_RIGHT,
		PORT_PAD_DOWN, PORT_PAD_DOWN | PORT_PAD_LEFT, PORT_PAD_LEFT, PORT_PAD_UP | PORT_PAD_LEFT};
	const struct { unsigned short place; unsigned char index; } analog[6] = {{PORT_PLACE_SOUTH, PORT_ANALOG_A}, {PORT_PLACE_EAST, PORT_ANALOG_B},
		{PORT_PLACE_WEST, pad->swap_xy ? PORT_ANALOG_Y : PORT_ANALOG_X}, {PORT_PLACE_NORTH, pad->swap_xy ? PORT_ANALOG_X : PORT_ANALOG_Y},
		{PORT_PLACE_LEFT_BUMPER, PORT_ANALOG_WHITE}, {PORT_PLACE_RIGHT_BUMPER, PORT_ANALOG_BLACK}};
	int i;
	memset(state, 0, sizeof(*state));
	for (i = 0; i < 6; i++)
		state->analog[analog[i].index] = places & analog[i].place ? 0xff : 0;
	state->buttons = (unsigned short)((direction < 8 ? ways[direction] : 0) | (places & PORT_PLACE_BACK ? PORT_PAD_BACK : 0) |
		(places & PORT_PLACE_START ? PORT_PAD_START : 0) | (places & PORT_PLACE_LEFT_STICK ? PORT_PAD_LEFT_THUMB : 0) |
		(places & PORT_PLACE_RIGHT_STICK ? PORT_PAD_RIGHT_THUMB : 0));
}

/* ---- one pad shown twice ---- */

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

/* Clear the press under comparison, the last button state and the run
   of matching presses. Keep the total press count for this table slot. */
static void port_report_forget_presses(struct port_report_pad *pad)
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

/* looks whether a gamepad of the library shares this pad's presses; 1 when
   it has shown itself to be this one */
static int port_report_compare(struct port_report_pad *pad, const struct port_report_state *state)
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

/* the pad gives its port to the gamepad of the library that it is */
static void port_report_give_way(struct port_report_pad *pad)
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

/* Send the pad's state to the game when it gets a port or its state
   changes. If it has no port, try to claim one only when the duplicate
   check allows it. Send nothing if it still has no port. */
static void port_report_publish(struct port_report_pad *pad, const struct port_report_state *state)
{
	int came = 0, out = 0, may_play;
	pthread_mutex_lock(&port_report_lock);
	may_play = !port_report_beside || __atomic_load_n(&pad->apart, __ATOMIC_RELAXED) ||
		(pad->last_port >= 0 && port_report_newest <= pad->gone);
	if (pad->port < 0 && !may_play && !pad->told_out)
		out = pad->told_out = 1;
	if (pad->port < 0 && may_play)
	{
		pad->port = port_gamepad_claim_port(pad->last_port);
		if (pad->port < 0)
			pad->port = port_gamepad_claim();
		if (pad->port >= 0)
		{
			pad->last_port = pad->port;
			port_gamepad_device(pad->port);
			came = 1;
		}
	}
	if (pad->port >= 0 && (came || memcmp(state, &pad->last, sizeof(*state)) != 0))
	{
		pad->last = *state;
		port_gamepad_set_state(pad->port, state->buttons, state->analog, state->stick[0], state->stick[1], state->stick[2],
			state->stick[3]);
	}
	if (came && pad->other_half)
		fprintf(stderr, "port runtime: gamepads: the two halves of a gamepad (%04lx:%04lx and %04lx:%04lx) play in port %d\n",
			pad->model >> 16, pad->model & 0xffff, pad->other_half->model >> 16, pad->other_half->model & 0xffff, pad->port + 1);
	else if (came)
		fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) plays in port %d\n", pad->kind->name, pad->model >> 16,
			pad->model & 0xffff, pad->port + 1);
	pthread_mutex_unlock(&port_report_lock);
	if (out)
		fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) is there beside an Xbox pad. It may be the same "
			"one, shown to Windows twice. If it is another, press a button on it, and it plays.\n", pad->kind->name,
			pad->model >> 16, pad->model & 0xffff);
}

/* a pad out of its port, if it has one; the lock held */
static void port_report_leaves(struct port_report_pad *pad)
{
	if (pad->port < 0)
		return;
	port_gamepad_disconnect(pad->port);
	pad->port = -1;
	pad->gone = port_monotonic_ms();
}

/* ---- a gamepad in two halves ----

   Each of Nintendo's Joy-Con is a device of its own, with a thread of its
   own, and the game needs both sticks. So a left and a right half play as one
   gamepad. New halves pair in order, returning halves with their last
   partners. A half alone waits, in no port. The left one's record has
   the port and the presses that are looked at. When a half goes, the game
   sees its gamepad go, and the other half waits again. */

/* Decoding and handing on a report is one turn. A timeout must not clear
   the measures of a stick or part two halves in the middle of it. Taken before
   the locks of the table and of gamepad_windows.c. Which halves belong
   together is changed with the table's lock held as well, so either is enough
   to read it */
static pthread_mutex_t port_report_turn_lock = PTHREAD_MUTEX_INITIALIZER;

/* the record that has a pad's port */
static struct port_report_pad *port_report_front(struct port_report_pad *pad)
{
	return pad->half == PORT_REPORT_RIGHT_HALF && pad->other_half ? pad->other_half : pad;
}

static void port_report_tell_half(const struct port_report_pad *pad, int waits_for_another)
{
	const int left = pad->half == PORT_REPORT_LEFT_HALF;
	fprintf(stderr, "port runtime: gamepads: the %s half of a gamepad is there (%04lx:%04lx). It plays once the %s one is there too.%s\n",
		left ? "left" : "right", pad->model >> 16, pad->model & 0xffff, left ? "right" : "left",
		waits_for_another ? " To join halves that played with others, hold L and R on them at once." : "");
}

/* A path has one partner at most. Forget both ends when a place in
   the table changes hands or a half takes a new partner. Table locked. */
static void port_report_forget_half(struct port_report_pad *pad)
{
	if (pad->last_half)
		pad->last_half->last_half = NULL;
	pad->last_half = NULL;
}

static int port_report_bumper(const struct port_report_pad *pad)
{
	return pad->share.analog[pad->half == PORT_REPORT_LEFT_HALF ? PORT_ANALOG_WHITE : PORT_ANALOG_BLACK] != 0;
}

/* As on Linux, prefer the old pair, then a spare. Two with other
   partners wait unless the player holds both bumpers. */
static void port_report_match(struct port_report_pad *pad)
{
	const int is_new = pad->half == PORT_REPORT_WHOLE;
	struct port_report_pad *other, *best = NULL;
	int waits = 0;
	pthread_mutex_lock(&port_report_lock);
	if (is_new)
		pad->half = pad->kind->half(pad);
	for (other = port_report_pads; other < port_report_pads + PORT_REPORT_PADS; other++)
	{
		if (other->half == PORT_REPORT_WHOLE || other->half == pad->half || other->other_half)
			continue;
		if (other == pad->last_half)
		{
			best = other;
			break;
		}
		if (pad->last_half && other->last_half && !(port_report_bumper(pad) && port_report_bumper(other)))
			waits = 1;
		else if (!best || (best->last_half && !other->last_half))
			best = other;
	}
	if (best)
	{
		port_report_forget_half(pad);
		port_report_forget_half(best);
		pad->other_half = pad->last_half = best;
		best->other_half = best->last_half = pad;
	}
	pthread_mutex_unlock(&port_report_lock);
	if (is_new && !best)
		port_report_tell_half(pad, waits);
}

/* Save this half's input and try to pair it if it is alone. Return NULL
   if it still has no partner. Otherwise combine both halves in STATE and
   return the record that holds their port. Each control belongs to just
   one half, so a bitwise OR combines their values. */
static struct port_report_pad *port_report_join(struct port_report_pad *pad, struct port_report_state *state)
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

/* Process a decoded state with the turn lock held. Join the halves
   first if needed. Once the pad is complete, check for a duplicate,
   give up the port to a matching library pad and try to publish the state. */
static void port_report_take(struct port_report_pad *pad, struct port_report_state *state)
{
	struct port_report_pad *front = pad->kind->half ? port_report_join(pad, state) : pad;
	if (front)
	{
		if (port_report_compare(front, state))
			port_report_give_way(front);
		port_report_publish(front, state);
	}
}

/* a pad out of its port, and a half apart from its other one. CLOSED: it was
   pulled out or switched off, and its place in the table is free. The turn lock held */
static void port_report_out(struct port_report_pad *pad, int closed)
{
	struct port_report_pad *front, *other;
	pthread_mutex_lock(&port_report_lock);
	front = port_report_front(pad);
	port_report_leaves(front);
	port_report_forget_presses(front);
	other = pad->other_half;
	if (other)
	{
		other->other_half = pad->other_half = NULL;
		port_report_tell_half(other, 0);
	}
	pad->half = PORT_REPORT_WHOLE;
	if (closed)
		pad->open = 0;
	pthread_mutex_unlock(&port_report_lock);
}

/* whether a pad with steady reports has stopped sending them: it is out of
   reach, its battery is empty, or a half was taken out of the grip. The system
   can take long to say so, and the game would go on with the last state. So
   the pad leaves its port, is sent nothing, and has the port again with its
   next report. The sending and turn locks held */
static int port_report_is_silent(struct port_report_pad *pad, long long now)
{
	const unsigned heard = pad->heard;
	const int was = pad->silent, stood_still = now - pad->looked_at > PORT_REPORT_SILENT_MS / 2;
	pad->looked_at = now;
	/* (the whole program did, as when the PC slept: the pad gets its time anew) */
	if (heard && !was && stood_still)
		pad->heard = (unsigned)now | 1;
	else
		pad->silent = heard && (int)((unsigned)now - heard) > PORT_REPORT_SILENT_MS;
	if (pad->silent == was)
		return was;
	if (pad->silent)
	{
		fprintf(stderr, "port runtime: gamepads: nothing comes from the %s (%04lx:%04lx) any more: it is out of reach, or its battery is "
			"empty. It plays on as soon as it is back.\n", pad->kind->name, pad->model >> 16, pad->model & 0xffff);
		port_report_out(pad, 0);
	}
	else if (pad->out)
		__atomic_store_n(&pad->refused, 0, __ATOMIC_RELAXED);
	if (pad->kind->restart)
		pad->kind->restart(pad);
	return pad->silent;
}

/* ---- what a pad is sent ---- */

/* Open an existing pad for shared access. Each byte of its name gives one wide character. */
static void *port_report_open_file(const char *name, unsigned long access, unsigned long flags)
{
	unsigned short path[PORT_HOST_PAD_NAME];
	int i;
	for (i = 0; i < PORT_HOST_PAD_NAME - 1 && name[i]; i++)
		path[i] = (unsigned char)name[i];
	path[i] = 0;
	return port_report_calls.open(path, access, PORT_SHARE_READ_WRITE, NULL, PORT_OPEN_EXISTING, flags, NULL);
}

/* opens the pad a second time, for writing; the sending lock held */
static void port_report_open_out(struct port_report_pad *pad)
{
	void *file = port_report_calls.write ? port_report_open_file(pad->name, PORT_ACCESS_WRITE, PORT_REPORT_LATER) : NULL;
	pad->out = file == PORT_INVALID_HANDLE ? NULL : file;
	if (pad->out)
		return;
	__atomic_store_n(&pad->refused, PORT_REPORT_REFUSED_MOST, __ATOMIC_RELAXED);
	fprintf(stderr, "port runtime: gamepads: the %s (%04lx:%04lx) takes nothing for its motors, since another program "
		"keeps them; it does not rumble\n", pad->kind->name, pad->model >> 16, pad->model & 0xffff);
}

#define PORT_REPORT_LEAVE (-1)

/* the report for two speeds, or the one that leaves the pad (PORT_REPORT_LEAVE), in
   the pad's record: its bytes, or 0 */
static unsigned long port_report_make(struct port_report_pad *pad, int speeds)
{
	if (pad->out_length > PORT_REPORT_MOST)
		return 0;
	/* (the system wants the longest report's length, whichever it is) */
	memset(pad->report, 0, pad->out_length);
	if (speeds >= 0)
		return pad->kind->motors(pad, (unsigned)speeds, pad->report);
	return pad->kind->leave ? pad->kind->leave(pad, pad->report) : 0;
}

/* gives the pad the report in its record: 1 when it took it or has it to
   take, 0 when it refuses it */
static int port_report_send(struct port_report_pad *pad, unsigned long length)
{
	unsigned long put = 0;
	memset((void *)pad->progress, 0, sizeof(pad->progress));
	if (port_report_calls.write(pad->out, pad->report, length, &put, (void *)pad->progress))
		return 1;
	pad->waits = port_host_last_error() == PORT_REPORT_PENDING;
	pad->waits_since = port_monotonic_ms();
	return pad->waits;
}

/* whether the pad is still busy with a report. Once it is not, *TAKEN says
   whether it took it */
static int port_report_busy(struct port_report_pad *pad, int *taken)
{
	const unsigned long became = pad->progress[0];
	*taken = 1;
	if (!pad->waits)
		return 0;
	if (became == PORT_REPORT_GOES_ON)
		return 1;
	pad->waits = 0;
	*taken = became == 0;
	return 0;
}

/* Waits for the pad's pending write to finish or for the deadline MILLISECONDS
   away to pass and returns 1 if it is still busy. Uses the clock because a
   sleep of a millisecond can take sixteen. */
static int port_report_busy_for(struct port_report_pad *pad, int milliseconds)
{
	const struct timespec step = {0, 1000000L};
	const long long until = port_monotonic_ms() + milliseconds;
	int taken;
	while (port_report_busy(pad, &taken) && port_monotonic_ms() < until)
		nanosleep(&step, NULL);
	return pad->waits;
}

/* Send a fresh report at shutdown and return 1 if the write is still pending after the wait. */
static int port_report_send_final(struct port_report_pad *pad, int speeds)
{
	unsigned long length = port_report_make(pad, speeds);
	if (length)
		port_report_send(pad, length);
	return port_report_busy_for(pad, PORT_REPORT_LAST_MS);
}

/* a pad's motors off and the pad left as it was found, for the program's end */
static void port_report_pad_off(struct port_report_pad *pad)
{
	int i;
	if (!__atomic_load_n(&pad->out, __ATOMIC_ACQUIRE) || port_report_busy_for(pad, PORT_REPORT_LAST_MS))
		return;
	if (__atomic_load_n(&pad->sent, __ATOMIC_RELAXED) || pad->stops)
	{
		/* Build each stop anew because some pads number their reports. */
		for (i = 0; i <= pad->kind->stops; i++)
			if (port_report_send_final(pad, 0))
				return;
	}
	port_report_send_final(pad, PORT_REPORT_LEAVE);
}

/* the pad has not taken a report for its motors; after so many it is asked no
   more */
static void port_report_refused(struct port_report_pad *pad)
{
	if (pad->refused + 1 < PORT_REPORT_REFUSED_MOST)
	{
		pad->refused++;
		return;
	}
	__atomic_store_n(&pad->refused, PORT_REPORT_REFUSED_MOST, __ATOMIC_RELAXED);
	fprintf(stderr, "port runtime: gamepads: the %s (%04lx:%04lx) refuses what its motors are sent; it does "
		"not rumble\n", pad->kind->name, pad->model >> 16, pad->model & 0xffff);
}

/* the next report of a pad's start-up or for its lamps: 1 while there is one,
   or one to come */
static int port_report_begin(struct port_report_pad *pad, int port, long long now)
{
	long length;
	if (!pad->kind->begin || pad->out_length > PORT_REPORT_MOST)
		return 0;
	memset(pad->report, 0, pad->out_length);
	length = pad->kind->begin(pad, port, now, pad->report);
	if (length > 0 && !pad->out)
		port_report_open_out(pad);
	/* (one that the pad does not take is one it does not answer: the kind's
	   file has it sent again) */
	if (length > 0 && pad->out)
	{
		pad->waits_motors = 0;
		port_report_send(pad, (unsigned long)length);
	}
	return length >= 0;
}

/* what became of a pad's last report; 0 while the pad is busy with it. The
   sending lock held */
static int port_report_settled(struct port_report_pad *pad, int silent, long long now)
{
	const int waited = pad->waits;
	int taken;
	if (port_report_busy(pad, &taken))
	{
		if ((silent || now - pad->waits_since > PORT_REPORT_LONGEST_MS) && port_report_calls.cancel)
			port_report_calls.cancel(pad->out, (void *)pad->progress);
		return 0;
	}
	if (pad->waits_motors && !taken)
	{
		/* (the speeds are what they were) */
		__atomic_store_n(&pad->sent, pad->sent_before, __ATOMIC_RELAXED);
		pad->sent_at = 0;
		port_report_refused(pad);
	}
	else if (pad->waits_motors && waited)
		pad->refused = 0;
	return 1;
}

/* the motor speeds that the game wants at a port, or none for a pad whose port
   another has now: sent when they are others than the last ones, and again while
   they are held. The sending lock held */
static void port_report_send_speeds(struct port_report_pad *pad, int port, long long now)
{
	unsigned short strong = 0, weak = 0;
	unsigned long length;
	int speeds;
	if (port >= 0)
		port_gamepad_rumble(port, &strong, &weak);
	speeds = (strong >> 8) << 8 | weak >> 8;
	if (speeds == (int)pad->sent && ((!speeds && !pad->stops) || now - pad->sent_at < pad->kind->held_ms))
		return;
	if (!pad->out)
		port_report_open_out(pad);
	length = pad->out ? port_report_make(pad, speeds) : 0;
	pad->waits_motors = 1;
	pad->sent_before = pad->sent;
	if (length && port_report_send(pad, length))
	{
		pad->stops = speeds ? pad->kind->stops : pad->stops ? pad->stops - 1 : 0;
		pad->sent_at = now;
		__atomic_store_n(&pad->sent, (unsigned)speeds, __ATOMIC_RELAXED);
		if (!pad->waits)
			pad->refused = 0;
	}
	else if (pad->out)
		port_report_refused(pad);
}

/* what one pad has to be sent now; the sending lock held */
static void port_report_pad_send(struct port_report_pad *pad, long long now)
{
	int port, open, silent;
	pthread_mutex_lock(&port_report_lock);
	open = pad->open && !pad->ended;
	pthread_mutex_unlock(&port_report_lock);
	if (!open)
		return;
	if (port_gamepad_ending())
	{
		/* the last reports it gets from this program */
		pad->ended = 1;
		port_report_pad_off(pad);
		return;
	}
	/* A reader in the middle of a report gets to finish first. */
	if (pthread_mutex_trylock(&port_report_turn_lock) != 0)
		return;
	silent = port_report_is_silent(pad, now);
	port = port_report_front(pad)->port;
	pthread_mutex_unlock(&port_report_turn_lock);
	if (port_report_settled(pad, silent, now) && !silent && pad->refused < PORT_REPORT_REFUSED_MOST &&
		!port_report_begin(pad, port_gamepad_seat(port), now))
		port_report_send_speeds(pad, port, now);
}

void port_report_pads_send(void)
{
	const long long now = port_monotonic_ms();
	int i;
	pthread_mutex_lock(&port_report_send_lock);
	for (i = 0; i < PORT_REPORT_PADS; i++)
		port_report_pad_send(&port_report_pads[i], now);
	pthread_mutex_unlock(&port_report_send_lock);
}

void port_report_pads_off(void)
{
	const struct timespec step = {0, 1000000L};
	const long long until = port_monotonic_ms() + PORT_REPORT_LAST_MS;
	int i, held;
	/* (the sender is let finish, but the thread that crashed may be the one
	   that has the lock) */
	while (!(held = pthread_mutex_trylock(&port_report_send_lock) == 0) && port_monotonic_ms() < until)
		nanosleep(&step, NULL);
	for (i = 0; i < PORT_REPORT_PADS; i++)
	{
		port_report_pads[i].ended = 1;
		if (port_report_pads[i].kind)
			port_report_pad_off(&port_report_pads[i]);
	}
	if (held)
		pthread_mutex_unlock(&port_report_send_lock);
}

/* ---- the pad's thread ---- */

static void port_report_close(struct port_report_pad *pad)
{
	/* pulled out, or switched off: it is sent nothing more */
	pthread_mutex_lock(&port_report_send_lock);
	pad->ended = 1;
	if (pad->out)
	{
		/* (give a report it still had a second to finish before its room is used again) */
		if (pad->waits && port_report_calls.cancel)
			port_report_calls.cancel(pad->out, (void *)pad->progress);
		port_report_busy_for(pad, 10 * PORT_REPORT_LAST_MS);
		port_report_calls.close(pad->out);
	}
	pad->out = NULL;
	pad->waits = 0;
	pad->sent = 0;
	pad->stops = 0;
	pthread_mutex_unlock(&port_report_send_lock);
	port_report_calls.close(pad->file);
	port_report_calls.forget(pad->preparsed_data);
	pthread_mutex_lock(&port_report_turn_lock);
	port_report_out(pad, 1);
	pthread_mutex_unlock(&port_report_turn_lock);
}

/* a report of this number has come: the pad is within reach, and one of the steady
   ones has to be followed by more. The turn lock held */
static void port_report_heard(struct port_report_pad *pad, unsigned char number)
{
	if (number == pad->kind->steady[0] || number == pad->kind->steady[1])
		pad->heard = (unsigned)port_monotonic_ms() | 1;
	else if (number == pad->kind->short_report && pad->heard)
	{
		/* A power cycle can finish before the timeout. Short
		   reports on their own need no timer. */
		pad->silent = 1;
		pad->heard = 0;
	}
}

static void *port_report_thread(void *argument)
{
	struct port_report_pad *pad = argument;
	struct port_report_state state;
	unsigned char report[PORT_REPORT_MOST];
	unsigned long got;
	int result, unread = 0;
	for (;;)
	{
		/* the longest report the pad describes is what the library wants to
		   be given; a pad without a cable may send a shorter one, whose rest
		   is nothing */
		got = 0;
		memset(report, 0, pad->length);
		if (!port_report_calls.read(pad->file, report, pad->length, &got, NULL))
			break;
		pthread_mutex_lock(&port_report_turn_lock);
		result = got ? pad->kind->read(pad, report, got, &state) : PORT_REPORT_UNREADABLE;
		if (result != PORT_REPORT_UNREADABLE)
			port_report_heard(pad, report[0]);
		switch (result)
		{
		case PORT_REPORT_READ:
			unread = 0;
			port_report_take(pad, &state);
			break;
		case PORT_REPORT_NOTHING:
			unread = 0;
			break;
		case PORT_REPORT_NOBODY:
			unread = 0;
			port_report_out(pad, 0);
			break;
		default:
			if (++unread == PORT_REPORT_UNREAD)
				fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) reports in a form of its own, which "
					"another program has asked it for. Switch the gamepad off and on again, with that program closed.\n",
					pad->kind->name, pad->model >> 16, pad->model & 0xffff);
			break;
		}
		pthread_mutex_unlock(&port_report_turn_lock);
	}
	port_report_close(pad);
	return NULL;
}

/* opens a pad and starts its thread: 1, 0 when the pad cannot be opened,
   or -1 for a failure after opening */
static int port_report_open(struct port_report_pad *pad)
{
	port_report_sizes sizes;
	pthread_t thread;
	pthread_attr_t attributes;
	int started = 0;
	pad->file = port_report_open_file(pad->name, PORT_ACCESS_READ, 0);
	if (pad->file == PORT_INVALID_HANDLE || !pad->file)
		return 0;
	pad->preparsed_data = NULL;
	if (port_report_calls.describe(pad->file, &pad->preparsed_data) && pad->preparsed_data)
	{
		memset(sizes, 0, sizeof(sizes));
		if (port_report_calls.sizes(pad->preparsed_data, sizes) == PORT_REPORT_FINE && sizes[2] && sizes[2] <= PORT_REPORT_MOST)
		{
			pad->length = sizes[2];
			pad->out_length = sizes[3];
			if (pthread_attr_init(&attributes) == 0)
			{
				/* The search alone opens pads. Publish this one only if it
				   has a reader, before that reader can close it again. */
				pthread_mutex_lock(&port_report_lock);
				started = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
					pthread_create(&thread, &attributes, port_report_thread, pad) == 0;
				pad->open = started;
				pthread_mutex_unlock(&port_report_lock);
				pthread_attr_destroy(&attributes);
			}
		}
		if (!started)
			port_report_calls.forget(pad->preparsed_data);
	}
	if (!started)
		port_report_calls.close(pad->file);
	return started ? 1 : -1;
}

/* a place in the table for the pad of this name, the table's lock held: its
   own, or one that nobody had, or one whose pad is out. NULL: it is read
   already, or there is none */
static struct port_report_pad *port_report_place(const char *name)
{
	int k;
	for (k = 0; k < PORT_REPORT_PADS; k++)
		if (strcmp(port_report_pads[k].name, name) == 0)
			return port_report_pads[k].open ? NULL : &port_report_pads[k];
	for (k = 0; k < PORT_REPORT_PADS; k++)
		if (!port_report_pads[k].name[0])
			return &port_report_pads[k];
	for (k = 0; k < PORT_REPORT_PADS; k++)
		if (!port_report_pads[k].open)
			return &port_report_pads[k];
	return NULL;
}

/* a record for a pad that is not read yet, or NULL */
static struct port_report_pad *port_report_new(const struct port_host_pad *found, const struct port_report_kind *kind, int swap_xy)
{
	struct port_report_pad *pad;
	pthread_mutex_lock(&port_report_lock);
	pad = port_report_place(found->name);
	if (pad)
	{
		if (strcmp(pad->name, found->name) != 0)
		{
			port_report_forget_half(pad);
			pad->last_port = -1;
			pad->apart = 0;
		}
		port_report_forget_presses(pad);
		pad->like = -1;
		strcpy(pad->name, found->name);
		pad->model = found->model;
		pad->kind = kind;
		pad->swap_xy = swap_xy;
		pad->port = -1;
		pad->told_out = 0;
		/* (no thread sends to a pad that is not open) */
		pad->refused = 0;
		pad->sent = 0;
		pad->stops = 0;
		pad->ended = 0;
		pad->silent = 0;
		pad->heard = 0;
		pad->looked_at = 0;
		memset(&pad->begun, 0, sizeof(pad->begun));
	}
	pthread_mutex_unlock(&port_report_lock);
	return pad;
}

/* says once of up to PORT_REPORT_PADS different paths that another program keeps the pad */
static void port_report_tell_kept(const struct port_host_pad *found, const struct port_report_kind *kind)
{
	static char told[PORT_REPORT_PADS][PORT_HOST_PAD_NAME];
	static int count;
	int k;
	for (k = 0; k < count; k++)
		if (strcmp(told[k], found->name) == 0)
			return;
	if (count == PORT_REPORT_PADS)
		return;
	strcpy(told[count++], found->name);
	fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) is plugged in, but another program keeps "
		"it for itself. Where that program shows it to Windows as an Xbox pad, the game plays with that.\n",
		kind->name, found->model >> 16, found->model & 0xffff);
}

void port_report_pads_search(void *library)
{
	const char *swap = port_setting("HALO2_PORT_GAMEPAD_SWAP_XY");
	struct port_host_pad pads[PORT_HOST_PADS];
	const int count = port_host_other_gamepads(library, pads, PORT_HOST_PADS);
	int i;
	for (i = 0; i < count && i < PORT_HOST_PADS; i++)
	{
		const struct port_report_kind *kind = port_report_kind_of(pads[i].model);
		struct port_report_pad *pad;
		if (!kind || port_joypad_chosen(pads[i].model) || !port_report_load(library))
			continue;
		pad = port_report_new(&pads[i], kind, swap && swap[0] == '1');
		if (pad && port_report_open(pad) == 0)
			port_report_tell_kept(&pads[i], kind);
	}
}

void port_report_pads_beside(int others_play, long long newest)
{
	pthread_mutex_lock(&port_report_lock);
	__atomic_store_n(&port_report_beside, others_play, __ATOMIC_RELAXED);
	port_report_newest = newest;
	pthread_mutex_unlock(&port_report_lock);
}

#endif
