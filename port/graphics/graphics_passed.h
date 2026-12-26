/* port/graphics/graphics_passed.h: what the game sets and the device passes over (graphics_passed.c).

   With HALO2_PORT_PASSED_OVER the device counts each state set by what becomes of it, each draw made under a
   value it does not carry out, and each clear by its flags, and writes the list at the end of a run. */
#ifndef PORT_GRAPHICS_PASSED_H
#define PORT_GRAPHICS_PASSED_H

#include "graphics_core.h"

/* -1 until the setting is read, then 0 or 1; a caller asks first (port_passed_asked), as the calls below do
   nothing before the setting is read */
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
/* a call with an argument other than the ones the game's source passes: scissor
   rectangles, a back buffer scale, a constant mode */
enum
{
	PORT_PASSED_SCISSORS,
	PORT_PASSED_SCALE,
	PORT_PASSED_CONSTANT_MODE
};
void port_passed_other(int what);

#endif
