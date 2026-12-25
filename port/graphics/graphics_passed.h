/* port/graphics/graphics_passed.h: what the game sets and the device passes over (graphics_passed.c).

   HALO2_PORT_PASSED_OVER: the device counts each render state and stage
   state set by what becomes of it, each draw made under a value it does
   not carry out, and each clear by its flags, and writes the list at the
   end of a run. port_passed_on is -1 until the setting is read, then 0 or
   1; the calls below do nothing while it is 0. */
#ifndef PORT_GRAPHICS_PASSED_H
#define PORT_GRAPHICS_PASSED_H

#include "graphics_core.h"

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
/* scissor rectangles, a back buffer scale and a constant mode other than
   the ones the game's source passes */
enum
{
	PORT_PASSED_SCISSORS,
	PORT_PASSED_SCALE,
	PORT_PASSED_CONSTANT_MODE
};
void port_passed_other(int what);

#endif
