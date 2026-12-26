/* The main loop measures frame time in vertical blanks and converts it to seconds. */

#ifndef MAIN_FRAME_TIMING_H
#define MAIN_FRAME_TIMING_H

#include "base_definitions.h"

enum { k_default_video_refresh_rate = 60 };

/* The display sets this to 50 or 60 Hz. The frame clock uses the default for a nonpositive rate. */
extern short g_video_refresh_rate;

/* Reset the clock and swap history and register the display callback before the first frame. */
void __fastcall main_frame_timing_reset(void);

/* Wait until one blank before the target so the buffers can swap on the next blank.
   A frame already at or past its target skips the wait and leaves frame_due clear. */
void __fastcall main_time_wait_for_vblank(void);

/* Return false without a running game or a display interval. Otherwise sync unless movie playback
   overrides the setting. */
bool __fastcall main_time_is_synced_to_vblank(void);

/* Start from the later of the last target and the first blank after the wait. Add the display
   interval only when synchronized. If the display has passed the new target, use its count.
   Return the elapsed seconds between targets, clamped to 0 through 10. */
real __fastcall main_time_advance_frame(void);

#endif
