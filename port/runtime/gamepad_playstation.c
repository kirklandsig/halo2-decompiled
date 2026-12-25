/* port/runtime/gamepad_playstation.c: PlayStation 4 and PlayStation 5
   gamepads on Windows. Windows's gamepad library (gamepad_windows.c) does
   not present them, so they are read as what they are to Windows: devices
   that describe their own reports. Built only for Windows; on Linux the
   kernel's drivers turn these pads into event devices (gamepad_evdev.c).

   How one is read. The system's list of input devices has the pad's path
   (port_host_other_gamepads, host_windows.h). The path opens like a file,
   and each read of it waits for the pad's next report. The system's
   library for such devices (hid.dll) finds a value in a report by the use
   the pad itself gives it, so nothing there depends on where a value lies.
   A thread for each pad waits in the read, so a change is in the pad's port
   the moment the pad has told of it.

   What these pads say, by the general uses (page 1) and by the buttons'
   numbers (page 9):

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

   The motors. They have no general use, so they take a report of the
   maker's own form too: its number, a mark that only the motors are meant,
   the weak motor (on the right) and the strong one, 0 to 255 each. The
   lights, the sound and the rest of the pad stay as they are. Without a
   cable the report is longer and ends in a checksum, without which the pad
   does nothing. A pad gets none before the game first asks for a rumble. It
   goes through a second opening of the pad, for writing: a write through
   the one that waits in a read would wait for the read. Speeds that are held
   are sent again every two seconds, since some pads stop by themselves.

   The same pad twice. A program that shows such a pad to Windows as an Xbox
   pad leaves the pad itself in the list, unless it hides it. One pad would
   then play for two players. The two are told apart by their presses: an
   Xbox pad that is this one has a press within a moment of each press here,
   with its sticks where these are.
   - A pad that comes while a gamepad of the library plays has no port until
     a press of its own that no such gamepad shares. So a second player's
     PlayStation pad plays from its first button on, and one that is shown
     twice never does.
   - A pad that has a port keeps it when such a gamepad comes: that may be a
     friend's. A copy has as many presses as the pad, each as long after it
     as the last, and its sticks go where the pad's go. So twelve presses in
     a row that it shares at one distance, four of them with a stick pushed
     the same way, say that it is the same one, and then it takes this one's
     place at the player's port. (Two players who press a button over and
     over, to end a film, share many presses, and at one distance where both
     are even; their sticks rest.)

   A pad takes a port at its first report that can be read, not when it is
   found: a program may have put it into a mode in which it reports in a
   form that cannot be read, and a pad that says nothing must not be a player.

   The forms are the ones open drivers for these pads use. No real pad was
   tried on Windows. */

#ifdef _WIN32

#include "host_windows.h"

#include "runtime.h"
#include "gamepad_windows.h"
#include "host_settings.h"

#define PORT_PSPAD_COUNT 4
#define PORT_PSPAD_REPORT 2048      /* no report of these pads is longer */
#define PORT_PSPAD_UNREAD 500       /* reports in another form before a word about it */
#define PORT_PSPAD_FINE 0x00110000l /* the library's word for "done" */
#define PORT_PSPAD_BEFORE_MS 40     /* a copy seen before its press, by a busy PC */
#define PORT_PSPAD_AFTER_MS 150     /* and as long after it as a copy may be */
#define PORT_PSPAD_SPREAD_MS 60     /* how far a copy's distances may differ */
#define PORT_PSPAD_SHARED_MOST 12   /* so many shared presses in a row, */
#define PORT_PSPAD_PUSHED_MOST 4    /* and so many of them with a stick pushed: the same pad */
#define PORT_PSPAD_PUSHED 12000     /* pushed: past the quarter by which the two may differ */
#define PORT_PSPAD_CABLE 64         /* the length of a report on a cable; without one it is longer */
#define PORT_PSPAD_WIRELESS 78      /* the maker's longer report, its checksum in the last four bytes */
#define PORT_PSPAD_HELD_MS 2000     /* held speeds are sent again */
#define PORT_PSPAD_REFUSED_MOST 3   /* so many motor reports refused in a row: none any more */

