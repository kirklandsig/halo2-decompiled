/* The main loop measures frame time in vertical blanks, the pauses between two refreshes of the display,
   and converts it to seconds. */

#ifndef MAIN_FRAME_TIMING_H
#define MAIN_FRAME_TIMING_H

#include "base_definitions.h"

enum { k_default_video_refresh_rate = 60 };

/* The display sets this to 50 or 60 Hz. The frame clock uses the default for a nonpositive rate. */
extern short g_video_refresh_rate;

/* Reset the clock and swap history and register the display callback before the first frame. */
void __fastcall main_frame_timing_reset(void);

/* Waits until one blank before the frame end scheduled by main_time_advance_frame
   so the buffers can swap on the next blank.
   A frame already at or past its target skips the wait and leaves frame_due clear. That field of
   g_frame_timing in main_frame_timing.cpp marks an on-time frame only when frame_interval is positive. */
void __fastcall main_time_wait_for_vblank(void);

/* Returns true if frames should follow the display's vertical blanks.
   A running game and a display interval are required. Movie playback can then override the setting. */
bool __fastcall main_time_is_synced_to_vblank(void);

/* Schedules the end of the next frame and returns the elapsed seconds between targets, clamped to 0 through 10.
   Scheduling starts at the later of the last target and the first blank after the wait.
   The elapsed time still starts at the last target.
   When synchronized, the clock adds the display interval in blanks, with a minimum of two during
   gameplay or when the main menu or Press Start screen has focus. If the display has passed the
   new target, the clock uses the display count instead. */
real __fastcall main_time_advance_frame(void);

#endif
