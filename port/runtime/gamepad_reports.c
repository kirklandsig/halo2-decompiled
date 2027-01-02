/* port/runtime/gamepad_reports.c finds the gamepads on Windows that the
   system's gamepad library does not present, reads their reports and gives
   them ports. To Windows they are devices that describe their own reports.
   gamepad_windows.c reads the library's pads. What a report of a kind of pad
   says and what its motors want is in a file for each kind,
   gamepad_playstation.c and gamepad_nintendo.c. This one has what they share.
   These files build only on Windows. On Linux the kernel's drivers turn
   these pads into event devices (gamepad_evdev.c).

   Start at port_report_pads_search to see how a pad gets a reader, and
   follow port_report_thread for input. Three files do a part of the work each:

   gamepad_reports_send.c    what the pads are sent (port_report_pads_send)
   gamepad_reports_halves.c  two Joy-Con, each with its own reader, as one
                             gamepad before the game sees them (port_report_join)
   gamepad_reports_twice.c   a pad that Windows shows a second time
                             (port_report_compare)

   How one is read. The system's list of input devices has the pad's path
   (port_host_other_gamepads, host_windows.h). The path opens like a file,
   and each read of it waits for the pad's next report. A thread for each pad
   waits in the read and passes changes on once the pad has a port.

   One pad can have two paths, its cable and Bluetooth. They share its port
   (port_report_link_speaks).

   A pad can claim a port once a report supplies its state. Another program
   may have selected a report format we cannot read. A wireless adapter may
   have no pad, and a silent pad must not count as a player. A half needs
   a partner, and a possible duplicate may have to wait for a press of its
   own.

   To keep player numbers in the order of the system's list at startup,
   a pad without a previous port waits for earlier entries that are still
   starting or waiting in line. Each earlier entry gets up to
   PORT_REPORT_BEGINS_MS from the time it opens. */

#ifdef _WIN32

#include "host_windows_calls.h"
#include "monotonic.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "gamepad_reports.h"
#include "gamepad_maps.h"
#include "host_settings.h"

#define PORT_REPORT_UNREAD 500       /* consecutive unreadable reports before a warning */
#define PORT_REPORT_FINE 0x00110000l /* hid.dll's status for success */
#define PORT_REPORT_BEGINS_MS 5000   /* how long a new pad is waited for by those that came with it */
#define PORT_REPORT_SILENT_MS 2000   /* silence limit for a pad that sends steady reports */
#define PORT_HID_GENERIC_DESKTOP 1   /* usage page for axes and the direction pad */
#define PORT_HID_BUTTON 9            /* usage page for numbered buttons */
#define PORT_SHARE_READ_WRITE 3ul    /* other programs may read and write the pad */

/* ---- the system's calls, found by name ---- */

/* what the library says of a device's reports: 32 numbers, of which the
   third is the longest input report's length in bytes and the fourth the
   longest output report's */
typedef unsigned short port_report_sizes[32];

struct port_report_calls port_report_calls;
static int port_report_asked, port_report_ready; /* they were looked for, and found */

/* a call of LIBRARY's (a test's stand-in), or else of the system's */
static void *port_report_call(void *library, void *system, const char *name)
{
	void *call = library ? port_host_dlsym(library, name) : NULL;
	return call || !system ? call : port_host_dlsym(system, name);
}

/* Finds the system's calls once, LIBRARY's stand-ins first. Returns 1 when all are there that a pad cannot do without. */
static int port_report_load(void *library)
{
	void *reports, *kernel;
	if (port_report_asked)
		return port_report_ready;
	port_report_asked = 1;
	reports = port_host_dlopen("hid.dll", RTLD_NOW);
	kernel = port_host_dlopen("kernel32.dll", RTLD_NOW);
	*(void **)&port_report_calls.serial = port_report_call(library, reports, "HidD_GetSerialNumberString");
	*(void **)&port_report_calls.feature = port_report_call(library, reports, "HidD_GetFeature");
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
	port_report_ready = port_report_calls.describe && port_report_calls.forget && port_report_calls.sizes &&
		port_report_calls.value && port_report_calls.buttons && port_report_calls.open && port_report_calls.read &&
		port_report_calls.close;
	return port_report_ready;
}