/* ---- the system's calls, found by name ---- */

/* what the library says of a device's reports: 32 numbers, of which the
   third is the longest input report's length in bytes and the fourth the
   longest output report's */
typedef unsigned short port_pspad_sizes[32];

static struct
{
	int asked, ready;
	unsigned char (__stdcall *describe)(void *file, void **told);
	unsigned char (__stdcall *forget)(void *told);
	long (__stdcall *sizes)(void *told, unsigned short *sizes);
	/* KIND 0: an input report; GROUP 0: the whole report */
	long (__stdcall *value)(int kind, unsigned short page, unsigned short group, unsigned short use, unsigned long *value,
		void *told, const char *report, unsigned long length);
	long (__stdcall *buttons)(int kind, unsigned short page, unsigned short group, unsigned short *pressed,
		unsigned long *count, void *told, const char *report, unsigned long length);
	void *(__stdcall *open)(const unsigned short *path, unsigned long access, unsigned long share, void *security,
		unsigned long disposition, unsigned long flags, void *template_file);
	int (__stdcall *read)(void *file, void *data, unsigned long size, unsigned long *got, void *overlapped);
	int (__stdcall *write)(void *file, const void *data, unsigned long size, unsigned long *put, void *overlapped); /* or NULL */
	int (__stdcall *close)(void *file);
} port_pspad_calls;

/* a call of LIBRARY's (a test's stand-in), or else of the system's */
static void *port_pspad_call(void *library, void *system, const char *name)
{
	void *call = library ? port_host_dlsym(library, name) : NULL;
	return call || !system ? call : port_host_dlsym(system, name);
}

static int port_pspad_load(void *library)
{
	void *reports, *kernel;
	if (port_pspad_calls.asked)
		return port_pspad_calls.ready;
	port_pspad_calls.asked = 1;
	reports = port_host_dlopen("hid.dll", RTLD_NOW);
	kernel = port_host_dlopen("kernel32.dll", RTLD_NOW);
	*(void **)&port_pspad_calls.describe = port_pspad_call(library, reports, "HidD_GetPreparsedData");
	*(void **)&port_pspad_calls.forget = port_pspad_call(library, reports, "HidD_FreePreparsedData");
	*(void **)&port_pspad_calls.sizes = port_pspad_call(library, reports, "HidP_GetCaps");
	*(void **)&port_pspad_calls.value = port_pspad_call(library, reports, "HidP_GetUsageValue");
	*(void **)&port_pspad_calls.buttons = port_pspad_call(library, reports, "HidP_GetUsages");
	*(void **)&port_pspad_calls.open = port_pspad_call(library, kernel, "CreateFileW");
	*(void **)&port_pspad_calls.read = port_pspad_call(library, kernel, "ReadFile");
	*(void **)&port_pspad_calls.write = port_pspad_call(library, kernel, "WriteFile");
	*(void **)&port_pspad_calls.close = port_pspad_call(library, kernel, "CloseHandle");
	port_pspad_calls.ready = port_pspad_calls.describe && port_pspad_calls.forget && port_pspad_calls.sizes &&
		port_pspad_calls.value && port_pspad_calls.buttons && port_pspad_calls.open && port_pspad_calls.read &&
		port_pspad_calls.close;
	return port_pspad_calls.ready;
}

/* ---- the pads ---- */

struct port_pspad_state
{
	unsigned short buttons;
	unsigned char analog[PORT_ANALOG_COUNT];
	short stick[4]; /* left x and y, right x and y */
};

struct port_pspad
{
	int open;      /* a thread reads it */
	int port;      /* the game's port, or -1 */
	int last_port; /* the port it had last, or -1 */
	int swap_xy;
	int told_out;  /* it was said why it does not play */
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
	unsigned long length;
	struct port_pspad_state last;
	/* the motors' side: the sending lock's, but for the length */
	unsigned long out_length; /* the longest output report's */
	void *out;                /* the pad opened for writing, or NULL */
	unsigned sent;            /* the speeds last sent, the strong motor's in the second byte */
	long long sent_at;
	int refused;              /* so many reports in a row, or that many at once where it does not open */
	unsigned char turn;       /* a PlayStation 5 pad without a cable wants its reports numbered */
	char name[PORT_HOST_PAD_NAME]; /* kept when it goes: the same path again is the same pad in the same socket */
};

