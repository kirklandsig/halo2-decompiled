/* port/window/window_title.c: what the window's title says beside the game's name. It says
   that the game loads while the picture shows nothing of it, and after the player's close
   what the game still does before it ends. With HALO2_PORT_WINDOW_TITLE_RATE=1 it also has
   the frame rate, new once a second. (docs/picture.md, "While the game loads" and "The frame
   rate in the title"; docs/closing.md)

   The presenting thread updates the title after a frame's events and
   after an answer within a long frame. Any thread can read the status.
   The first status request can also read the frame rate setting under
   window.c's lock. The title lock protects later changes to the values
   that a status request reads. */

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "window_parts.h"

/* the game loads once no frame has come for this long (seconds), or once what came in
   that time was black and slower than this (frames a second) */
#define PORT_WINDOW_LOADS 2.0
#define PORT_WINDOW_SLOW 10.0
/* and no longer once a picture follows the frame before it within this time (seconds) */
#define PORT_WINDOW_FLOWS 0.5
/* a level this many updates old is played, and does not load */
#define PORT_WINDOW_YOUNG 150

static pthread_mutex_t port_window_title_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	int rate; /* the frame rate is asked for, and the title can be set */
	/* where the next rate counts from: the last rate, the end of a load or the window's
	   opening. When that was, and the frames handed to the window by then */
	double rate_at;
	unsigned long handed_at;
	/* the rates given so far, and those among them whose text the title already read */
	unsigned long updates, same;
	/* the last rate's frames and seconds */
	unsigned long frames;
	double seconds;
	int loads;       /* the title says that the game loads */
	int fails;       /* it could not be set to say so, and is not asked again */
	double frame_at; /* when the last frame came */
	/* the black frames in a row, and when the first of them came */
	unsigned dark_frames;
	double dark_at;
	int closing;    /* the close's words are given */
	char text[128]; /* the last title the backend accepts, including any closing message */
} port_window_title;

void port_window_title_ask(void)
{
	port_window_title.rate = port_window_setting_is_on("HALO2_PORT_WINDOW_TITLE_RATE", "the title shows no frame rate");
}

int port_window_title_has_rate(void)
{
	return port_window_title.rate;
}

void port_window_title_opened(double now)
{
	pthread_mutex_lock(&port_window_title_lock);
	port_window_title.rate_at = port_window_title.frame_at = now;
	snprintf(port_window_title.text, sizeof(port_window_title.text), "%s", PORT_WINDOW_TITLE);
	pthread_mutex_unlock(&port_window_title_lock);
}

/* the title set to TEXT and kept for a status: 0 where the window cannot set it */
static int port_window_title_set(const char *text)
{
	if (!port_window_backend_used()->title(text))
		return 0;
	pthread_mutex_lock(&port_window_title_lock);
	snprintf(port_window_title.text, sizeof(port_window_title.text), "%s", text);
	pthread_mutex_unlock(&port_window_title_lock);
	return 1;
}

/* the frames handed to the window so far, the one at hand among them: the counts have that
   one only when all of it is done */
static unsigned long port_window_title_handed(int source)
{
	return port_window_frames_handed() + (source == PORT_WINDOW_AT_FRAME);
}

/* Return 1 while a close is pending so no other title replaces the
   closing message. Try once to show what the game still has to do,
   even if the backend rejects the title. An answer during a long
   frame can make this attempt too, when the picture gives no news.
   Return 0 when no close is pending. */
static int port_window_title_closing(void)
{
	const char *words = port_window_closing_words();
	char text[sizeof(port_window_title.text)];
	if (words && !port_window_title.closing)
	{
		port_window_title.closing = 1;
		snprintf(text, sizeof(text), "%s: %s", PORT_WINDOW_TITLE, words);
		port_window_title_set(text);
	}
	return words != NULL;
}

/* Show or clear the loading message in the title. Show it after
   PORT_WINDOW_LOADS seconds without a frame or with a run of black
   frames below PORT_WINDOW_SLOW frames per second.
   Black frames at the game's own pace are part of the game's picture.
   They do not start the message or clear one already shown.
   Clear it when a nonblack frame follows the previous frame within
   PORT_WINDOW_FLOWS seconds.

   Also clear the message while a level is in play, however slowly the
   PC draws. A level's clock starts while a slow PC may still be preparing
   its first frames. Count the level as in play from PORT_WINDOW_YOUNG
   updates on. */
