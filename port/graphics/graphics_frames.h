/* port/graphics/graphics_frames.h: the frames that are drawn (graphics_frames.c).

   HALO2_PORT_DRAW_FRAMES can select one frame in N or set an interval
   in seconds. Skipped frames still run the game, update vertex constants
   and draw to selected targets that later frames may read. */
#ifndef PORT_GRAPHICS_FRAMES_H
#define PORT_GRAPHICS_FRAMES_H

#include "graphics_core.h"

extern int port_frame_left_out;     /* the current frame is skipped */
extern int port_frames_fewer;       /* frame skipping is enabled, even on a drawn frame */
/* Sets port_frame_left_out for the next frame. D3DDevice_Swap calls
   this after it counts the frame it just presented. */
void port_frames_next(void);
/* Whether to wait for a pending visibility count. HALO2_PORT_VISIBILITY_WAIT
   selects 1 to wait or 0 to use the slot's last known count if still pending.
   By default, wait only when frame skipping is disabled. */
int port_frames_visibility_waits(void);
/* Count an operation in a skipped frame. port_target_passed passes
   0 for a skipped draw, 1 for a skipped clear and 2 for either operation
   performed because a later frame may read its target. */
void port_frames_passed(int what);

#endif