static struct port_pspad port_pspads[PORT_PSPAD_COUNT] = {
	{.port = -1, .last_port = -1}, {.port = -1, .last_port = -1}, {.port = -1, .last_port = -1}, {.port = -1, .last_port = -1}};
static int port_pspad_beside; /* a gamepad of the library plays */
/* taken before the runtime's own locks, and never with gamepad_windows.c's */
static pthread_mutex_t port_pspad_lock = PTHREAD_MUTEX_INITIALIZER;
/* one sender of motor speeds at a time; taken before the lock above */
static pthread_mutex_t port_pspad_send_lock = PTHREAD_MUTEX_INITIALIZER;

static int port_pspad_is_five(const struct port_pspad *pad)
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
static int port_pspad_read_own(const struct port_pspad *pad, const char *report, unsigned long got, unsigned long values[7],
	unsigned long *buttons)
{
	const int five = port_pspad_is_five(pad);
	const unsigned char *at = (const unsigned char *)report + (five ? 2 : 3);
	const unsigned char *keys = at + (five ? 7 : 4);
	int i;
	if ((unsigned char)report[0] != (five ? 0x31 : 0x11) || got < 13)
		return 0;
	/* (a report that has only sound in it: the first bit of its second byte
	   is clear) */
	if (!five && !(report[1] & 0x80))
		return 0;
	for (i = 0; i < 4; i++)
		values[i] = at[i];
	values[4] = at[five ? 4 : 7];
	values[5] = at[five ? 5 : 8];
	values[6] = keys[0] & 15;
	*buttons = (unsigned long)keys[0] >> 4 | (unsigned long)keys[1] << 4 | (unsigned long)(keys[2] & 3) << 12;
	return 1;
}

/* 0 when the report, of GOT bytes, has not all of it */
static int port_pspad_read_report(const struct port_pspad *pad, const char *report, unsigned long got, struct port_pspad_state *state)
{
	const unsigned long length = pad->length;
	static const unsigned short uses[7] = {0x30, 0x31, 0x32, 0x35, 0x33, 0x34, 0x39};
	static const unsigned char ways[8] = {PORT_PAD_UP, PORT_PAD_UP | PORT_PAD_RIGHT, PORT_PAD_RIGHT, PORT_PAD_DOWN | PORT_PAD_RIGHT,
		PORT_PAD_DOWN, PORT_PAD_DOWN | PORT_PAD_LEFT, PORT_PAD_LEFT, PORT_PAD_UP | PORT_PAD_LEFT};
	unsigned long values[7], count, own, i;
	unsigned short pressed[32];
	if (port_pspad_read_own(pad, report, got, values, &own))
	{
		for (count = i = 0; i < 14; i++)
			if (own >> i & 1)
				pressed[count++] = (unsigned short)(i + 1);
	}
	else
	{
		for (i = 0; i < 7; i++)
		{
			values[i] = 0;
			if (port_pspad_calls.value(0, 1, 0, uses[i], &values[i], pad->told, report, length) != PORT_PSPAD_FINE)
				return 0;
		}
		count = sizeof(pressed) / sizeof(pressed[0]);
		if (port_pspad_calls.buttons(0, 9, 0, pressed, &count, pad->told, report, length) != PORT_PSPAD_FINE)
			return 0;
	}
	memset(state, 0, sizeof(*state));
	for (i = 0; i < 4; i++)
		state->stick[i] = port_pspad_stick(values[i], (int)(i & 1));
	state->analog[PORT_ANALOG_LEFT_TRIGGER] = (unsigned char)values[4];
	state->analog[PORT_ANALOG_RIGHT_TRIGGER] = (unsigned char)values[5];
	if (values[6] < 8)
		state->buttons = ways[values[6]];
	for (i = 0; i < count && i < sizeof(pressed) / sizeof(pressed[0]); i++)
	{
		switch (pressed[i])
		{
		case 1: state->analog[pad->swap_xy ? PORT_ANALOG_Y : PORT_ANALOG_X] = 0xff; break;
		case 2: state->analog[PORT_ANALOG_A] = 0xff; break;
		case 3: state->analog[PORT_ANALOG_B] = 0xff; break;
		case 4: state->analog[pad->swap_xy ? PORT_ANALOG_X : PORT_ANALOG_Y] = 0xff; break;
		case 5: state->analog[PORT_ANALOG_WHITE] = 0xff; break;
		case 6: state->analog[PORT_ANALOG_BLACK] = 0xff; break;
		case 9: state->buttons |= PORT_PAD_BACK; break;
		case 10: state->buttons |= PORT_PAD_START; break;
		case 11: state->buttons |= PORT_PAD_LEFT_THUMB; break;
		case 12: state->buttons |= PORT_PAD_RIGHT_THUMB; break;
		default: break;
		}
	}
	return 1;
}

