/* port/graphics/graphics_visibility.h: the visibility tests (graphics_visibility.c).

   The game begins a test with two words it writes into the push buffer itself (visibility_slots_draw): the first
   clears the pixel count, the second turns counting on. Its draw follows, then D3DDevice_EndVisibilityTest(index), and
   normally two frames later D3DDevice_GetVisibilityTestResult(index) gives the pixels. While counting is on,
   every pixel that passes a draw's stencil, depth and alpha tests is counted, whether the draw may write it or not. */
#ifndef PORT_GRAPHICS_VISIBILITY_H
#define PORT_GRAPHICS_VISIBILITY_H

#include "graphics_core.h"

#define PORT_PUSH_REPORT_CLEAR 0x17c8   /* 1: the pixel count goes back to 0 */
#define PORT_PUSH_PIXEL_COUNT 0x17cc    /* not 0: draws count their pixels */
/* the game's indices lie below 1533: 511 slots (visibility_slot.h's s_visibility_storage) of three tests each */
#define PORT_VISIBILITY_TESTS 2048
/* port_visibility_clear starts a new count with a new serial for the value 1.
   It logs and ignores any other value. port_visibility_enable turns counting
   on for a nonzero value and off for 0.
   The game writes one push header followed by two values. graphics_push.c
   passes the first value to port_visibility_clear and the second to
   port_visibility_enable. */
void port_visibility_clear(DWORD value);
void port_visibility_enable(DWORD value);
/* the test the draws count for: a number of its own for each clear, its *serial*; 0 while counting is off */
unsigned long port_visibility_serial(void);
/* Records the software path's pixel count for the current test.
   Pass answer = 1 when this count contributes to the result.
   Pass answer = 0 when the software count checks the backend's result.
   A nonzero software count also supplies the result if a wait leaves
   queries outstanding. Pass 0 as well for a draw the backend skips
   because every triangle lies outside the rectangle.
   If the draw stays in the software queue, pass zero pixels. The count
   is pending until the queue supplies it. */
void port_visibility_software(unsigned long pixels, int answer);
/* port_visibility_log_draw counts what became of a test's draw, for the log. what is one of these.
   triangles is read with PORT_VISIBILITY_TRIANGLES alone */
enum
{
	PORT_VISIBILITY_GIVEN,       /* it was given to graphics_target_draw.c */
	PORT_VISIBILITY_TRIANGLES,   /* so many of its triangles were left after the cull */
	PORT_VISIBILITY_DRAWN        /* one of the two paths drew it */
};
void port_visibility_log_draw(int what, unsigned long triangles);
/* Marks the current test as the water's when water_draw_visibility_quad begins submitting vertices.
   Call this at the start of a draw given one vertex at a time, even in a skipped
   frame. The count determines whether the game draws the water at all. */
void port_visibility_mark_water(void);
/* the backend made a query for the test with this serial, and later read its result */
void port_visibility_query_made(unsigned long serial);
void port_visibility_query_read(unsigned long serial, unsigned long pixels);
/* Returns 1 with the result D3DDevice_GetVisibilityTestResult would give
   for a drawn test with a serial if all counts are in and neither the check
   nor the log needs the read. Otherwise returns 0. The game thread uses this
   while the second thread has the device (graphics_calls.c). Check that index is
   below PORT_VISIBILITY_TESTS and that the test ends before the calls
   now in the queue. */
int port_visibility_counted(DWORD index, UINT *pixels, ULONGLONG *timestamp);

#endif
