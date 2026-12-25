/* port/graphics/graphics_visibility.h: the visibility tests (graphics_visibility.c).

   The game begins a test with push words of its own (visibility_slots_draw,
   render_filters_and_visibility.cpp: method 0x17c8 with two words, 1 and 1): the first
   clears the pixel count, the second (0x17cc) turns counting on. Its draw
   follows, then D3DDevice_EndVisibilityTest(index), and a frame or two
   later D3DDevice_GetVisibilityTestResult(index) gives the pixels that
   passed. Every draw while counting is on adds the pixels that pass its
   tests (stencil, depth, alpha; written or not, as the colour write mask
   says): the software path's at once, the backend's through a host
   occlusion query read when the host device has finished it. */
#ifndef PORT_GRAPHICS_VISIBILITY_H
#define PORT_GRAPHICS_VISIBILITY_H

#include "graphics_core.h"

#define PORT_PUSH_REPORT_CLEAR 0x17c8   /* 1: the pixel count goes back to 0 */
#define PORT_PUSH_PIXEL_COUNT 0x17cc    /* not 0: draws count their pixels */
/* the push words' two methods (graphics_draw.c's reader) */
void port_visibility_clear(DWORD value);
void port_visibility_enable(DWORD value);
/* the test the draws count for now: a number that is one more at each
   clear, 0 while counting is off */
unsigned long port_visibility_serial(void);
/* the software path drew a draw while counting was on: the pixels that
   passed; answer 1 when they are the test's (the draw was the software
   path's alone), 0 when the backend drew it too and they are the check's
   twin of the backend's count */
void port_visibility_software(unsigned long pixels, int answer);
/* the target layer's draws while a test counts, for the log: what 0 a
   draw given to it, 1 its triangles past the cull (triangles), 2 a draw
   either path drew */
void port_visibility_draw(int what, unsigned long triangles);
/* a draw given a vertex at a time begins, in a frame left out
   too: whether it is the one whose count says if the game draws its water
   (water_draw_visibility_quad's, which marks the stencil) */
void port_visibility_drawing(void);
/* the backend made a query for the test with this serial, and later read
   its result */
void port_visibility_query_made(unsigned long serial);
void port_visibility_query_read(unsigned long serial, unsigned long pixels);

#endif
