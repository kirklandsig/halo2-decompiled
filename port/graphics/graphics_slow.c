/* port/graphics/graphics_slow.c logs why a frame takes much longer than
   usual and where the time goes when the frame rate stays low.

   Start at port_slow_frame. For a single slow frame, port_slow_split
   divides the time by cause and port_slow_format writes the explanation.
   For a low frame rate, follow port_steady_frame in the last section.

   A player who sees the game stand still for a moment can send the log,
   and no more: so the line has to say by itself what the time went to.
   graphics_time.c measures the frame's rare and long steps (a shader made
   by the card's driver, textures made ready, waits for the card), the
   backend counts what it did in them (port_slow_count), and this file
   judges the frame and writes the line.

   A frame is slow when it takes longer than HALO2_PORT_SLOW_FRAMES says
   (milliseconds, unset 60, about two of the game's frames, 0 disables
   these lines) and more than half as long again as the
   frames before it: a computer that is slow all the time would otherwise
   get a line for every frame, and none of them would tell anything.

   The lines are held back when many come at once (PORT_SLOW_LINES, one
   more every PORT_SLOW_EVERY seconds): the next one says how many were
   left out. If any were slow, one line sums them up at exit.

   A picture that takes 45 ms again and again is no slow one beside those
   before it. A rate that stays low has a line of its own, with the time of
   a picture by its parts (the last section). */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_time.h"

#define PORT_SLOW_MS 60                  /* a frame's milliseconds, unset */
#define PORT_SLOW_MAX_MS 100000
#define PORT_SLOW_SMOOTHING 32           /* divisor for the new frame's share of the average */
#define PORT_SLOW_LINES 24               /* lines at once */
#define PORT_SLOW_EVERY 4                /* seconds until there is one more */
#define PORT_SLOW_LEAST 1500000u         /* Minimum time in nanoseconds to name a cause or wait reason.
                                           Always name the game's longest wait when reporting its waits. */

/* the limit in nanoseconds; 0 off; -1 not read yet */
static long long volatile port_slow_limit = -1;

uint64_t port_slow_over(void)
{
	if (port_slow_limit < 0)
	{
		char const *v = getenv("HALO2_PORT_SLOW_FRAMES");
		unsigned long ms = v && *v ? strtoul(v, NULL, 10) : PORT_SLOW_MS;
		port_slow_limit = (long long)(ms > PORT_SLOW_MAX_MS ? PORT_SLOW_MAX_MS : ms) * 1000000;
	}
	return (uint64_t)port_slow_limit;
}

/* what the backend did since the last frame's end, and the waits for the
   card by their reasons. The thread that owns the device writes them */
static unsigned long port_slow_counts[PORT_SLOW_COUNTS];
static struct port_slow_why port_slow_whys[PORT_SLOW_WHYS];
static char const *port_slow_reason;

void port_slow_count(int what, unsigned long number)
{
	port_slow_counts[what] += number;
}

void port_slow_waits_for(char const *words)
{
	port_slow_reason = words;
}

/* Match a reason by pointer or take the first empty slot. The last slot collects any overflow. */
static inline __attribute__((always_inline)) struct port_slow_why *port_slow_wait_slot(
	struct port_slow_why whys[PORT_SLOW_WHYS], char const *reason)
{
	int i;
	for (i = 0; i < PORT_SLOW_WHYS - 1; i++)
		if (!whys[i].words || whys[i].words == reason)
			break;
	return &whys[i];
}

void port_slow_waited(uint64_t ns)
{
	struct port_slow_why *why = port_slow_wait_slot(port_slow_whys, port_slow_reason);
	if (!why->words)
		why->words = port_slow_reason ? port_slow_reason : "its commands";
	why->ns += ns;
	why->times++;
	port_slow_reason = NULL;
}

/* ---- the words ---- */

/* Append formatted text to OUT within the space left in ROOM.
   The Windows build needs a direct call to snprintf with the
   caller's format and arguments. */
#define port_slow_add(out, room, ...) \
	do \
	{ \
		size_t const used = strlen(out); \
		if (used + 1 < (room)) \
			snprintf((out) + used, (room) - used, __VA_ARGS__); \
	} while (0)

