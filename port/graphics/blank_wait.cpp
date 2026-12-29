/* Sleep while waiting for the display's vertical blank. The game's own
   loop keeps a processor busy. port_blank_wait counts the time asleep
   as frame pacing.

   This file uses the game's build flags. port/link/doubled_known.tsv selects
   this definition over main_time_wait_for_vblank in src/main/main_frame_timing.cpp. */

#include "vertical_blank_counts.h"
#include "main_frame_timing.h"

/* the start of the game's record, whose whole is in main_frame_timing.cpp */
struct s_frame_timing
{
	short frame_interval;
	short requested_interval;
	bool frame_due;
};

extern s_frame_timing g_frame_timing;
extern __int64 g_main_time_wait_begin_vblank_count;
extern __int64 g_main_time_wait_end_vblank_count;

/* graphics_device.c */
extern "C" void __cdecl port_blank_wait(__int64 const volatile *count, __int64 until);

#define VBLANK_COUNT (*(__int64 volatile *)&g_vertical_blank_counts.current)
#define LAST_FRAME_VBLANK_COUNT (*(__int64 *)&g_main_time_last_frame_target_vblank)

void main_time_wait_for_vblank(void)
{
	__int64 elapsed;

	/* Wait until one blank before the target so the buffers can swap
	   on the next blank. The target is LAST_FRAME_VBLANK_COUNT, the blank
	   at which the last frame is scheduled to end. It can still be ahead.
	   Both samples include that next blank. */
	g_main_time_wait_begin_vblank_count = VBLANK_COUNT + 1;
	port_blank_wait(&VBLANK_COUNT, LAST_FRAME_VBLANK_COUNT - 1);
	g_main_time_wait_end_vblank_count = VBLANK_COUNT + 1;

	/* A positive elapsed count means the next blank is already past the target. */
	elapsed = g_main_time_wait_end_vblank_count - LAST_FRAME_VBLANK_COUNT;
	g_frame_timing.frame_due = g_frame_timing.frame_interval > 0 && elapsed <= 0;
}
