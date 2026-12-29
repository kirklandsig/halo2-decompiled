// Check that weather particles use the port's inverse square root routine.
// The stand-in returns its input so a direct processor instruction would fail.

#include "../../../src/rendering/view_projection_and_weather.cpp"
#include "check.h"

extern real const g_view_fallback_horizontal_fov = 1.0f;

/* Returns the input float unchanged in xmm0. PORT_RSQRTSS_XMM0_FROM pushes the float,
   and this routine removes its four bytes from the stack. */
extern "C" __declspec(naked) void __cdecl port_rsqrtss_xmm0_from()
{
	__asm {
		movss xmm0, [esp + 4]
		ret 4
	}
}

static void port_test(void)
{
	port_check(particle_inverse_sqrt(4.0f) == 4.0f, "the weather uses the selected inverse root");
}
