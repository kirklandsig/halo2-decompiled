#ifndef HAVOK_TIMER_MARKS_H
#define HAVOK_TIMER_MARKS_H
// Havok (third-party physics library): marks added to a timing stream that
// shares the scratch buffer's cursor and limit (include/havok_timing_buffer.h).

extern char *g_havok_timing_buffer_cursor; // cursor
extern char *g_havok_timing_buffer_limit; // limit

// one mark: a label and the low half of the time stamp counter
struct s_havok_timer_mark
{
	char const *label;
	unsigned long time;
	long field_8;
};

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
__forceinline void havok_timer_try_append(char const *label)
{
 if (g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit)
  havok_timer_append_unchecked(label);
}
#endif