static unsigned long port_slow_ms(uint64_t ns)
{
	return (unsigned long)((ns + 500000) / 1000000);
}

/* a frame's causes: each its time and its words */
enum
{
	SLOW_SHADERS, SLOW_TEXTURES, SLOW_CARD, SLOW_MEMORY, SLOW_PICTURE, SLOW_FILE_OR_CHECK, SLOW_WORK,
	SLOW_WAITED, SLOW_PACE, SLOW_STILL, SLOW_SECOND, SLOW_CAUSES
};
static char const *const port_slow_short[SLOW_CAUSES] = {
	"shaders", "textures", "waiting for the card", "pictures moved between the card and the game's memory",
	"the finished picture handed on", "the frame file or the check", "the game's own work and its drawing",
	"the game waiting for files or memory", "the display's pace and pictures held back", "the game's thread standing still",
	"the second thread's vertices and drawing"
};

/* what the thread that does the file work had in hand (enum port_file_work) */
static char const *const port_slow_work[PORT_WORKS] = {
	"memory or another thread", "its checkpoint", "a level's data", "a map's copy on its way to the disk", "a save", "a file"
};

/* Divide the game thread's time outside the rare steps into
   time waiting for another thread, time working and time without a processor.
   The game waits in busy loops, so subtract both the elapsed time and the
   processor time of those loops first. Where the host has no processor
   clock, count the remaining time as work. The two clocks are read at
   different times, so limit each share to the time still available. */
struct port_slow_rest port_slow_rest(struct port_slow_frame const *f)
{
	struct port_slow_rest out = {0, 0, 0};
	uint64_t rest = 0, own;
	int i;
	for (i = 0; i < PORT_TIME_PARTS; i++)
		if (!port_time_is_rare(i))
			rest += f->ns[i] - f->beside_ns[i];
	for (i = 0; i < PORT_WORKS; i++)
		out.waited += f->waits.ns[i];
	if (out.waited > rest)
		out.waited = rest;
	own = f->worked_ns > f->waits.own_ns ? f->worked_ns - f->waits.own_ns : 0;
	out.worked = own < rest - out.waited ? own : rest - out.waited;
	out.still = rest - out.waited - out.worked;
	return out;
}

/* Return the part of the game's wait for the second thread that we
   attribute to PART. ALL is the total time of that thread's separately
   timed steps. Count those steps first. If they take longer than the
   game waits, divide the wait in proportion to their times. */
static uint64_t port_slow_beside(struct port_slow_frame const *f, int part, uint64_t all)
{
	return all <= f->ns[PORT_TIME_SECOND] ? f->beside_ns[part] :
		(uint64_t)((double)f->beside_ns[part] / (double)all * (double)f->ns[PORT_TIME_SECOND]);
}

/* a frame's time by its causes. On the game thread, the parts timed only when
   all parts are measured (the vertices, a draw's triangles) go into port_slow_rest */
static void port_slow_split(struct port_slow_frame const *f, uint64_t out[SLOW_CAUSES])
{
	struct port_slow_rest const rest = port_slow_rest(f);
	uint64_t beside = 0, all = 0;
	int part;
	memset(out, 0, SLOW_CAUSES * sizeof(*out));
	for (part = 0; part < PORT_TIME_PARTS; part++)
		if (port_time_is_rare(part))
			all += f->beside_ns[part];
	for (part = 0; part < PORT_TIME_PARTS; part++)
	{
		uint64_t ns = f->ns[part] - f->beside_ns[part];
		if (port_time_is_rare(part))
		{
			uint64_t share = port_slow_beside(f, part, all);
			ns += share;
			beside += share;
		}
		switch (part)
		{
		case PORT_TIME_PIPELINE: out[SLOW_SHADERS] += ns; break;
		case PORT_TIME_TEXTURE: out[SLOW_TEXTURES] += ns; break;
		case PORT_TIME_WAIT: out[SLOW_CARD] += ns; break;
		case PORT_TIME_MEMORY: out[SLOW_MEMORY] += ns; break;
		case PORT_TIME_PRESENT: out[SLOW_PICTURE] += ns; break;
		case PORT_TIME_CHECK: case PORT_TIME_FILE: out[SLOW_FILE_OR_CHECK] += ns; break;
		/* (the wait for the display is a cause where the
		   frame stands for several, or did little else) */
		case PORT_TIME_PACE: out[SLOW_PACE] += f->held || ns > f->frame_ns / 2 ? ns : 0; break;
		default: break;
		}
	}
	out[SLOW_SECOND] = f->ns[PORT_TIME_SECOND] > beside ? f->ns[PORT_TIME_SECOND] - beside : 0;
	out[SLOW_WORK] = rest.worked;
	out[SLOW_WAITED] = rest.waited;
	out[SLOW_STILL] = rest.still;
}

