/* port/graphics/graphics_frames.h: the frames that are drawn (graphics_frames.c).

   Every presented frame is drawn unless HALO2_PORT_DRAW_FRAMES asks for
   fewer (one in N, or one every so many seconds). In a frame left out the
   device passes over the draws and the clears before their vertices are
   read; the game runs as ever. */
#ifndef PORT_GRAPHICS_FRAMES_H
#define PORT_GRAPHICS_FRAMES_H

#include "graphics_core.h"

extern int port_frame_left_out;     /* the frame the game is in is not drawn */
extern int port_frames_fewer;       /* the setting asks for fewer frames than every one */
/* D3DDevice_Swap, once a frame is counted: whether the next is drawn */
void port_frames_next(void);
/* whether a read of a visibility test's result waits for the count
   (HALO2_PORT_VISIBILITY_WAIT: 1 it does, 0 it never does; not set, it
   does unless frames are left out). Without the wait a count not there
   yet is answered with the last one known for the same flare */
int port_frames_visibility_waits(void);
/* the notes' counts: what 0 a draw passed over, 1 a clear, 2 a draw or a
   clear made in a frame left out, as its target is kept from frame to
   frame (graphics_target.c's port_target_passed) */
void port_frames_passed(int what);

#endif
