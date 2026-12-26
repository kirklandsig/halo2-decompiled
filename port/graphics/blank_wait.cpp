/* port/graphics/blank_wait.cpp: the game's wait for the display, in the place of the
   game's own (main_time_wait_for_vblank, src/main_frame_timing.cpp; the link knows by
   port/link/doubled_known.tsv that this one goes first). Built as a game file is.

   The game's stands in a loop that calls nothing, so nobody could tell its time from
   the game's work: in most pictures it is the longest thing the game's thread does.
   This one does the same steps with the time counted as the picture's pace. */

#include "counters_storage.h"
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
extern "C" void __cdecl port_blank_wait_begin(void);
extern "C" void __cdecl port_blank_wait_end(void);

#define VBLANK_COUNT (*(__int64 volatile *)&g_counters_storage.current)
#define LAST_FRAME_VBLANK_COUNT (*(__int64 *)&g_main_time_last_frame_vblank_count)

void main_time_wait_for_vblank(void)
{
	__int64 elapsed;

	port_blank_wait_begin();
	g_main_time_wait_begin_vblank_count = VBLANK_COUNT + 1;
	while (VBLANK_COUNT < LAST_FRAME_VBLANK_COUNT - 1)
	{
	}
	g_main_time_wait_end_vblank_count = VBLANK_COUNT + 1;
	/* in step with the display: the wait ended no later than the blank it was for */
	elapsed = g_main_time_wait_end_vblank_count - LAST_FRAME_VBLANK_COUNT;
	g_frame_timing.frame_due = g_frame_timing.frame_interval > 0 && elapsed <= 0;
	port_blank_wait_end();
}