/* Return the first index with the longest remaining time, keeping ties in report order. */
static int port_slow_longest(uint64_t const times[], int count)
{
	int i, most = 0;
	for (i = 1; i < count; i++)
		if (times[i] > times[most])
			most = i;
	return most;
}

/* what the game waited for, the longest first */
static void port_slow_waits(char *out, size_t room, struct port_slow_frame const *f, uint64_t waited)
{
	uint64_t left[PORT_WORKS];
	int any = 0, i;
	memcpy(left, f->waits.ns, sizeof(left));
	port_slow_add(out, room, "the game waited for ");
	for (i = 0; i < PORT_WORKS; i++)
	{
		int most = port_slow_longest(left, PORT_WORKS);
		if (any && left[most] < PORT_SLOW_LEAST)
			break;
		port_slow_add(out, room, "%s%s", any++ ? ", " : "", port_slow_work[most]);
		if (f->waits.ns[most] < waited)
			port_slow_add(out, room, " (%lu ms)", port_slow_ms(left[most]));
		left[most] = 0;
	}
}

/* Append the explanation for one cause. ns is its share of the frame after port_slow_split. */
static void port_slow_words(char *out, size_t room, struct port_slow_frame const *f, int cause, uint64_t ns)
{
	unsigned long const *n = f->counts;
	int i, any = 0;
	switch (cause)
	{
	case SLOW_SHADERS:
		if (n[PORT_SLOW_LEVELS])
			port_slow_add(out, room, "a level's shaders were made before its first picture");
		if (n[PORT_SLOW_SHADERS])
			port_slow_add(out, room, "%sthe card's driver made %lu shader%s that nothing had drawn with before",
				n[PORT_SLOW_LEVELS] ? ", and " : "", n[PORT_SLOW_SHADERS], n[PORT_SLOW_SHADERS] == 1 ? "" : "s");
		else if (!n[PORT_SLOW_LEVELS])
			port_slow_add(out, room, n[PORT_SLOW_SHADERS_IN_HAND] ? "waited for a shader the card's driver was still making" :
				"shaders were put together");
		break;
	case SLOW_TEXTURES:
	{
		unsigned long const textures = n[PORT_SLOW_TEXTURES] + n[PORT_SLOW_TEXTURES_AGAIN];
		port_slow_add(out, room, "%lu texture%s made ready for the card (%lu.%lu MB",
			textures, textures == 1 ? " was" : "s were",
			n[PORT_SLOW_TEXTURE_BYTES] / 1000000, n[PORT_SLOW_TEXTURE_BYTES] / 100000 % 10);
		if (n[PORT_SLOW_TEXTURES_AGAIN])
			port_slow_add(out, room, ", %lu of them once more", n[PORT_SLOW_TEXTURES_AGAIN]);
		port_slow_add(out, room, ")");
		break;
	}
	case SLOW_CARD:
		port_slow_add(out, room, "waited for the card");
		for (i = 0; i < PORT_SLOW_WHYS; i++)
			if (f->whys[i].words && f->whys[i].ns >= PORT_SLOW_LEAST)
				port_slow_add(out, room, "%s%s", any++ ? "; " : " (", f->whys[i].words);
		if (any)
			port_slow_add(out, room, ")");
		break;
	case SLOW_WORK:
	case SLOW_SECOND:
		port_slow_add(out, room, "%s (%lu draw%s, %lu triangle%s)",
			cause == SLOW_WORK ? "the game worked and drew" : "the game waited for the second thread, which drew",
			f->draws, f->draws == 1 ? "" : "s", f->triangles, f->triangles == 1 ? "" : "s");
		break;
	case SLOW_WAITED:
		port_slow_waits(out, room, f, ns);
		break;
	case SLOW_PACE:
		if (!f->held)
			port_slow_add(out, room, "waited for the display");
		else
			port_slow_add(out, room, "the game held %lu picture%s back, as the console does at a return to a checkpoint, a cut "
				"or a new place, until the textures there are read", f->held, f->held == 1 ? "" : "s");
		break;
	case SLOW_STILL:
		port_slow_add(out, room, "the game's thread stood still (it read the disk, or other programs had the processors)");
		break;
	case SLOW_PICTURE:
		port_slow_add(out, room, f->on_card ? "the finished picture was handed on" :
			"waited for the threads that draw the picture");
		break;
	default:
		port_slow_add(out, room, "%s", port_slow_short[cause]);
		break;
	}
}