/* ---- the pads ---- */

struct port_report_pad port_report_pads[PORT_REPORT_PADS];
int port_report_beside;
static long long port_report_last_arrival_ms; /* when the last gamepad of the library came */
pthread_mutex_t port_report_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t port_report_send_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t port_report_turn_lock = PTHREAD_MUTEX_INITIALIZER;

/* the kind of pad that has this model number, or NULL for one that is not read here */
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

void *port_report_open_file(const char *name, unsigned long access, unsigned long flags)
{
	unsigned short path[PORT_HOST_PAD_NAME];
	void *file;
	int i;
	for (i = 0; i < PORT_HOST_PAD_NAME - 1 && name[i]; i++)
		path[i] = (unsigned char)name[i];
	path[i] = 0;
	file = port_report_calls.open(path, access, PORT_SHARE_READ_WRITE, NULL, PORT_OPEN_EXISTING, flags, NULL);
	return file == PORT_INVALID_HANDLE ? NULL : file;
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

/* ---- a pad and its port ---- */

/* whether the pad is open and its reader started less than PORT_REPORT_BEGINS_MS ago */
static int port_report_is_new(const struct port_report_pad *pad)
{
	return pad->open && port_monotonic_ms() - pad->opened < PORT_REPORT_BEGINS_MS;
}

int port_report_begins(const struct port_report_pad *pad)
{
	return !pad->spoke && port_report_is_new(pad);
}

/* Return 1 if an earlier table entry is still starting or waiting for
   a port within its startup time limit. An empty table fills in discovery
   order. A returning pad can reclaim its old slot.
   Readers become ready in any order, so waiting helps keep player numbers
   stable across starts. A pad in line may stay silent until its next
   press, so it gets the same time limit as a new pad. */
static int port_report_is_early(const struct port_report_pad *pad)
{
	const struct port_report_pad *other;
	for (other = port_report_pads; other < pad; other++)
		if ((other->in_line || !other->spoke) && port_report_is_new(other))
			return 1;
	return 0;
}

static void port_report_give(const struct port_report_pad *pad, const struct port_report_state *state)
{
	port_gamepad_set_state(pad->port, state->buttons, state->analog, state->stick[0], state->stick[1], state->stick[2],
		state->stick[3]);
}

/* ---- a pad with two links: its cable and Bluetooth, each with a path of its own ---- */

/* Returns the pad's own number, its Bluetooth address, or 0 if it does not tell. Over Bluetooth Windows has it as
   a serial number of twelve hexadecimal digits. On a cable each kind of pad is asked in its own way. The two halves
   of a pad have no number, since neither is the pad. */
static uint64_t port_report_number(const struct port_report_pad *pad)
{
	unsigned short serial[64] = {0};
	uint64_t number = 0;
	int i, digit;
	if (pad->kind->half)
		return 0;
	if (pad->kind->cable(pad))
		return pad->kind->address ? pad->kind->address(pad) : 0;
	if (!port_report_calls.serial || !port_report_calls.serial(pad->file, serial, sizeof(serial)) || serial[12])
		return 0;
	for (i = 0; i < 12; i++)
	{
		digit = port_hex(serial[i]);
		if (digit < 0)
			return 0;
		number = number * 16 + digit;
	}
	return number;
}

/* Whether OTHER has spoken and matches this pad's model and nonzero number on another path. */
static int port_report_is_same(const struct port_report_pad *pad, const struct port_report_pad *other)
{
	return other != pad && other->spoke && pad->number && other->number == pad->number && other->model == pad->model;
}

/* Whether they are the two links of one pad. Copies of a maker's pad can all have one number, so two cables are two pads. */
int port_report_are_links(const struct port_report_pad *pad, const struct port_report_pad *other)
{
	return port_report_is_same(pad, other) && pad->kind->cable(pad) != other->kind->cable(other);
}

/* Moves the player from one link to the other, with what the game knows of the pad, so that no press counts twice. */
static void port_report_move(struct port_report_pad *from, struct port_report_pad *to)
{
	to->port = to->last_port = from->port;
	to->copy_port = 0;
	to->last = from->last;
	from->port = -1;
}

/* A link without a port has reported. If the pad plays on its other link, the newer of the two takes over, or the
   older once the newer has been quiet for a while. Returns 1 if the pad plays, on either of them. Otherwise it asks
   for the port that its other link had last, or a pad without a port of its own for that of a path that has gone, as
   when a cable moves to another socket. The caller holds the turn lock and the table's. */
static int port_report_link_speaks(struct port_report_pad *pad)
{
	struct port_report_pad *other;
	for (other = port_report_pads; other < port_report_pads + PORT_REPORT_PADS; other++)
	{
		if (!port_report_is_same(pad, other))
			continue;
		if (!port_report_are_links(pad, other))
		{
			if (pad->last_port < 0 && !other->open)
				pad->last_port = other->last_port;
			continue;
		}
		if (other->port < 0)
		{
			if (other->last_port >= 0 && (pad->last_port < 0 || other->gone > pad->gone))
			{
				pad->last_port = other->last_port;
				pad->gone = other->gone;
			}
			continue;
		}
		if (pad->arrival > other->arrival || port_monotonic_ms() - other->reported > PORT_REPORT_SILENT_MS)
			port_report_move(other, pad);
		return 1;
	}
	return 0;
}

/* A link goes while the pad plays on it. Returns 1 if the other link has taken over. The game gets what that one said
   last if it said it later, such as a release: a link that reports only changes would not say it again. Both locks
   are held. */
static int port_report_link_goes(struct port_report_pad *pad)
{
	struct port_report_pad *other;
	for (other = port_report_pads; other < port_report_pads + PORT_REPORT_PADS; other++)
	{
		if (!other->open || other->silent || !port_report_are_links(pad, other))
			continue;
		port_report_move(pad, other);
		if (other->reported > pad->reported)
		{
			other->last = other->compared;
			port_report_give(other, &other->last);
		}
		return 1;
	}
	return 0;
}

/* Try to give a port to a pad that has none: its last one if that is free,
   otherwise any other. Returns 1 if the pad has a port now. A pad that has
   neither a last port nor one that its Xbox copy got (copy_port) has to wait
   in line while port_report_is_early returns 1.
   The caller holds the table lock. */
static int port_report_claim(struct port_report_pad *pad)
{
	const int preferred = pad->last_port >= 0 ? pad->last_port : pad->copy_port - 1;
	pad->in_line = preferred < 0 && port_report_is_early(pad);
	if (pad->in_line)
		return 0;
	pad->port = port_gamepad_claim_port(preferred);
	if (pad->port < 0)
		pad->port = port_gamepad_claim();
	if (pad->port < 0)
		return 0;
	pad->last_port = pad->port;
	pad->copy_port = 0;
	/* (a press given before port_gamepad_device waits for the game's read) */
	if (pad->by_press)
		port_report_give(pad, &pad->press);
	port_gamepad_device(pad->port);
	return 1;
}

/* Send the pad's state to the game on a new claim or when the state
   changes. If it has no port, try to claim one only when the duplicate
   check allows it. Send nothing if it still has no port. Forget the
   press that was to bring it in, except while the pad waits in line. */
static void port_report_publish(struct port_report_pad *pad, const struct port_report_state *state)
{
	int claimed_port = 0, warn_possible_duplicate = 0, may_play;
	pthread_mutex_lock(&port_report_lock);
	const int linked = pad->port < 0 && port_report_link_speaks(pad);
	may_play = !port_report_beside || __atomic_load_n(&pad->apart, __ATOMIC_RELAXED) ||
		(pad->last_port >= 0 && port_report_last_arrival_ms <= pad->gone);
	if (!linked && pad->port < 0 && !may_play && !pad->told_out)
		warn_possible_duplicate = pad->told_out = 1;
	pad->in_line = 0;
	if (!linked && pad->port < 0 && may_play)
		claimed_port = port_report_claim(pad);
	if (!pad->in_line)
		pad->by_press = 0;
	if (pad->port >= 0 && (claimed_port || memcmp(state, &pad->last, sizeof(*state)) != 0))
	{
		pad->last = *state;
		port_report_give(pad, state);
	}
	if (claimed_port && pad->other_half)
		fprintf(stderr, "port runtime: gamepads: the two halves of a gamepad (%04lx:%04lx and %04lx:%04lx) play in port %d\n",
			pad->model >> 16, pad->model & 0xffff, pad->other_half->model >> 16, pad->other_half->model & 0xffff, pad->port + 1);
	else if (claimed_port)
		fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) plays in port %d\n", pad->kind->name, pad->model >> 16,
			pad->model & 0xffff, pad->port + 1);
	pthread_mutex_unlock(&port_report_lock);
	if (warn_possible_duplicate)
		fprintf(stderr, "port runtime: gamepads: a %s (%04lx:%04lx) is there beside an Xbox pad. It may be the same "
			"one, shown to Windows twice. If it is another, press a button on it, and it plays.\n", pad->kind->name,
			pad->model >> 16, pad->model & 0xffff);
}

