/* port/graphics/graphics_passed.h: what the game sets and the device passes over (graphics_passed.c).

   HALO2_PORT_PASSED_OVER enables a report of state settings, draws that
   unsupported settings could affect, and clears grouped by the low byte
   of their flags.
   The device writes the report at exit. It also writes file reports
   periodically unless HALO2_PORT_PASSED_OVER_EVERY parses as 0. */
#ifndef PORT_GRAPHICS_PASSED_H
#define PORT_GRAPHICS_PASSED_H

#include "graphics_core.h"

/* Call port_passed_asked before recording an event. The first call reads
   the setting and changes port_passed_on from -1 to 0 (off) or 1 (on).
   The recording functions below do nothing while port_passed_on is 0. */
extern int port_passed_on;
int port_passed_read(void);
static inline int port_passed_asked(void)
{
	return port_passed_on < 0 ? port_passed_read() : port_passed_on;
}
void port_passed_render_state(DWORD state, DWORD value);
void port_passed_stage_state(DWORD stage, DWORD state, DWORD value);
void port_passed_draw(D3DPRIMITIVETYPE primitive);
void port_passed_clear(DWORD flags);

/* port_passed_other counts one call of the kind the caller supplies.
   Check the arguments before calling it. Use PORT_PASSED_SCISSORS for
   a nonzero scissor count, PORT_PASSED_SCALE if either back buffer scale
   differs from 1, and PORT_PASSED_CONSTANT_MODE for a shader constant
   mode other than 0x11. */
enum
{
	PORT_PASSED_SCISSORS,
	PORT_PASSED_SCALE,
	PORT_PASSED_CONSTANT_MODE
};
void port_passed_other(int what);

#endif
