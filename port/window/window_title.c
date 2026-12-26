/* port/window/window_title.c: what the window's title says beside the game's name:
   that the game loads where its picture says nothing (docs/picture.md, "While the game
   loads"), the game's frame rate once a second, where that is asked for
   (HALO2_PORT_WINDOW_TITLE_RATE=1; docs/picture.md, "The frame rate in the title"), and at
   the player's close that the level is saved or the other players' game left.

   It is given after a frame's events, and after those of an answer within a long frame,
   on the thread that presents; what a status tells of it is under the lock. */

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "window_parts.h"

/* the game loads once no frame has come for this long (seconds), or once what came in
   that time was black and slower than this (frames a second) */
#define PORT_WINDOW_LOADS 2.0
#define PORT_WINDOW_SLOW 10.0
/* a level this many updates old is played, and does not load */
#define PORT_WINDOW_YOUNG 150

static pthread_mutex_t port_window_title_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	/* the rate is asked for; when the title was last given one (at first when the window
	   opened), and the frames handed to the window by then */
	int rate;
	double rate_at;
	unsigned long handed_at;
	/* the rates given so far, those whose text the title already read, and the last one's
	   frames and seconds */
	unsigned long updates, same, frames;
	double seconds;
	/* the title says that the game loads; it could not be set to say so; when the last
	   frame came; the black frames in a row, and when the first of them came */
	int loads, fails;
	double frame_at;
	unsigned dark_frames;
	double dark_at;
	/* the close's words are given */
	int closing;
	/* the title as last set */
	char text[128];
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

/* the player closed the window: the title says what the game still does before it ends,
   once, and nothing else any more. Also while the game stands in a call of the driver,
   where the picture says nothing. 1 with a close on its way */
static int port_window_title_closing(void)
{
	const char *words = port_window_closing_words();
	char text[sizeof(port_window_title.text)];
	if (words && !port_window_title.closing)
	{
		port_window_title.closing = 1;
		snprintf(text, sizeof(text), "%s: %s", PORT_WINDOW_TITLE, words);
		port_window_backend_used()->title(text);
	}
	return words != NULL;
}

/* The title says that the game loads from PORT_WINDOW_LOADS on, until a frame that is not
   black comes within half a second of the frame before it. A black picture at the game's
   own pace is the game's, and the loads it has a picture of its own for are left to that
   picture. The menus' map and a level run their time from their first frames on, which a
   slow PC still makes ready then: only a time of PORT_WINDOW_YOUNG updates or more is a
   game that is played, however slowly the PC draws it */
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
	else if (since <= 0.5)
		loads = 0;
	if (source == PORT_WINDOW_AT_FRAME)
		port_window_title.frame_at = now;
	if (loads == port_window_title.loads || port_window_title.fails)
		return;
	words = loads ? PORT_WINDOW_TITLE ": loading, please wait" : PORT_WINDOW_TITLE;
	if (!port_window_backend_used()->title(words))
	{
		port_window_title.fails = 1;
		return;
	}
	pthread_mutex_lock(&port_window_title_lock);
	port_window_title.loads = loads;
	snprintf(port_window_title.text, sizeof(port_window_title.text), "%s", words);
	pthread_mutex_unlock(&port_window_title_lock);
	port_window_title.rate_at = now;
	port_window_title.handed_at = port_window_frames_handed();
}

/* The rate: the frames handed to the window since the title was last given one, drawn or
   not (a hidden window still counts the game's frames), over that time, once it is a
   second. A rate whose text the title already reads is given without asking the system:
   the title is right as it is, and a title call is the slowest part of the events under
   Wine's own desktop, which draws the window's caption again, tens of milliseconds on a
   busy machine (docs/scripts_and_counts.md, "Where the events' time goes"). A way of making a window that
   cannot set the title ends the rate; its note says why */
static void port_window_title_give_rate(int source)
{
	/* (a frame is counted once all of it is done) */
	const unsigned long handed = port_window_frames_handed() + (source == PORT_WINDOW_AT_FRAME);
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

/* whether a frame has anything in it: every pixel of every eighth row, which no picture of
   the game's slips through (its smallest letters are higher) */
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