/* Take the pad out of its port, if it has one, and record when it left.
   An open, active second link can take over. Otherwise the pad is
   disconnected and keeps last_port to ask for the same port again.
   The caller holds the turn lock and the table's. */
static void port_report_leaves(struct port_report_pad *pad)
{
	if (pad->port < 0)
		return;
	if (!port_report_link_goes(pad))
		port_gamepad_disconnect(pad->port);
	pad->port = -1;
	pad->gone = port_monotonic_ms();
}

/* Checks a complete pad's state for a duplicate and tries to publish the state.
   If the comparison confirms a duplicate, the pad releases any port it has
   so the library pad can try to claim it. */
static void port_report_compare_and_publish(struct port_report_pad *front, const struct port_report_state *state)
{
	if (port_report_compare(front, state))
		port_report_give_way(front);
	port_report_publish(front, state);
}

/* Process a decoded state with the turn lock held. Join the halves
   first if needed. Once the pad is complete, check for a duplicate
   and try to send the state to the game. */
static void port_report_take(struct port_report_pad *pad, struct port_report_state *state)
{
	struct port_report_pad *front = pad->kind->half ? port_report_join(pad, state) : pad;
	pad->reported = port_monotonic_ms();
	if (front)
		port_report_compare_and_publish(front, state);
}

