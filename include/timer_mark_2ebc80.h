#ifndef TIMER_MARK_2EBC80_H
#define TIMER_MARK_2EBC80_H
// Havok (third-party physics library): marks added to a timing stream that
// shares the scratch buffer's cursor and limit (include/scratch_2d88a0.h).

extern char *g_480154; // cursor
extern char *g_480158; // limit

// one mark: a label and the low half of the time stamp counter
struct s_havok_timer_mark
{
	char const *label;
	unsigned long time;
	long field_8;
};

__forceinline void timer_append_2ebc80(char const *label)
{
 s_havok_timer_mark *mark = (s_havok_timer_mark *)g_480154;
 mark->label = label;
 unsigned long time;
 __asm
 {
  rdtsc
  mov time, eax
 }
 mark->time = time;
 g_480154 = (char *)(mark + 1);
}
__forceinline void timer_add_2ebc80(char const *label)
{
 if (g_480154 < g_480158)
  timer_append_2ebc80(label);
}
#endif