/* ---- the pad's thread ---- */

/* the buttons as bits: the eight digital ones, then A, B, X, Y, black, white
   (no trigger, which a copy may have elsewhere) */
static unsigned port_pspad_down(const struct port_pspad_state *state)
{
	unsigned down = state->buttons;
	int i;
	for (i = 0; i < PORT_ANALOG_LEFT_TRIGGER; i++)
		down |= state->analog[i] ? 0x100u << i : 0;
	return down;
}

/* looks whether a gamepad of the library shares this pad's presses; 1 when
   it has shown itself to be this one */
static int port_pspad_compare(struct port_pspad *pad, const struct port_pspad_state *state)
{
	struct timespec clock;
	long long now;
	long long when = 0;
	unsigned theirs = 0;
	const unsigned down = port_pspad_down(state);
	int i;
	clock_gettime(CLOCK_MONOTONIC, &clock);
	now = (long long)clock.tv_sec * 1000 + clock.tv_nsec / 1000000;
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
		pad->like = port_windows_gamepad_like(state->stick, pad->pressed - PORT_PSPAD_BEFORE_MS, &when, &theirs);
		pad->distance = (int)(when - pad->pressed);
		pad->push = 0;
		for (i = 0; i < 4; i++)
			pad->push |= state->stick[i] > PORT_PSPAD_PUSHED || state->stick[i] < -PORT_PSPAD_PUSHED;
	}
	if (now - pad->pressed < PORT_PSPAD_AFTER_MS)
		return 0;
	pad->pressed = 0;
	if (pad->like < 0)
	{
		pad->shared = pad->pushed = 0;
		if (__atomic_load_n(&port_pspad_beside, __ATOMIC_RELAXED))
			__atomic_store_n(&pad->apart, 1, __ATOMIC_RELAXED);
		return 0;
	}
	/* a copy has as many presses as this one, give or take the one on its way */
	port_windows_gamepad_like(NULL, pad->like, &when, &theirs);
	if (pad->distance < pad->least)
		pad->least = pad->distance;
	if (pad->distance > pad->most)
		pad->most = pad->distance;
	if (!pad->shared || pad->like != pad->like_before || theirs - pad->presses - pad->ahead + 1 > 2 ||
		pad->most - pad->least > PORT_PSPAD_SPREAD_MS)
	{
		pad->shared = pad->pushed = 0;
		pad->least = pad->most = pad->distance;
		pad->ahead = theirs - pad->presses;
		pad->like_before = pad->like;
	}
	pad->pushed += pad->push;
	return ++pad->shared >= PORT_PSPAD_SHARED_MOST && pad->pushed >= PORT_PSPAD_PUSHED_MOST;
}

/* the pad gives its port to the gamepad of the library that it is */
static void port_pspad_give_way(struct port_pspad *pad)
{
	int port;
	pthread_mutex_lock(&port_pspad_lock);
	port = pad->port;
	if (port >= 0)
		port_gamepad_disconnect(port);
	pad->port = -1;
	pad->told_out = 1;
	pthread_mutex_unlock(&port_pspad_lock);
	pad->shared = pad->pushed = 0;
	__atomic_store_n(&pad->apart, 0, __ATOMIC_RELAXED);
	if (port < 0)
		return;
	port_windows_gamepad_moves(pad->like, port);
	fprintf(stderr, "port runtime: gamepads: the PlayStation gamepad (%04lx:%04lx) in port %d is shown to Windows as an Xbox pad "
		"too, and plays as that one now\n", pad->model >> 16, pad->model & 0xffff, port + 1);
}

