/* Compare two snapshots of the window's event counters. Both the Linux
   and Windows tests use the counters in window.h. */
#include <math.h>

struct frame_answers
{
	unsigned long count, microseconds;
};

/* Return the number of answers and the microseconds spent on them between snapshots. */
static struct frame_answers answers_between(const struct port_window_status *before,
	const struct port_window_status *after)
{
	struct frame_answers frame;
	frame.count = after->answers - before->answers;
	frame.microseconds = after->answer_microseconds - before->answer_microseconds;
	return frame;
}

/* Fill parts with the seconds spent on each part of event handling at
   source between the two snapshots. Use the nanosecond counters because
   a single read may leave the whole microsecond counters unchanged.
   Subtract before converting to seconds so unsigned wraparound still
   gives the elapsed time. */
static void events_parts(const struct port_window_status *before, const struct port_window_status *after,
	int source, double *parts)
{
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		parts[i] = (after->event_part_nanoseconds[source][i] - before->event_part_nanoseconds[source][i]) * 1e-9;
}

/* Return true if the nanosecond and microsecond counters give elapsed
   times within one microsecond of each other for every source and part
   of event handling. Both counters come from the same sums. */
static int events_parts_agree(const struct port_window_status *before, const struct port_window_status *after)
{
	int source, i;
	for (source = 0; source < PORT_WINDOW_SOURCES; source++)
		for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		{
			double nanoseconds = after->event_part_nanoseconds[source][i] - before->event_part_nanoseconds[source][i];
			double microseconds = after->event_part_microseconds[source][i] - before->event_part_microseconds[source][i];
			if (fabs(nanoseconds / 1000.0 - microseconds) > 1.0)
				return 0;
		}
	return 1;
}

static double events_sum(const double *parts)
{
	double sum = 0;
	int i;
	for (i = 0; i < PORT_WINDOW_EVENT_PARTS; i++)
		sum += parts[i];
	return sum;
}

/* Count messages of one kind at this source between the two snapshots. */
static unsigned long count_messages_of_kind(const struct port_window_status *before,
	const struct port_window_status *after, int source, int kind)
{
	return after->messages[source][kind] - before->messages[source][kind];
}

/* Count all messages handled at this source between the two snapshots. */
static unsigned long count_events_from(const struct port_window_status *before,
	const struct port_window_status *after, int source)
{
	unsigned long total = 0;
	int kind;
	for (kind = 0; kind < PORT_WINDOW_MESSAGE_KINDS; kind++)
		total += count_messages_of_kind(before, after, source, kind);
	return total;
}