/* Take the longest remaining cause and its time, or return -1 below the reporting threshold. */
static int port_slow_take_cause(uint64_t times[SLOW_CAUSES], uint64_t *ns)
{
	int const most = port_slow_longest(times, SLOW_CAUSES);
	if (times[most] < PORT_SLOW_LEAST)
		return -1;
	*ns = times[most];
	times[most] = 0;
	return most;
}

/* Format a frame's causes in descending order, clearing each time as it is printed. */
static void port_slow_format(char *out, size_t room, struct port_slow_frame const *f, uint64_t split[SLOW_CAUSES])
{
	uint64_t ns;
	int most, any = 0;
	out[0] = 0;
	port_slow_add(out, room, "graphics: a slow frame, %lu:%02lu into the run: %lu ms, those before it %lu", f->second / 60,
		f->second % 60, port_slow_ms(f->frame_ns), port_slow_ms(f->usual_ns));
	while ((most = port_slow_take_cause(split, &ns)) >= 0)
	{
		port_slow_add(out, room, "%s%lu ms ", any++ ? "; " : ". ", port_slow_ms(ns));
		port_slow_words(out, room, f, most, ns);
	}
	if (f->left_out)
		port_slow_add(out, room, " (%lu more slow frames had no line)", f->left_out);
}

/* Write to OUT the line that port_slow_frame logs for a slow frame like F. The tests use it.
   The run's totals stay as they are. */
void port_slow_text(char *out, size_t room, struct port_slow_frame const *f)
{
	uint64_t split[SLOW_CAUSES];
	port_slow_split(f, split);
	port_slow_format(out, room, f, split);
}

/* ---- the frames ---- */

/* Exit can run on another thread while the game still finishes frames.
   Keep the totals together and write both kinds of line outside the lock. */
static pthread_mutex_t port_slow_lock = PTHREAD_MUTEX_INITIALIZER;
static struct port_slow_run
{
	unsigned long frames, slow, left_out;
	uint64_t usual, longest, slow_ns, causes[SLOW_CAUSES];
	double lines_left;                   /* fractions accrue between frames */
	unsigned long second;                /* last update of lines_left, in seconds */
	int at_exit, done;
} port_slow;

static void port_slow_at_exit(void)
{
	struct port_slow_run run;
	char text[900];
	uint64_t ns;
	int most, any = 0;
	pthread_mutex_lock(&port_slow_lock);
	run = port_slow;
	port_slow.done = 1;
	pthread_mutex_unlock(&port_slow_lock);
	if (!run.slow)
		return;
	text[0] = 0;
	port_slow_add(text, sizeof(text), "graphics: slow frames in this run: %lu of %lu, the longest %lu ms, %lu ms together",
		run.slow, run.frames, port_slow_ms(run.longest), port_slow_ms(run.slow_ns));
	while ((most = port_slow_take_cause(run.causes, &ns)) >= 0)
		port_slow_add(text, sizeof(text), "%s%lu ms %s", any++ ? ", " : ": ", port_slow_ms(ns), port_slow_short[most]);
	fprintf(stderr, "%s\n", text);
}

