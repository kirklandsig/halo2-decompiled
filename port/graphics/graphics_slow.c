/* port/graphics/graphics_slow.c: a line in the log for a frame that took
   far longer than those before it, with its causes in words.

   A player who sees the game stand still for a moment can send the log,
   and no more: so the line has to say by itself what the time went to.
   graphics_time.c measures the frame's rare and long steps (a shader made
   by the card's driver, textures made ready, waits for the card), the
   backend counts what it did in them (port_slow_count), and this file
   judges the frame and writes the line.

   A frame is slow when it takes longer than HALO2_PORT_SLOW_FRAMES says
   (milliseconds; unset 60, about two of the game's frames; 0: no lines and
   nothing measured for them) and more than half as long again as the
   frames before it: a computer that is slow all the time would otherwise
   get a line for every frame, and none of them would tell anything.

   The lines are held back when many come at once (PORT_SLOW_LINES, one
   more every PORT_SLOW_EVERY seconds): the next one says how many were
   left out. At the program's end one line sums them all up. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_time.h"

#define PORT_SLOW_MS 60                  /* a frame's milliseconds, unset */
#define PORT_SLOW_LINES 24               /* lines at once */
#define PORT_SLOW_EVERY 4                /* seconds until there is one more */
#define PORT_SLOW_LEAST 1500000u         /* what took less (ns) is not named */
#define PORT_SLOW_WHYS 4                 /* different reasons for a wait kept for a frame */

/* the limit in nanoseconds; 0 off; -1 not read yet */
static long long volatile port_slow_limit = -1;

uint64_t port_slow_over(void)
{
	if (port_slow_limit < 0)
	{
		char const *v = getenv("HALO2_PORT_SLOW_FRAMES");
		unsigned long ms = v && *v ? strtoul(v, NULL, 10) : PORT_SLOW_MS;
		port_slow_limit = (long long)(ms > 100000 ? 100000 : ms) * 1000000;
	}
	return (uint64_t)port_slow_limit;
}

/* what the backend did since the last frame's end, and the waits for the
   card by their reasons. The game's thread alone writes them */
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

void port_slow_waited(uint64_t ns)
{
	int i;
	for (i = 0; i < PORT_SLOW_WHYS - 1 && port_slow_whys[i].words && port_slow_whys[i].words != port_slow_reason; i++)
	{
	}
	if (!port_slow_whys[i].words)
		port_slow_whys[i].words = port_slow_reason ? port_slow_reason : "its commands";
	port_slow_whys[i].ns += ns;
	port_slow_reason = NULL;
}

/* ---- the words ---- */

/* more words after those there are, as far as there is room (the Windows
   build has the call with the words' own arguments alone) */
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
	SLOW_SHADERS, SLOW_TEXTURES, SLOW_CARD, SLOW_MEMORY, SLOW_PICTURE, SLOW_OWN, SLOW_WORK, SLOW_STILL, SLOW_CAUSES
};
static char const *const port_slow_short[SLOW_CAUSES] = {
	"shaders", "textures", "waiting for the card", "pictures moved between the card and the game's memory",
	"the finished picture handed on", "the frame file or the check", "the game's own work and its drawing",
	"the game's thread standing still"
};

/* a frame's time by its causes. The parts timed for a times' file alone
   (the vertices, a draw's triangles) belong to the work */
static void port_slow_split(struct port_slow_frame const *f, uint64_t out[SLOW_CAUSES])
{
	uint64_t rest = 0;
	int part;
	memset(out, 0, SLOW_CAUSES * sizeof(*out));
	for (part = 0; part < PORT_TIME_PARTS; part++)
		switch (part)
		{
		case PORT_TIME_PIPELINE: out[SLOW_SHADERS] += f->ns[part]; break;
		case PORT_TIME_TEXTURE: out[SLOW_TEXTURES] += f->ns[part]; break;
		case PORT_TIME_WAIT: out[SLOW_CARD] += f->ns[part]; break;
		case PORT_TIME_MEMORY: out[SLOW_MEMORY] += f->ns[part]; break;
		case PORT_TIME_PRESENT: out[SLOW_PICTURE] += f->ns[part]; break;
		case PORT_TIME_CHECK: case PORT_TIME_FILE: out[SLOW_OWN] += f->ns[part]; break;
		case PORT_TIME_PACE: break;
		default: rest += f->ns[part]; break;
		}
	/* of the rest, what the thread had a processor for (where the host
	   counts that), and what it had not */
	out[SLOW_WORK] = f->worked_ns < rest ? f->worked_ns : rest;
	out[SLOW_STILL] = rest - out[SLOW_WORK];
}