static void port_window_title_loading(int source)
{
	const double now = port_window_clock(), since = now - port_window_title.frame_at;
	const char *words;
	unsigned updates;
	int loads = port_window_title.loads;
	if (port_window_level_ticks(&updates) && updates >= PORT_WINDOW_YOUNG)
		loads = 0;
	else if (source != PORT_WINDOW_AT_FRAME)
		loads |= since >= PORT_WINDOW_LOADS;
	else if (port_window_title.dark_frames)
	{
		const double dark = now - port_window_title.dark_at;
		loads |= dark >= PORT_WINDOW_LOADS && port_window_title.dark_frames < dark * PORT_WINDOW_SLOW;
	}
	else if (since <= PORT_WINDOW_FLOWS)
		loads = 0;
	if (source == PORT_WINDOW_AT_FRAME)
		port_window_title.frame_at = now;
	if (loads == port_window_title.loads || port_window_title.fails)
		return;
	words = loads ? PORT_WINDOW_TITLE ": loading, please wait" : PORT_WINDOW_TITLE;
	if (!port_window_title_set(words))
	{
		port_window_title.fails = 1;
		return;
	}
	port_window_title.loads = loads;
	/* the next rate is of the frames after this one */
	port_window_title.rate_at = now;
	port_window_title.handed_at = port_window_title_handed(source);
}

/* Once a second the title is given the frame rate: the frames handed to the window since the
   last one, over the time since then. Frames that a hidden window does not draw count too.

   The system is not asked when the title reads the same already. Its call is the slowest
   part of the events under Wine's own desktop, tens of milliseconds on a busy machine
   (docs/scripts_and_counts.md, "Where the events' time goes").
   Stop updating the frame rate if the backend rejects the title. */
static void port_window_title_give_rate(int source)
{
	const unsigned long handed = port_window_title_handed(source);
	const double now = port_window_clock(), since = now - port_window_title.rate_at;
	char text[sizeof(port_window_title.text)];
	int given, same;
	if (!port_window_title.rate || port_window_title.loads || since < 1.0)
		return;
	snprintf(text, sizeof(text), "%s, %.1f frames a second", PORT_WINDOW_TITLE,
		(handed - port_window_title.handed_at) / since);
	same = strcmp(text, port_window_title.text) == 0;
	given = same || port_window_backend_used()->title(text);
	pthread_mutex_lock(&port_window_title_lock);
	if (given)
	{
		memcpy(port_window_title.text, text, sizeof(text));
		port_window_title.updates++;
		port_window_title.same += same;
		port_window_title.frames = handed - port_window_title.handed_at;
		port_window_title.seconds = since;
	}
	else
		port_window_title.rate = 0;
	pthread_mutex_unlock(&port_window_title_lock);
	port_window_title.rate_at = now;
	port_window_title.handed_at = handed;
	port_window_count_part(source, PORT_WINDOW_EVENT_TITLE, port_window_clock() - now);
}

/* whether a frame shows anything. Every eighth row is looked at, which is enough: the game's
   smallest letters are higher than that */
static int port_window_frame_lit(const struct port_window_frame *frame)
{
	unsigned x, y;
	for (y = 0; y < frame->height; y += 8)
	{
		const unsigned char *pixel = frame->pixels + (size_t)y * frame->pitch;
		for (x = 0; x < frame->width; x++, pixel += 4)
			if (pixel[0] | pixel[1] | pixel[2])
				return 1;
	}
	return 0;
}

static void port_window_title_step(int source)
{
	if (port_window_title_closing())
		return;
	port_window_title_loading(source);
	port_window_title_give_rate(source);
}

void port_window_title_frame(const struct port_window_frame *frame, double shown_at)
{
	if (port_window_frame_lit(frame))
		port_window_title.dark_frames = 0;
	else if (!port_window_title.dark_frames++)
		port_window_title.dark_at = shown_at;
	port_window_title_step(PORT_WINDOW_AT_FRAME);
}

void port_window_title_answer(void)
{
	port_window_title_step(PORT_WINDOW_AT_ANSWER);
}

void port_window_title_status(struct port_window_status *status)
{
	pthread_mutex_lock(&port_window_title_lock);
	status->title_rate = port_window_title.rate;
	status->title_updates = port_window_title.updates;
	status->title_same = port_window_title.same;
	status->title_frames = port_window_title.frames;
	status->title_microseconds = port_window_whole(port_window_title.seconds, 1e6);
	snprintf(status->title, sizeof(status->title), "%.*s", (int)sizeof(status->title) - 1, port_window_title.text);
	pthread_mutex_unlock(&port_window_title_lock);
}