/* Return 1 if the frame exceeds LIMIT and takes more than one and a
   half times the usual time. The first frame sets *usual and returns 0.
   Update *usual after every frame. Count at most twice the previous
   usual time so one long stop changes the average little. */
int port_slow_judge(uint64_t *usual, uint64_t frame_ns, uint64_t limit)
{
	int const slow = *usual && frame_ns > limit && frame_ns > *usual + *usual / 2;
	uint64_t const counted = *usual && frame_ns > 2 * *usual ? 2 * *usual : frame_ns;
	*usual = *usual ? (*usual * (PORT_SLOW_SMOOTHING - 1) + counted) / PORT_SLOW_SMOOTHING : frame_ns;
	return slow;
}

static void port_steady_frame(struct port_slow_frame const *f);

/* Check the finished frame against earlier frames and track the frame rate.
   graphics_time.c calls this at the end of each measured frame when slow
   frame logging is on. Add slow frames to the exit report and log them
   as the line limit allows.
   Clear the backend counts and recorded waits for the next frame.
   Keep the pending reason until the next wait for the card. */
void port_slow_frame(struct port_slow_frame *f)
{
	pthread_mutex_lock(&port_slow_lock);
	if (port_slow.done)
	{
		pthread_mutex_unlock(&port_slow_lock);
		return;
	}
	uint64_t const before = port_slow.usual;
	uint64_t split[SLOW_CAUSES];
	int i, write_line = 0;
	port_slow.frames++;
	if (port_slow_judge(&port_slow.usual, f->frame_ns, port_slow_over()))
	{
		if (!port_slow.at_exit)
		{
			port_slow.at_exit = 1;
			port_slow.lines_left = PORT_SLOW_LINES;
			port_slow.second = f->second;
			atexit(port_slow_at_exit);
		}
		f->usual_ns = before;
		memcpy(f->counts, port_slow_counts, sizeof(f->counts));
		memcpy(f->whys, port_slow_whys, sizeof(f->whys));
		port_slow.slow++;
		port_slow.slow_ns += f->frame_ns;
		if (f->frame_ns > port_slow.longest)
			port_slow.longest = f->frame_ns;
		port_slow_split(f, split);
		for (i = 0; i < SLOW_CAUSES; i++)
			port_slow.causes[i] += split[i];
		port_slow.lines_left += (double)(f->second - port_slow.second) / PORT_SLOW_EVERY;
		port_slow.second = f->second;
		if (port_slow.lines_left > PORT_SLOW_LINES)
			port_slow.lines_left = PORT_SLOW_LINES;
		if (port_slow.lines_left >= 1)
		{
			port_slow.lines_left -= 1;
			f->left_out = port_slow.left_out;
			port_slow.left_out = 0;
			write_line = 1;
		}
		else
			port_slow.left_out++;
	}
	pthread_mutex_unlock(&port_slow_lock);
	if (write_line)
	{
		char text[1200];
		port_slow_format(text, sizeof(text), f, split);
		fprintf(stderr, "%s\n", text);
	}
	port_steady_frame(f);
	memset(port_slow_counts, 0, sizeof(port_slow_counts));
	memset(port_slow_whys, 0, sizeof(port_slow_whys));
}

/* ---- a rate that stays low ----

   The game aims for 30 pictures a second (25 at 50 Hz). Between measurements
   we check the rate after accumulating at least two seconds of frame times.
   Below 28 pictures a second at 60 Hz, or proportionally fewer at 50 Hz,
   we time every part of the next PORT_STEADY_MEASURED frames.
   If their rate is low too, we log the average time per frame for the
   game, drawing and waits for the card. When the average wait rounds to
   at least 0.1 ms, we report how often each recorded reason occurs per frame.
   The last slot combines any extra reasons under the first name it receives.
   After a report, we wait at least PORT_STEADY_APART frames before
   measuring again. We stop measuring after PORT_STEADY_LINES reports. */

