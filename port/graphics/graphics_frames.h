/* port/graphics/graphics_frames.h declares how the device selects
   frames to draw (graphics_frames.c).

   HALO2_PORT_DRAW_FRAMES sets an interval in frames or seconds.
   An even number of frames rounds up to the next odd number.
   Drawn frames must be an odd number of presents apart because each
   present exchanges the buffers' memory. This keeps the last drawn
   picture in the buffer the game expects.

   Skipped frames still run the game, update vertex constants and
   draw to selected targets that later frames may read. */
#ifndef PORT_GRAPHICS_FRAMES_H
#define PORT_GRAPHICS_FRAMES_H

#include "graphics_core.h"

extern int port_frame_left_out;     /* the current frame is skipped */
extern int port_frames_fewer;       /* frame skipping is enabled, even on a drawn frame */
/* Sets port_frame_left_out for the next frame. port_swap_finish calls
   this after the device counts the frame it just presented. */
void port_frames_next(void);
/* Return 1 if a visibility read should wait for a pending count.
   HALO2_PORT_VISIBILITY_WAIT selects 1 to wait or 0 to use the slot's
   last known count if the result is still pending. If that count is
   zero or unknown, the read returns one pixel for water and zero for
   lens flares. By default, wait only when frame skipping is disabled. */
int port_frames_visibility_waits(void);
/* Return the present number requested by HALO2_PORT_FRAME_NUMBER,
   or zero if no frame is selected. The device must draw the selected
   frame even when the drawing interval would skip it. */
unsigned long port_frame_requested_number(void);

enum port_frame_operation
{
	PORT_FRAME_SKIPPED_DRAW,
	PORT_FRAME_SKIPPED_CLEAR,
	PORT_FRAME_KEPT_OPERATION     /* a later frame may read the target */
};

/* Count one draw or clear in a skipped frame, including those we keep. */
void port_frames_count_operation(enum port_frame_operation operation);

#endif