static void port_slow_words(char *out, size_t room, struct port_slow_frame const *f, int cause)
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
		port_slow_add(out, room, "%lu texture%s made ready for the card (%lu.%lu MB",
			n[PORT_SLOW_TEXTURES] + n[PORT_SLOW_TEXTURES_AGAIN],
			n[PORT_SLOW_TEXTURES] + n[PORT_SLOW_TEXTURES_AGAIN] == 1 ? " was" : "s were",
			n[PORT_SLOW_TEXTURE_BYTES] / 1000000, n[PORT_SLOW_TEXTURE_BYTES] / 100000 % 10);
		if (n[PORT_SLOW_TEXTURES_AGAIN])
			port_slow_add(out, room, ", %lu of them once more", n[PORT_SLOW_TEXTURES_AGAIN]);
		port_slow_add(out, room, ")");
		break;
	case SLOW_CARD:
		port_slow_add(out, room, "waited for the card");
		for (i = 0; i < PORT_SLOW_WHYS; i++)
			if (f->whys[i].words && f->whys[i].ns >= PORT_SLOW_LEAST)
				port_slow_add(out, room, "%s%s", any++ ? "; " : " (", f->whys[i].words);
		if (any)
			port_slow_add(out, room, ")");
		break;
	case SLOW_WORK:
		port_slow_add(out, room, "the game worked and drew (%lu draw%s, %lu triangle%s)", f->draws, f->draws == 1 ? "" : "s",
			f->triangles, f->triangles == 1 ? "" : "s");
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

/* the line for a frame, the longest cause first (for the test too) */
void port_slow_text(char *out, size_t room, struct port_slow_frame const *f)
{
	uint64_t split[SLOW_CAUSES];
	int i, k, any = 0;
	port_slow_split(f, split);
	out[0] = 0;
	port_slow_add(out, room, "graphics: a slow frame, %lu:%02lu into the run: %lu ms, those before it %lu", f->second / 60,
		f->second % 60, port_slow_ms(f->frame_ns), port_slow_ms(f->usual_ns));
	for (i = 0; i < SLOW_CAUSES; i++)
	{
		int most = 0;
		for (k = 1; k < SLOW_CAUSES; k++)
			if (split[k] > split[most])
				most = k;
		if (split[most] < PORT_SLOW_LEAST)
			break;
		port_slow_add(out, room, "%s%lu ms ", any++ ? "; " : ". ", port_slow_ms(split[most]));
		port_slow_words(out, room, f, most);
		split[most] = 0;
	}
	if (f->left_out)
		port_slow_add(out, room, " (%lu more slow frames had no line)", f->left_out);
}

/* ---- the frames ---- */

static struct
{
	unsigned long frames, slow, left_out;
	uint64_t usual, longest, slow_ns, causes[SLOW_CAUSES];
	double lines;                        /* lines there are still */
	unsigned long second;                /* and the second they were last counted */
	int at_exit;
} port_slow;

static void port_slow_at_exit(void)
{
	char text[900];
	int i, any = 0;
	if (!port_slow.slow)
		return;
	text[0] = 0;
	port_slow_add(text, sizeof(text), "graphics: slow frames in this run: %lu of %lu, the longest %lu ms, %lu ms together",
		port_slow.slow, port_slow.frames, port_slow_ms(port_slow.longest), port_slow_ms(port_slow.slow_ns));
	for (i = 0; i < SLOW_CAUSES; i++)
	{
		int k, most = 0;
		for (k = 1; k < SLOW_CAUSES; k++)
			if (port_slow.causes[k] > port_slow.causes[most])
				most = k;
		if (port_slow.causes[most] < PORT_SLOW_LEAST)
			break;
		port_slow_add(text, sizeof(text), "%s%lu ms %s", any++ ? ", " : ": ", port_slow_ms(port_slow.causes[most]),
			port_slow_short[most]);
		port_slow.causes[most] = 0;
	}
	fprintf(stderr, "%s\n", text);
}

/* whether a frame is slow beside those before it, which it then joins: a
   frame counts at most twice what they took, so one long stop moves them
   little and a computer that has become slow is known after some seconds */
int port_slow_judge(uint64_t *usual, uint64_t frame_ns, uint64_t limit)
{
	int const slow = *usual && frame_ns > limit && frame_ns > *usual + *usual / 2;
	uint64_t const counted = *usual && frame_ns > 2 * *usual ? 2 * *usual : frame_ns;
	*usual = *usual ? (*usual * 31 + counted) / 32 : frame_ns;
	return slow;
}

/* a frame's end (graphics_time.c): judged, told, and what was counted for
   it begun anew */
void port_slow_frame(struct port_slow_frame *f)
{
	uint64_t const before = port_slow.usual;
	uint64_t split[SLOW_CAUSES];
	int i;
	port_slow.frames++;
	if (port_slow_judge(&port_slow.usual, f->frame_ns, port_slow_over()))
	{
		char text[1200];
		if (!port_slow.at_exit)
		{
			port_slow.at_exit = 1;
			port_slow.lines = PORT_SLOW_LINES;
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
		port_slow.lines += (double)(f->second - port_slow.second) / PORT_SLOW_EVERY;
		port_slow.second = f->second;
		if (port_slow.lines > PORT_SLOW_LINES)
			port_slow.lines = PORT_SLOW_LINES;
		if (port_slow.lines >= 1)
		{
			port_slow.lines -= 1;
			f->left_out = port_slow.left_out;
			port_slow.left_out = 0;
			port_slow_text(text, sizeof(text), f);
			fprintf(stderr, "%s\n", text);
		}
		else
			port_slow.left_out++;
	}
	memset(port_slow_counts, 0, sizeof(port_slow_counts));
	memset(port_slow_whys, 0, sizeof(port_slow_whys));
}
