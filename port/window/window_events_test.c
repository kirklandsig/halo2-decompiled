/* Check the counts and times that window_test_events.h takes from two snapshots, without opening a window.
   clang -std=c99 -O1 port/window/window_events_test.c -lm -o build/window_events_test && build/window_events_test */
#include <assert.h>
#include <limits.h>

#include "window.h"
#include "window_test_events.h"

/* Return true if the elapsed times agree within one microsecond
   when the last part of the last source wraps its nanosecond counter. */
static int agree(unsigned long nanoseconds, unsigned long microseconds)
{
	enum { SOURCE = PORT_WINDOW_SOURCES - 1, PART = PORT_WINDOW_EVENT_PARTS - 1 };
	struct port_window_status before = {0}, after = {0};
	before.event_part_nanoseconds[SOURCE][PART] = ULONG_MAX;
	after.event_part_nanoseconds[SOURCE][PART] = ULONG_MAX + nanoseconds;
	after.event_part_microseconds[SOURCE][PART] = microseconds;
	return events_parts_agree(&before, &after);
}

/* Check that the count and time exclude earlier answers, even when
   the current answers take zero time on the simulated Windows clock. */
static void check_frame_answers(void)
{
	const struct port_window_status before = {.answers = 2, .answer_microseconds = 100};
	struct port_window_status after = {.answers = 43, .answer_microseconds = 123};
	struct frame_answers frame = answers_between(&before, &after);
	assert(frame.count == 41 && frame.microseconds == 23);
	after.answer_microseconds = before.answer_microseconds;
	frame = answers_between(&before, &after);
	assert(frame.count == 41 && frame.microseconds == 0);
}

/* Check that the parts are given in seconds, even when a counter wraps between the snapshots. */
static void check_parts(void)
{
	struct port_window_status before = {0}, after = {0};
	double parts[PORT_WINDOW_EVENT_PARTS];
	before.event_part_nanoseconds[PORT_WINDOW_AT_READ][0] = ULONG_MAX;
	after.event_part_nanoseconds[PORT_WINDOW_AT_READ][0] = ULONG_MAX + 2000000000ul;
	events_parts(&before, &after, PORT_WINDOW_AT_READ, parts);
	assert(fabs(parts[0] - 2) < 1e-6 && parts[1] == 0);
	parts[1] = 0.5;
	assert(fabs(events_sum(parts) - 2.5) < 1e-6);
}

/* Check that the messages of all kinds are counted, of one source and since the first snapshot only. */
static void check_messages(void)
{
	struct port_window_status before = {0}, after = {0};
	before.messages[PORT_WINDOW_AT_READ][0] = 5;
	after.messages[PORT_WINDOW_AT_READ][0] = 7;
	after.messages[PORT_WINDOW_AT_READ][PORT_WINDOW_MESSAGE_KINDS - 1] = 3;
	after.messages[PORT_WINDOW_AT_FRAME][0] = 100;
	assert(count_events_from(&before, &after, PORT_WINDOW_AT_READ) == 5);
}

int main(void)
{
	check_frame_answers();
	check_parts();
	check_messages();
	assert(agree(0, 0));
	assert(agree(1000, 2));
	assert(agree(3000, 2));
	assert(!agree(999, 2));
	assert(!agree(3001, 2));
	return 0;
}
