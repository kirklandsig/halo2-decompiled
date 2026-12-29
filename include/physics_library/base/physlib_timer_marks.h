/* The physics library records timing marks in the shared timing buffer. Each timer mark described here pairs a label
   with the low 32 bits of the processor's time stamp counter.

   The first letter of a label says what the mark does. T starts a timer and E ends it. L starts a list of timed
   parts with its first part, S starts the next part and l ends the list. A t follows, then the name of what is timed
   ("TtBoxBox", "LtSimulate"). The marks that end something have no name ("Et", "lt"). */

#ifndef PHYSLIB_TIMER_MARKS_H
#define PHYSLIB_TIMER_MARKS_H

#define k_physlib_timer_end_tag 'E'
#define k_physlib_list_part_tag 'S'
#define k_physlib_timer_start_tag 'T'
#define k_physlib_list_end_tag 'l'
#define k_physlib_list_start_tag 'L'

/* c_physlib_timing_recorder in physlib_timing_label_store.h expects a 12-byte mark for E, S, T, L or l.
   For L it reads two consecutive strings even when the label is a single string literal.
   The second string starts just past the label's terminating null. */
struct s_physlib_timer_mark
{
	char const *label;
	unsigned long time;
	long untouched_word; // The recorder copies this word along with the label and time.
};

extern char *g_physlib_timing_buffer_cursor;
extern char *g_physlib_timing_buffer_limit;

/* Appends the label address and the low 32 bits of the time stamp counter.
   The caller must check for room first. The label must remain readable until the recorder
   saves the marks because the buffer holds only its address. */
__forceinline void physlib_timer_append_unchecked(char const *label)
{
	s_physlib_timer_mark *mark = (s_physlib_timer_mark *)g_physlib_timing_buffer_cursor;
	mark->label = label;
	unsigned long time;
	__asm
	{
		rdtsc
		mov time, eax
	}
	mark->time = time;
	g_physlib_timing_buffer_cursor = (char *)(mark + 1);
}

/* Appends a timer mark if there is room. The limit leaves 16 bytes at the end, so a cursor
   below it has room for a whole mark. */
__forceinline void physlib_timer_try_append(char const *label)
{
	if (g_physlib_timing_buffer_cursor < g_physlib_timing_buffer_limit)
		physlib_timer_append_unchecked(label);
}
#endif
