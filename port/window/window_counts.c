/* port/window/window_counts.c counts the window's work and measures the time
   each part takes so a frame rate measurement can exclude the window's cost
   (docs/scripts_and_counts.md, "The window's own cost").

   Start with port_window_count_frame for the totals for each frame.
   port_window_counts_status supplies the totals since opening to
   port_window_read_status. With HALO2_PORT_WINDOW_COUNTS=N,
   port_window_counts_lines logs running totals and measurements since
   the previous report every N frames shown.

   The other window files and the backends report work, from any thread.
   The lock protects updates to the sums. */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "window_parts.h"

/* A stretch this long between two takings of the events is counted (seconds) unless
   the window has its own thread. A window unanswered for some seconds is what a
   desktop calls not responding. */
#define PORT_WINDOW_UNANSWERED 0.5

/* the sums; the times in seconds */
struct port_window_sums
{
	/* the frames whose last drawing attempt succeeded, those whose last attempt
	   failed (even if the first succeeded), those redrawn successfully,
	   the full screen's switches, and the times it was put over its display again */
	unsigned long frames, undrawn, redraws, switches, refits;
	/* the system's events, the game's reads of the window's port, and the answers
	   within long frames */
	unsigned long events, reads, answers;
	/* the time in the window's calls: the opening, the frames' showing and their events,
	   the calls before the reads, the answers */
	double open_time, show_time, events_time, read_time, answer_time;
	/* of the showing: its parts (PORT_WINDOW_PART_...), and the hand-overs while the renderer
	   accepts the refresh wait, even when Wayland focus loss suspends it */
	double show_part[PORT_WINDOW_PARTS], wait_time;
	/* the events by where they were taken: their parts, the takings and the messages by
	   kind; and the frames that skip the event pump after a gamepad read because the
	   queue appears empty or the window's own thread handles the messages */
	double event_part[PORT_WINDOW_SOURCES][PORT_WINDOW_EVENT_PARTS];
	unsigned long takings[PORT_WINDOW_SOURCES], messages[PORT_WINDOW_SOURCES][PORT_WINDOW_MESSAGE_KINDS];
	unsigned long left_to_read;
	/* the stretches of PORT_WINDOW_UNANSWERED or more without a taking */
	unsigned long unanswered;
	/* what the window's own thread took, by kind, and the time in it; and the system's
	   own loops: those begun, the time in those that are over, the frames shown
	   meanwhile */
	unsigned long thread_messages[PORT_WINDOW_MESSAGE_KINDS];
	double thread_time;
	unsigned long loops, loop_frames;
	double loop_time;
};

static pthread_mutex_t port_window_counts_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	unsigned long every; /* the setting: lines at every so many frames, 0 for none */
	/* the sums now, and as the last lines had them; when the window opened, and when
	   the last lines were written (at first when it opened) */
	struct port_window_sums now, last;
	double opened_at, last_at;
	/* the longest frame in the run, and the longest stretch between two takings of the
	   events in the run and since the last lines, and when they were last taken */
	double longest_frame, longest_stretch, longest_since;
	double taken_at;
	/* where the events are being taken (PORT_WINDOW_AT_...) */
	int source;
	/* the window has a thread of its own; a loop of the system's is under way, and since
	   when; and the loops' time by the last message of that thread */
	int own_thread, looping;
	double loop_began, loop_time_seen;
} port_window_counted, port_window_told; /* told: as the lines of the log print them */

void port_window_counts_ask(void)
{
	const char *value = port_window_setting("HALO2_PORT_WINDOW_COUNTS");
	port_window_counted.every = value ? strtoul(value, NULL, 10) : 0;
}

/* ---- what happened, as it is told ---- */