#define PORT_STEADY_LOOK 2000000000ull   /* the nanoseconds between two looks */
#define PORT_STEADY_RATE 28              /* fewer pictures a second than this at 60 Hz are too few */
#define PORT_STEADY_MEASURED 30
#define PORT_STEADY_APART 900            /* frames before another measurement may begin */
#define PORT_STEADY_LINES 60             /* a run's, at most */

static struct
{
	unsigned long frames;                /* since the last look, or those measured */
	uint64_t frames_ns;
	int measuring;
	unsigned long frames_until_next_measurement, lines_written;
	uint64_t ns[PORT_TIME_PARTS];        /* of the frames measured: */
	uint64_t beside_ns;
	unsigned long draws, triangles, counts[PORT_SLOW_COUNTS];
	struct port_slow_why whys[PORT_SLOW_WHYS];
	struct port_time_totals before;
} port_steady;

/* the parts in a player's words; those with the same words are one */
static char const *const port_steady_words[PORT_TIME_PARTS] = {
	[PORT_TIME_GAME] = "the game", [PORT_TIME_PUSH] = "triangles and clears", [PORT_TIME_VERTEX] = "vertices",
	[PORT_TIME_DRAW] = "triangles and clears", [PORT_TIME_RECORD] = "draws handed to the card",
	[PORT_TIME_COMPARE] = "textures compared", [PORT_TIME_TEXTURE] = "textures made ready",
	[PORT_TIME_PIPELINE] = "shaders",
	[PORT_TIME_MEMORY] = "pictures moved between the card and the game's memory", [PORT_TIME_WAIT] = "waiting for the card",
	[PORT_TIME_RASTER] = "drawing by the processor", [PORT_TIME_CLEAR] = "triangles and clears",
	[PORT_TIME_PRESENT] = "the finished picture", [PORT_TIME_CHECK] = "the check", [PORT_TIME_FILE] = "the frame file",
	[PORT_TIME_PACE] = "waiting for the display", [PORT_TIME_SECOND] = "the game waiting for the second thread"
};

/* whether so many frames in that time are too few a second */
static int port_steady_low(unsigned long frames, uint64_t ns)
{
	unsigned long const refresh_hz = port_graphics.parameters.FullScreen_RefreshRateInHz;
	return (uint64_t)frames * 60 * 1000000000u < ns * PORT_STEADY_RATE * (refresh_hz ? refresh_hz : 60);
}

/* tenths of a millisecond a frame */
static unsigned long port_steady_tenths(uint64_t ns)
{
	return (unsigned long)((ns / port_steady.frames + 50000) / 100000);
}

/* Return the time of all parts that share PART's words. Return 0 if an earlier part has the
   same words, since the line names them once, at that part. */
static uint64_t port_steady_part(int part)
{
	uint64_t ns = 0;
	int i;
	for (i = 0; i < PORT_TIME_PARTS; i++)
		if (!strcmp(port_steady_words[i], port_steady_words[part]))
		{
			if (i < part)
				return 0;
			ns += port_steady.ns[i];
		}
	return ns;
}

/* why it waited for the card, how long and how often in a frame */
static void port_steady_waits(char *out, size_t room)
{
	int i;
	for (i = 0; i < PORT_SLOW_WHYS && port_steady.whys[i].words; i++)
	{
		struct port_slow_why const *why = &port_steady.whys[i];
		unsigned long const tenths = port_steady_tenths(why->ns), times = why->times * 10 / port_steady.frames;
		port_slow_add(out, room, "%s%s: %lu.%lu, %lu.%lu times", i ? "; " : " (", why->words, tenths / 10, tenths % 10,
			times / 10, times % 10);
	}
	if (i)
		port_slow_add(out, room, ")");
}

