/* Havok records timing marks in the shared timing buffer. Each mark pairs a label with the low 32 bits of
   the processor's time stamp counter. */

#ifndef HAVOK_TIMER_MARKS_H
#define HAVOK_TIMER_MARKS_H

/* The recorder uses the first letter of the label to find the next mark. */
struct s_havok_timer_mark
{
	char const *label;
	unsigned long time;
	long field_8; // Left untouched when appending a timer mark.
};

extern char *g_havok_timing_buffer_cursor;
extern char *g_havok_timing_buffer_limit;

/* The caller has already checked for room. Only the address of the label is stored. */
__forceinline void havok_timer_append_unchecked(char const *label)
{
	s_havok_timer_mark *mark = (s_havok_timer_mark *)g_havok_timing_buffer_cursor;
	mark->label = label;
	unsigned long time;
	__asm
	{
		rdtsc
		mov time, eax
	}
	mark->time = time;
	g_havok_timing_buffer_cursor = (char *)(mark + 1);
}

/* The limit leaves 16 bytes at the end, so a cursor below it has room for a whole mark. */
__forceinline void havok_timer_try_append(char const *label)
{
	if (g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit)
		havok_timer_append_unchecked(label);
}
#endif