/* the pad's state goes to its port; a pad without one takes one first */
static void port_pspad_publish(struct port_pspad *pad, const struct port_pspad_state *state)
{
	int came = 0, out = 0, may_play;
	pthread_mutex_lock(&port_pspad_lock);
	may_play = !port_pspad_beside || __atomic_load_n(&pad->apart, __ATOMIC_RELAXED);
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
	if (came)
		fprintf(stderr, "port runtime: gamepads: a PlayStation gamepad (%04lx:%04lx) plays in port %d\n", pad->model >> 16,
			pad->model & 0xffff, pad->port + 1);
	pthread_mutex_unlock(&port_pspad_lock);
	if (out)
		fprintf(stderr, "port runtime: gamepads: a PlayStation gamepad (%04lx:%04lx) is there beside an Xbox pad. It may be the same "
			"one, shown to Windows twice. If it is another, press a button on it, and it plays.\n", pad->model >> 16,
			pad->model & 0xffff);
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

/* the report for two speeds, SPEEDS as they are kept in the pad's record;
   the bytes to send, or 0 for a pad that takes none of that length */
static unsigned long port_pspad_motors(struct port_pspad *pad, unsigned speeds, unsigned char *report)
{
	const int five = port_pspad_is_five(pad), wireless = pad->length > PORT_PSPAD_CABLE;
	const unsigned long least = wireless ? PORT_PSPAD_WIRELESS : 32;
	unsigned long length = pad->out_length, sum;
	unsigned char *at;
	int i;
	if (length > PORT_PSPAD_REPORT || length < least)
		return 0;
	/* (the system wants the longest report's length, whichever it is) */
	memset(report, 0, length);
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

/* opens the pad a second time, for writing (above); the sending lock held */
static void port_pspad_open_out(struct port_pspad *pad)
{
	unsigned short path[PORT_HOST_PAD_NAME];
	void *file;
	int i;
	for (i = 0; i < PORT_HOST_PAD_NAME - 1 && pad->name[i]; i++)
		path[i] = (unsigned char)pad->name[i];
	path[i] = 0;
	file = port_pspad_calls.write ? port_pspad_calls.open(path, 0x40000000ul, 3, NULL, 3, 0, NULL) : NULL;
	pad->out = file == (void *)-1 ? NULL : file;
	if (pad->out)
		return;
	pad->refused = PORT_PSPAD_REFUSED_MOST;
	fprintf(stderr, "port runtime: gamepads: the PlayStation gamepad (%04lx:%04lx) takes nothing for its motors, since another program "
		"keeps them; it does not rumble\n", pad->model >> 16, pad->model & 0xffff);
}

void port_playstation_send_rumble(void)
{
	static unsigned char report[PORT_PSPAD_REPORT];
	struct timespec clock;
	long long now;
	int i;
	clock_gettime(CLOCK_MONOTONIC, &clock);
	now = (long long)clock.tv_sec * 1000 + clock.tv_nsec / 1000000;
	pthread_mutex_lock(&port_pspad_send_lock);
	for (i = 0; i < PORT_PSPAD_COUNT; i++)
	{
		struct port_pspad *pad = &port_pspads[i];
		unsigned short strong = 0, weak = 0;
		unsigned speeds;
		unsigned long length, put = 0;
		int port, open;
		pthread_mutex_lock(&port_pspad_lock);
		open = pad->open;
		port = pad->port;
		pthread_mutex_unlock(&port_pspad_lock);
		if (!open || pad->refused >= PORT_PSPAD_REFUSED_MOST)
			continue;
		/* (one whose port another has now: its motors stop) */
		if (port >= 0)
			port_gamepad_rumble(port, &strong, &weak);
		speeds = (unsigned)(strong >> 8) << 8 | weak >> 8;
		if (speeds == pad->sent && (!speeds || now - pad->sent_at < PORT_PSPAD_HELD_MS))
			continue;
		if (!pad->out)
			port_pspad_open_out(pad);
		if (!pad->out)
			continue;
		length = port_pspad_motors(pad, speeds, report);
		if (length && port_pspad_calls.write(pad->out, report, length, &put, NULL))
		{
			pad->refused = 0;
			pad->sent_at = now;
			__atomic_store_n(&pad->sent, speeds, __ATOMIC_RELAXED);
		}
		else if (++pad->refused == PORT_PSPAD_REFUSED_MOST)
			fprintf(stderr, "port runtime: gamepads: the PlayStation gamepad (%04lx:%04lx) refuses what its motors are sent; it does "
				"not rumble\n", pad->model >> 16, pad->model & 0xffff);
	}
	pthread_mutex_unlock(&port_pspad_send_lock);
}

void port_playstation_motors_off(void)
{
	static unsigned char report[PORT_PSPAD_REPORT];
	int i;
	for (i = 0; i < PORT_PSPAD_COUNT; i++)
	{
		struct port_pspad *pad = &port_pspads[i];
		void *out = __atomic_load_n(&pad->out, __ATOMIC_ACQUIRE);
		unsigned long length, put;
		if (!out || !__atomic_load_n(&pad->sent, __ATOMIC_RELAXED))
			continue;
		length = port_pspad_motors(pad, 0, report);
		if (length)
			port_pspad_calls.write(out, report, length, &put, NULL);
	}
}

/* ---- the pad's thread, its loop ---- */

static void *port_pspad_thread(void *argument)
{
	struct port_pspad *pad = argument;
	struct port_pspad_state state;
	char report[PORT_PSPAD_REPORT];
	unsigned long got;
	int unread = 0;
	for (;;)
	{
		/* the longest report the pad describes is what the library wants to
		   be given; a pad without a cable may send a shorter one, whose rest
		   is nothing */
		got = 0;
		memset(report, 0, pad->length);
		if (!port_pspad_calls.read(pad->file, report, pad->length, &got, NULL))
			break;
		if (got && port_pspad_read_report(pad, report, got, &state))
		{
			unread = 0;
			if (port_pspad_compare(pad, &state))
				port_pspad_give_way(pad);
			port_pspad_publish(pad, &state);
		}
		else if (++unread == PORT_PSPAD_UNREAD)
			fprintf(stderr, "port runtime: gamepads: a PlayStation gamepad (%04lx:%04lx) reports in a form of its own, which "
				"another program has asked it for. Switch the gamepad off and on again, with that program closed.\n",
				pad->model >> 16, pad->model & 0xffff);
	}
	/* pulled out, or switched off */
	pthread_mutex_lock(&port_pspad_send_lock);
	if (pad->out)
		port_pspad_calls.close(pad->out);
	pad->out = NULL;
	pad->sent = 0;
	pthread_mutex_unlock(&port_pspad_send_lock);
	port_pspad_calls.close(pad->file);
	port_pspad_calls.forget(pad->told);
	pthread_mutex_lock(&port_pspad_lock);
	if (pad->port >= 0)
		port_gamepad_disconnect(pad->port);
	pad->port = -1;
	pad->open = 0;
	pthread_mutex_unlock(&port_pspad_lock);
	return NULL;
}

/* ---- the search (gamepad_windows.c's searching thread calls these) ---- */

/* opens a pad and starts its thread: 1, 0 when another program keeps the
   pad for itself, or -1 for any other reason */
static int port_pspad_open(struct port_pspad *pad)
{
	unsigned short path[PORT_HOST_PAD_NAME];
	port_pspad_sizes sizes;
	pthread_t thread;
	pthread_attr_t attributes;
	int i, started = 0;
	for (i = 0; i < PORT_HOST_PAD_NAME - 1 && pad->name[i]; i++)
		path[i] = (unsigned char)pad->name[i];
	path[i] = 0;
	/* to read, shared with every other program that has it open; it must be there */
	pad->file = port_pspad_calls.open(path, 0x80000000ul, 3, NULL, 3, 0, NULL);
	if (pad->file == (void *)-1 || !pad->file)
		return 0;
	pad->told = NULL;
	if (port_pspad_calls.describe(pad->file, &pad->told) && pad->told)
	{
		memset(sizes, 0, sizeof(sizes));
		if (port_pspad_calls.sizes(pad->told, sizes) == PORT_PSPAD_FINE && sizes[2] && sizes[2] <= PORT_PSPAD_REPORT)
		{
			pad->length = sizes[2];
			pad->out_length = sizes[3];
			if (pthread_attr_init(&attributes) == 0)
			{
				started = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED) == 0 &&
					pthread_create(&thread, &attributes, port_pspad_thread, pad) == 0;
				pthread_attr_destroy(&attributes);
			}
		}
		if (!started)
			port_pspad_calls.forget(pad->told);
	}
	if (!started)
		port_pspad_calls.close(pad->file);
	return started ? 1 : -1;
}

void port_playstation_search(void *library)
{
	static char refused[PORT_PSPAD_COUNT][PORT_HOST_PAD_NAME]; /* those already named */
	static int refused_count;
	const char *swap = port_setting("HALO2_PORT_GAMEPAD_SWAP_XY");
	struct port_host_pad pads[8];
	int count = port_host_other_gamepads(library, pads, 8), i, k, opened;
	for (i = 0; i < count && i < 8; i++)
	{
		struct port_pspad *pad = NULL;
		if (!port_host_playstation_pad(pads[i].model) || port_joypad_chosen(pads[i].model) || !port_pspad_load(library))
			continue;
		/* read already, or its own place in the table, or one nobody had,
		   or one whose pad is out */
		pthread_mutex_lock(&port_pspad_lock);
		for (k = 0; k < PORT_PSPAD_COUNT; k++)
			if (strcmp(port_pspads[k].name, pads[i].name) == 0)
				pad = &port_pspads[k];
		for (k = 0; k < PORT_PSPAD_COUNT && !pad; k++)
			if (!port_pspads[k].name[0])
				pad = &port_pspads[k];
		for (k = 0; k < PORT_PSPAD_COUNT && !pad; k++)
			if (!port_pspads[k].open)
				pad = &port_pspads[k];
		if (pad && pad->open)
			pad = NULL;
		if (pad)
		{
			if (strcmp(pad->name, pads[i].name) != 0)
			{
				pad->last_port = -1;
				pad->apart = 0;
			}
			pad->shared = pad->pushed = 0;
			pad->like = -1;
			pad->pressed = 0;
			pad->down = 0;
			strcpy(pad->name, pads[i].name);
			pad->model = pads[i].model;
			pad->swap_xy = swap && swap[0] == '1';
			pad->port = -1;
			pad->told_out = 0;
			/* (no thread sends to a pad that is not open) */
			pad->refused = 0;
			pad->sent = 0;
			pad->open = 1;
		}
		pthread_mutex_unlock(&port_pspad_lock);
		if (!pad)
			continue;
		opened = port_pspad_open(pad);
		if (opened == 1)
			continue;
		/* (nobody else changes a pad that has no thread) */
		pthread_mutex_lock(&port_pspad_lock);
		pad->open = 0;
		pthread_mutex_unlock(&port_pspad_lock);
		for (k = 0; k < refused_count && strcmp(refused[k], pads[i].name) != 0; k++)
			;
		if (opened == 0 && k == refused_count && refused_count < PORT_PSPAD_COUNT)
		{
			strcpy(refused[refused_count++], pads[i].name);
			fprintf(stderr, "port runtime: gamepads: a PlayStation gamepad (%04lx:%04lx) is plugged in, but another program keeps "
				"it for itself. Where that program shows it to Windows as an Xbox pad, the game plays with that.\n",
				pads[i].model >> 16, pads[i].model & 0xffff);
		}
	}
}

void port_playstation_beside(int others_play)
{
	pthread_mutex_lock(&port_pspad_lock);
	__atomic_store_n(&port_pspad_beside, others_play, __ATOMIC_RELAXED);
	pthread_mutex_unlock(&port_pspad_lock);
}

#endif