void port_window_count_opened(double seconds, double now)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.open_time = seconds;
	port_window_counted.opened_at = port_window_counted.last_at = now;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_switch(void)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.switches++;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_refit(void)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.refits++;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_frame(int shown, int again, double show, double events)
{
	struct port_window_sums *now = &port_window_counted.now;
	pthread_mutex_lock(&port_window_counts_lock);
	if (shown)
	{
		now->frames++;
		now->redraws += again != 0;
		now->loop_frames += port_window_counted.looping != 0;
	}
	else
		now->undrawn++;
	now->show_time += show;
	now->events_time += events;
	if (show + events > port_window_counted.longest_frame)
		port_window_counted.longest_frame = show + events;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_source(int source)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.source = source;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_taking(int source, double now)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.takings[source]++;
	/* (a window with a thread of its own is answered by that thread) */
	if (port_window_counted.taken_at > 0 && !port_window_counted.own_thread)
	{
		const double stretch = now - port_window_counted.taken_at;
		if (stretch > port_window_counted.longest_stretch)
			port_window_counted.longest_stretch = stretch;
		if (stretch > port_window_counted.longest_since)
			port_window_counted.longest_since = stretch;
		port_window_counted.now.unanswered += stretch >= PORT_WINDOW_UNANSWERED;
	}
	port_window_counted.taken_at = now;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_left_to_read(void)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.left_to_read++;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_part(int source, int part, double seconds)
{
	if (part < 0 || part >= PORT_WINDOW_EVENT_PARTS || !(seconds > 0))
		return;
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.event_part[source][part] += seconds;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_read(double seconds)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.reads++;
	port_window_counted.now.read_time += seconds;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_answer(double seconds)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.answers++;
	port_window_counted.now.answer_time += seconds;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_count_loop(int begins)
{
	const double now = port_window_clock();
	pthread_mutex_lock(&port_window_counts_lock);
	if (begins)
	{
		port_window_counted.now.loops++;
		port_window_counted.loop_began = now;
	}
	else if (port_window_counted.looping)
		port_window_counted.now.loop_time += now - port_window_counted.loop_began;
	port_window_counted.looping = begins;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_on_event(void)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.events++;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_on_waited(double seconds)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.wait_time += seconds;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_on_part(int part, double seconds)
{
	if (part < 0 || part >= PORT_WINDOW_PARTS || !(seconds > 0))
		return;
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.show_part[part] += seconds;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_on_event_part(int part, double seconds)
{
	/* (told by the thread that set the source) */
	port_window_count_part(port_window_counted.source, part, seconds);
}

static int port_window_message_kind(int kind)
{
	return kind < 0 || kind >= PORT_WINDOW_MESSAGE_KINDS ? PORT_WINDOW_MESSAGE_OTHER : kind;
}

void port_window_on_message(int kind)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.messages[port_window_counted.source][port_window_message_kind(kind)]++;
	pthread_mutex_unlock(&port_window_counts_lock);
}

void port_window_on_thread(void)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.own_thread = 1;
	pthread_mutex_unlock(&port_window_counts_lock);
}

/* Counts a message on the window's own thread and adds its handling time.
   Subtract the time in system loops because each loop runs inside the handler
   that starts it. The loop also dispatches messages of its own during that time. */
void port_window_on_thread_message(int kind, double seconds)
{
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_counted.now.thread_messages[port_window_message_kind(kind)]++;
	seconds -= port_window_counted.now.loop_time - port_window_counted.loop_time_seen;
	port_window_counted.loop_time_seen = port_window_counted.now.loop_time;
	if (seconds > 0)
		port_window_counted.now.thread_time += seconds;
	pthread_mutex_unlock(&port_window_counts_lock);
}

/* ---- what the window's other files ask ---- */

unsigned long port_window_frames_handed(void)
{
	unsigned long handed;
	pthread_mutex_lock(&port_window_counts_lock);
	handed = port_window_counted.now.frames + port_window_counted.now.undrawn;
	pthread_mutex_unlock(&port_window_counts_lock);
	return handed;
}

unsigned long port_window_reads(void)
{
	unsigned long reads;
	pthread_mutex_lock(&port_window_counts_lock);
	reads = port_window_counted.now.reads;
	pthread_mutex_unlock(&port_window_counts_lock);
	return reads;
}

/* ---- the lines of the log. port_window_counts_lines copies the counts under
   the lock. The port_window_line_* functions print the copy without it, as the
   log can wait for a disk and the window's own thread counts its messages. ---- */

/* how much a time grew since the last lines, for each of COUNT frames or reads, in parts of
   a second (1e3: milliseconds, 1e6: microseconds) */
static double port_window_each(double now, double last, unsigned long count, double units_per_second)
{
	return count ? (now - last) * units_per_second / count : 0.0;
}

/* The line of the frames and of the window's own time. PORT: the gamepad port that the keyboard and mouse stand for, from
   0, or -1 where they have none. */
static void port_window_line_frames(double since, int port)
{
	const struct port_window_sums *now = &port_window_told.now, *last = &port_window_told.last;
	const unsigned long frames = now->frames - last->frames, reads = now->reads - last->reads;
	double part[PORT_WINDOW_PARTS];
	char waiting[120] = "", read[60] = "no gamepad port to read";
	int i;
	for (i = 0; i < PORT_WINDOW_PARTS; i++)
		part[i] = port_window_each(now->show_part[i], last->show_part[i], frames, 1e3);
	if (port >= 0)
		snprintf(read, sizeof(read), "%lu reads of port %d", now->reads, port + 1);
	if (port_window_refresh_wanted())
		snprintf(waiting, sizeof(waiting), "; of the showing, hand-over while the renderer accepts the refresh wait "
			"%.3f ms a frame", port_window_each(now->wait_time, last->wait_time, frames, 1e3));
	fprintf(stderr, "port window: %lu frames shown (%.2f a second over the last %lu), %lu events, %s; "
		"the window's own time: "
		"showing %.3f ms a frame (the frame's copy %.3f, drawing %.3f, hand-over %.3f), events %.3f ms a frame, "
		"before reads %.1f us a read (%lu reads), longest frame %.3f ms; %.3f s in all%s\n",
		now->frames, since > 0 ? frames / since : 0.0, frames, now->events, read,
		port_window_each(now->show_time, last->show_time, frames, 1e3), part[PORT_WINDOW_PART_COPY],
		part[PORT_WINDOW_PART_DRAW], part[PORT_WINDOW_PART_HANDOVER],
		port_window_each(now->events_time, last->events_time, frames, 1e3),
		port_window_each(now->read_time, last->read_time, reads, 1e6), reads, port_window_told.longest_frame * 1e3,
		now->open_time + now->show_time + now->events_time + now->read_time, waiting);
}

/* the events by part, at the frames in milliseconds a frame and at the reads in microseconds
   a read (docs/scripts_and_counts.md, "Where the events' time goes"). The numbers of both
   stand at PORT_WINDOW_AT_FRAME (0) and PORT_WINDOW_AT_READ (1) */
static void port_window_line_events(void)
{
	const struct port_window_sums *now = &port_window_told.now, *last = &port_window_told.last;
	const unsigned long per[2] = {now->frames - last->frames, now->reads - last->reads};
	double part[2][PORT_WINDOW_EVENT_PARTS];
	unsigned long kind[2][PORT_WINDOW_MESSAGE_KINDS], takings[2];
	int at, i;
	for (at = PORT_WINDOW_AT_FRAME; at <= PORT_WINDOW_AT_READ; at++)
	{
		takings[at] = now->takings[at] - last->takings[at];
		for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
			part[at][i] = port_window_each(now->event_part[at][i], last->event_part[at][i], per[at],
				at == PORT_WINDOW_AT_READ ? 1e6 : 1e3);
		for (i = 0; i < PORT_WINDOW_MESSAGE_KINDS; i++)
			kind[at][i] = now->messages[at][i] - last->messages[at][i];
	}
	fprintf(stderr, "port window: the events by part since the last line: at the frames (%lu takings, %lu left to the "
		"next read) the queue asked "
		"%.3f, found empty %.3f, messages handled %.3f, the window kept %.3f, the gamepad state %.3f, the title "
		"%.3f ms a frame (messages %lu input, %lu window, %lu other); at the reads (%lu takings) the queue asked %.1f, "
		"found empty %.1f, messages handled %.1f, the window kept %.1f, the gamepad state %.1f us a read (messages "
		"%lu input, %lu window, %lu other)\n",
		takings[0], now->left_to_read - last->left_to_read, part[0][PORT_WINDOW_EVENT_ASK],
		part[0][PORT_WINDOW_EVENT_EMPTY], part[0][PORT_WINDOW_EVENT_HANDLE], part[0][PORT_WINDOW_EVENT_KEEP],
		part[0][PORT_WINDOW_EVENT_STATE], part[0][PORT_WINDOW_EVENT_TITLE], kind[0][PORT_WINDOW_MESSAGE_INPUT],
		kind[0][PORT_WINDOW_MESSAGE_WINDOW], kind[0][PORT_WINDOW_MESSAGE_OTHER],
		takings[1], part[1][PORT_WINDOW_EVENT_ASK], part[1][PORT_WINDOW_EVENT_EMPTY],
		part[1][PORT_WINDOW_EVENT_HANDLE], part[1][PORT_WINDOW_EVENT_KEEP], part[1][PORT_WINDOW_EVENT_STATE],
		kind[1][PORT_WINDOW_MESSAGE_INPUT], kind[1][PORT_WINDOW_MESSAGE_WINDOW], kind[1][PORT_WINDOW_MESSAGE_OTHER]);
}

static void port_window_line_unanswered(void)
{
	const struct port_window_sums *now = &port_window_told.now, *last = &port_window_told.last;
	fprintf(stderr, "port window: unanswered: the longest stretch between two takings of the events %.3f s since the "
		"last line (%.3f s in the run); stretches of half a second or more %lu since the last line (%lu in the run); "
		"%lu answers within frames so far (%.3f s in them)\n", port_window_told.longest_since,
		port_window_told.longest_stretch, now->unanswered - last->unanswered, now->unanswered, now->answers,
		now->answer_time);
}

/* the window's own thread and the system's own loops, once there is anything to tell */
static void port_window_line_thread(double at)
{
	const struct port_window_sums *now = &port_window_told.now, *last = &port_window_told.last;
	const int looping = port_window_told.looping;
	unsigned long messages = 0;
	int i;
	if (!port_window_told.own_thread && !now->loops)
		return;
	for (i = 0; i < PORT_WINDOW_MESSAGE_KINDS; i++)
		messages += now->thread_messages[i] - last->thread_messages[i];
	fprintf(stderr, "port window: %s: %lu messages since the last line, %.3f ms in them; held by its title bar, a "
		"border or its menu %lu times so far, %.3f s, %lu frames shown meanwhile%s\n",
		port_window_told.own_thread ? "the window's own thread" : "no thread of the window's own", messages,
		(now->thread_time - last->thread_time) * 1e3, now->loops,
		now->loop_time + (looping ? at - port_window_told.loop_began : 0.0), now->loop_frames,
		looping ? " (held now)" : "");
}

static void port_window_line_picture(const struct port_window_picture *picture, int fullscreen)
{
	const struct port_window_sums *now = &port_window_told.now;
	fprintf(stderr, "port window: the picture %u x %u at %u, %u in the window's %u x %u%s; full-screen switches %lu, "
		"frames shown again %lu, full screen fitted to its display again %lu, frames not drawn %lu\n",
		picture->width, picture->height, picture->x, picture->y, picture->area_width, picture->area_height,
		fullscreen ? " (full screen)" : "", now->switches, now->redraws, now->refits, now->undrawn);
}

/* the frame itself: its pixels that are not black (LIT) and the checksum of its colors
   (port_window_frame_sum), which help identify the screen */
static void port_window_line_frame(const struct port_window_frame *frame, unsigned long lit, unsigned long sum, double at)
{
	fprintf(stderr, "port window: frame %lu, %.2f s after the window opened: %u x %u, %lu of %lu pixels not black, "
		"checksum %08lx\n", port_window_told.now.frames, at - port_window_told.opened_at, frame->width,
		frame->height, lit, (unsigned long)frame->width * frame->height, sum);
}

/* Returns a 32-bit FNV-1a checksum of the frame and puts the number of nonblack
   pixels in *LIT. Read each row in order, taking blue, green and red from each
   pixel. Skip the fourth byte because the window does not show it.
   Start at 2166136261. For each byte, apply XOR to the sum and the byte,
   then multiply the result by 16777619 and keep the low 32 bits.
   The checksum helps compare frames in the log. It omits the dimensions,
   and different pictures can have the same checksum. */
static unsigned long port_window_frame_sum(const struct port_window_frame *frame, unsigned long *lit)
{
	unsigned long sum = 2166136261ul;
	unsigned x, y;
	*lit = 0;
	for (y = 0; y < frame->height; y++)
	{
		const unsigned char *pixel = frame->pixels + (size_t)y * frame->pitch;
		for (x = 0; x < frame->width; x++, pixel += 4)
		{
			unsigned rgb = port_window_rgb(frame, pixel);
			*lit += rgb != 0;
			for (unsigned channel = 0; channel < 3; channel++, rgb >>= 8)
				sum = ((sum ^ (rgb & 255)) * 16777619ul) & 0xfffffffful;
		}
	}
	return sum;
}

void port_window_counts_lines(const struct port_window_frame *frame, const struct port_window_picture *picture,
	int fullscreen)
{
	unsigned long lit, sum;
	double now;
	int port;
	/* (the frames are counted on this thread alone) */
	if (!port_window_counted.every || port_window_counted.now.frames % port_window_counted.every != 0)
		return;
	port = port_window_player_port();
	sum = port_window_frame_sum(frame, &lit);
	now = port_window_clock();
	pthread_mutex_lock(&port_window_counts_lock);
	port_window_told = port_window_counted;
	port_window_counted.last = port_window_counted.now;
	port_window_counted.last_at = now;
	port_window_counted.longest_since = 0;
	pthread_mutex_unlock(&port_window_counts_lock);
	port_window_line_frames(now - port_window_told.last_at, port);
	port_window_line_events();
	port_window_line_unanswered();
	port_window_line_thread(now);
	port_window_line_picture(picture, fullscreen);
	port_window_line_frame(frame, lit, sum, now);
}

/* ---- the status ---- */

unsigned long port_window_seconds_to_units(double seconds, double units_per_second)
{
	return (unsigned long)(unsigned long long)(seconds * units_per_second);
}

static unsigned long port_window_microseconds(double seconds)
{
	return port_window_seconds_to_units(seconds, 1e6);
}

void port_window_counts_status(struct port_window_status *status)
{
	const struct port_window_sums *now = &port_window_counted.now;
	int source, part;
	pthread_mutex_lock(&port_window_counts_lock);
	status->frames = now->frames;
	status->undrawn = now->undrawn;
	status->redraws = now->redraws;
	status->switches = now->switches;
	status->refits = now->refits;
	status->events = now->events;
	status->reads = now->reads;
	status->answers = now->answers;
	status->open_microseconds = port_window_microseconds(now->open_time);
	status->show_microseconds = port_window_microseconds(now->show_time);
	status->events_microseconds = port_window_microseconds(now->events_time);
	status->read_microseconds = port_window_microseconds(now->read_time);
	status->answer_microseconds = port_window_microseconds(now->answer_time);
	status->worst_frame_microseconds = port_window_microseconds(port_window_counted.longest_frame);
	status->copy_microseconds = port_window_microseconds(now->show_part[PORT_WINDOW_PART_COPY]);
	status->draw_microseconds = port_window_microseconds(now->show_part[PORT_WINDOW_PART_DRAW]);
	status->handover_microseconds = port_window_microseconds(now->show_part[PORT_WINDOW_PART_HANDOVER]);
	status->wait_microseconds = port_window_microseconds(now->wait_time);
	for (source = 0; source < PORT_WINDOW_SOURCES; source++)
		for (part = 0; part < PORT_WINDOW_EVENT_PARTS; part++)
		{
			status->event_part_microseconds[source][part] = port_window_microseconds(now->event_part[source][part]);
			status->event_part_nanoseconds[source][part] = port_window_seconds_to_units(now->event_part[source][part], 1e9);
		}
	memcpy(status->messages, now->messages, sizeof(status->messages));
	memcpy(status->takings, now->takings, sizeof(status->takings));
	status->left_to_read = now->left_to_read;
	status->unanswered_half_seconds = now->unanswered;
	status->unanswered_longest_microseconds = port_window_microseconds(port_window_counted.longest_stretch);
	status->own_thread = port_window_counted.own_thread;
	memcpy(status->thread_messages, now->thread_messages, sizeof(status->thread_messages));
	status->thread_microseconds = port_window_microseconds(now->thread_time);
	status->looping = port_window_counted.looping;
	status->loops = now->loops;
	status->loop_frames = now->loop_frames;
	status->loop_microseconds = port_window_microseconds(now->loop_time);
	pthread_mutex_unlock(&port_window_counts_lock);
}
