/* port/graphics/graphics_visibility.h: the visibility tests (graphics_visibility.c).

   The game begins a test with two words it writes into the push buffer itself (visibility_slots_draw): the first
   clears the pixel count, the second turns counting on. Its draw follows, then D3DDevice_EndVisibilityTest(index), and
   two frames later D3DDevice_GetVisibilityTestResult(index) gives the pixels. While counting is on, every pixel that
   passes a draw's stencil, depth and alpha tests is counted, whether the draw may write it or not. */
#ifndef PORT_GRAPHICS_VISIBILITY_H
#define PORT_GRAPHICS_VISIBILITY_H

#include "graphics_core.h"

#define PORT_PUSH_REPORT_CLEAR 0x17c8   /* 1: the pixel count goes back to 0 */
#define PORT_PUSH_PIXEL_COUNT 0x17cc    /* not 0: draws count their pixels */
/* the game's indices lie below 1533: 511 slots (visibility_slot.h's s_visibility_storage) of three tests each */
#define PORT_VISIBILITY_TESTS 2048
/* the two methods, as graphics_push.c reads them */
void port_visibility_clear(DWORD value);
void port_visibility_enable(DWORD value);
/* the test the draws count for: a number of its own for each clear, its *serial*; 0 while counting is off */
unsigned long port_visibility_serial(void);
/* the software path drew a draw: the pixels that passed. answer: 1 where they are the test's answer, 0 where the backend
   drew the draw too and they are only held against its count (the check) */
void port_visibility_software(unsigned long pixels, int answer);
/* what became of a test's draw, for the log */
enum
{
	PORT_VISIBILITY_GIVEN,       /* it was given to graphics_target_draw.c */
	PORT_VISIBILITY_TRIANGLES,   /* so many of its triangles were left after the cull */
	PORT_VISIBILITY_DRAWN        /* one of the two paths drew it */
};
void port_visibility_draw(int what, unsigned long triangles);
/* a draw given a vertex at a time begins, also in a frame left out: whether it is the water's
   (water_draw_visibility_quad), whose count says if the game draws its water at all */
void port_visibility_drawing(void);
/* the backend made a query for the test with this serial, and later read its result */
void port_visibility_query_made(unsigned long serial);
void port_visibility_query_read(unsigned long serial, unsigned long pixels);
/* for the game's thread while the second one has the device (graphics_calls.c): 1 with the answer
   D3DDevice_GetVisibilityTestResult would give where every count is in and neither check nor log
   needs the read; else 0. The test must have ended before the calls now queued */
int port_visibility_counted(DWORD index, UINT *pixels, ULONGLONG *timestamp);

#endif
