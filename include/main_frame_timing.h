/* The main loop measures frame time in vertical blanks and converts it to seconds. */

#ifndef MAIN_FRAME_TIMING_H
#define MAIN_FRAME_TIMING_H

#include "base_definitions.h"

/* The frame clock and the display callback start before the first frame. */
void __fastcall main_frame_timing_reset(void);

/* The wait ends one blank before the target so the buffers can swap on the next blank. Both samples
   include that next blank. A late frame leaves frame_due clear. */
void __fastcall main_time_wait_for_vblank(void);

/* Movie playback can override synchronization once a game is running with a display interval set. */
bool __fastcall main_time_is_synced_to_vblank(void);

/* The next interval starts at the later of the last target and the first blank after the wait. */
real __fastcall main_time_advance_frame(void);

/* The rate of the display in hertz. The game takes the default while it is 0 or less. */
enum { k_default_video_refresh_rate = 60 };
extern short g_video_refresh_rate;

#endif
