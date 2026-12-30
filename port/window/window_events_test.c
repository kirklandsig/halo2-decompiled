/* Check answer counts and the one-microsecond tolerance in window_test_events.h without opening a window.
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

int main(void)
{
	check_frame_answers();
	assert(agree(0, 0));
	assert(agree(1000, 2));
	assert(agree(3000, 2));
	assert(!agree(999, 2));
	assert(!agree(3001, 2));
	return 0;
}