void port_report_judge_press(struct port_report_pad *pad)
{
	struct port_report_pad *const front = port_report_front(pad);
	if (port_report_press_is_due(front))
		port_report_compare_and_publish(front, &front->compared);
}

/* a pad out of its port, and a half apart from its other one. CLOSED frees
   its place in the table after a read fails. The turn lock held */
static void port_report_out(struct port_report_pad *pad, int closed)
{
	struct port_report_pad *front;
	pthread_mutex_lock(&port_report_lock);
	front = port_report_front(pad);
	port_report_leaves(front);
	port_report_forget_presses(front);
	if (pad->other_half)
		port_report_part(pad);
	pad->half = PORT_REPORT_WHOLE;
	pad->in_line = front->in_line = 0;
	if (closed)
		pad->open = 0;
	pthread_mutex_unlock(&port_report_lock);
}

int port_report_is_silent(struct port_report_pad *pad, long long now)
{
	const unsigned heard = pad->heard;
	const int was = pad->silent, stood_still = now - pad->looked_at > PORT_REPORT_SILENT_MS / 2;
	pad->looked_at = now;
	/* After a long gap between checks, as when the PC sleeps, an active pad gets its time anew. */
	if (heard && !was && stood_still)
		pad->heard = (unsigned)now | 1;
	else
		pad->silent = heard && (int)((unsigned)now - heard) > PORT_REPORT_SILENT_MS;
	if (pad->silent == was)
		return was;
	if (pad->silent)
	{
		if (port_report_front(pad)->port >= 0)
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

/* ---- the pad's thread ---- */

/* Close a pad after a read fails: stop sending to it, close
   its file, take it out of its port and free its place in the table. The pad's
   own thread calls this as its last step. */
static void port_report_close(struct port_report_pad *pad)
{
	port_report_send_no_more(pad);
	port_report_calls.close(pad->file);
	port_report_calls.forget(pad->preparsed_data);
	pthread_mutex_lock(&port_report_turn_lock);
	port_report_out(pad, 1);
	pthread_mutex_unlock(&port_report_turn_lock);
}

/* Note that a report has come, so the pad is within reach. NUMBER is the
   report's first byte. A steady report has to be followed by more, so its time
   goes into heard. The lowest bit of that time is set, since 0 means that no
   steady report is due. Treat a short report after steady ones as a sign
   of a restart. The caller holds the turn lock. */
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

/* A pad's reader: waits for each report, has its kind decode it and hands the state on, until a read fails. */
static void *port_report_thread(void *argument)
{
	struct port_report_pad *pad = argument;
	struct port_report_state state;
	unsigned char report[PORT_REPORT_MOST];
	unsigned long got;
	int result, unread = 0;
	pad->number = port_report_number(pad);
	for (;;)
	{
		/* hid.dll wants to be given the longest report that the pad
		   describes. A pad without a cable may send a shorter one. The rest
		   is then zero. */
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
			pad->spoke = 1;
			port_report_take(pad, &state);
			break;
		case PORT_REPORT_NOTHING:
			unread = 0;
			break;
		case PORT_REPORT_NOBODY:
			unread = 0;
			pad->spoke = 1;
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

/* ---- the search ---- */

/* opens a pad and starts its thread: 1, 0 when the pad cannot be opened,
   or -1 for a failure after opening */
static int port_report_open(struct port_report_pad *pad)
{
	port_report_sizes sizes;
	pthread_t thread;
	pthread_attr_t attributes;
	int started = 0;
	pad->file = port_report_open_file(pad->name, PORT_ACCESS_READ, 0);
	if (!pad->file)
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
				pad->opened = port_monotonic_ms();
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

/* Prepare a table entry for a pad before opening it. Return NULL if
   the path already has a reader or no slot is available.
   A returning path keeps its previous port, remembered partner and
   evidence that it is distinct from the library's pads. Clear that
   history when a different path takes the slot. */
static struct port_report_pad *port_report_new(const struct port_host_pad *found, const struct port_report_kind *kind, int swap_xy)
{
	static unsigned arrival;
	struct port_report_pad *pad;
	pthread_mutex_lock(&port_report_lock);
	pad = port_report_place(found->name);
	if (pad)
	{
		if (strcmp(pad->name, found->name) != 0 || pad->model != found->model)
		{
			port_report_forget_half(pad);
			pad->last_port = -1;
			pad->copy_port = 0;
			pad->apart = 0;
			pad->last_number = 0;
		}
		else if (pad->spoke)
		{
			pad->last_number = pad->number;
			pad->last_cable = pad->kind->cable(pad);
		}
		*pad = (struct port_report_pad){.kind = kind, .model = found->model, .swap_xy = swap_xy, .arrival = ++arrival,
			.last_number = pad->last_number, .last_cable = pad->last_cable, .copy_port = pad->copy_port,
			.port = -1, .like = -1, .last_port = pad->last_port, .last_half = pad->last_half, .apart = pad->apart,
			.gone = pad->gone, .presses = pad->presses, .turn = pad->turn};
		strcpy(pad->name, found->name);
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
		if (!kind || port_joypad_skip_reports(pads[i].model) || !port_report_load(library))
			continue;
		pad = port_report_new(&pads[i], kind, swap && swap[0] == '1');
		if (pad && port_report_open(pad) == 0)
			port_report_tell_kept(&pads[i], kind);
	}
}

int port_report_pads_away(void)
{
	int k, away = 0;
	pthread_mutex_lock(&port_report_lock);
	for (k = 0; k < PORT_REPORT_PADS; k++)
		away |= port_report_pads[k].name[0] && !port_report_pads[k].open && port_report_pads[k].last_port >= 0;
	pthread_mutex_unlock(&port_report_lock);
	return away;
}

void port_report_pads_beside(int others_play, long long newest)
{
	pthread_mutex_lock(&port_report_lock);
	__atomic_store_n(&port_report_beside, others_play, __ATOMIC_RELAXED);
	port_report_last_arrival_ms = newest;
	pthread_mutex_unlock(&port_report_lock);
}

#endif