static void port_steady_say(unsigned long second)
{
	unsigned long const n = port_steady.frames, *const counts = port_steady.counts, *const before = port_steady.before.counts;
	unsigned long const rate_tenths = (unsigned long)((uint64_t)n * 10000000000ull / port_steady.frames_ns);
	unsigned long tenths = port_steady_tenths(port_steady.frames_ns);
	struct port_time_totals now;
	char text[1200] = "";
	int part, any = 0;
	port_time_totals_get(&now);
	port_slow_add(text, sizeof(text), "graphics: %lu.%lu pictures a second, %lu:%02lu into the run. One took %lu.%lu ms:",
		rate_tenths / 10, rate_tenths % 10, second / 60, second % 60, tenths / 10, tenths % 10);
	for (part = 0; part < PORT_TIME_PARTS; part++)
	{
		if (!(tenths = port_steady_tenths(port_steady_part(part))))
			continue;
		port_slow_add(text, sizeof(text), "%s %lu.%lu %s", any++ ? "," : "", tenths / 10, tenths % 10, port_steady_words[part]);
		if (part == PORT_TIME_WAIT)
			port_steady_waits(text, sizeof(text));
	}
	if ((tenths = port_steady_tenths(port_steady.beside_ns)))
		port_slow_add(text, sizeof(text), "; of these %lu.%lu beside the game, on the second thread", tenths / 10, tenths % 10);
	port_slow_add(text, sizeof(text), ". In it: draws %lu, triangles %lu, passes %lu, copies %lu, pictures brought back from the "
		"card %lu, textures compared %lu (%lu KB)", port_steady.draws / n, port_steady.triangles / n,
		(now.counts[PORT_COUNT_PASSES] - before[PORT_COUNT_PASSES]) / n, (now.counts[PORT_COUNT_COPIES] - before[PORT_COUNT_COPIES]) / n,
		counts[PORT_SLOW_BROUGHT_BACK] / n, counts[PORT_SLOW_COMPARES] / n, counts[PORT_SLOW_COMPARE_BYTES] / n / 1024);
	fprintf(stderr, "%s\n", text);
}

/* Add this frame's wait times and counts to the measurement totals
   for each reason. The last slot collects any overflow. */
static void port_steady_whys(void)
{
	int i;
	for (i = 0; i < PORT_SLOW_WHYS && port_slow_whys[i].words; i++)
	{
		struct port_slow_why const *wait = &port_slow_whys[i];
		struct port_slow_why *why = port_slow_wait_slot(port_steady.whys, wait->words);
		if (!why->words)
			why->words = wait->words;
		why->ns += wait->ns;
		why->times += wait->times;
	}
}

static void port_steady_frame(struct port_slow_frame const *f)
{
	int i;
	port_steady.frames++;
	port_steady.frames_ns += f->frame_ns;
	if (port_steady.frames_until_next_measurement)
		port_steady.frames_until_next_measurement--;
	if (port_steady.measuring)
	{
		for (i = 0; i < PORT_TIME_PARTS; i++)
		{
			port_steady.ns[i] += f->ns[i];
			port_steady.beside_ns += f->beside_ns[i];
		}
		for (i = 0; i < PORT_SLOW_COUNTS; i++)
			port_steady.counts[i] += port_slow_counts[i];
		port_steady.draws += f->draws;
		port_steady.triangles += f->triangles;
		port_steady_whys();
		if (port_steady.frames < PORT_STEADY_MEASURED)
			return;
		port_time_all_parts(0);
		port_steady.measuring = 0;
		if (port_steady_low(port_steady.frames, port_steady.frames_ns))
		{
			port_steady_say(f->second);
			port_steady.frames_until_next_measurement = PORT_STEADY_APART;
			port_steady.lines_written++;
		}
	}
	else if (port_steady.frames_ns < PORT_STEADY_LOOK)
		return;
	else if (port_steady_low(port_steady.frames, port_steady.frames_ns) && !port_steady.frames_until_next_measurement &&
		port_steady.lines_written < PORT_STEADY_LINES)
	{
		memset(port_steady.ns, 0, sizeof(port_steady.ns));
		port_steady.beside_ns = 0;
		memset(port_steady.counts, 0, sizeof(port_steady.counts));
		memset(port_steady.whys, 0, sizeof(port_steady.whys));
		port_steady.draws = port_steady.triangles = 0;
		port_time_totals_get(&port_steady.before);
		port_time_all_parts(1);
		port_steady.measuring = 1;
	}
	port_steady.frames = 0;
	port_steady.frames_ns = 0;
}
