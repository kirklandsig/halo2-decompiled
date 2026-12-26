// Check that weather particles use the port's inverse square root routine.
// The stand-in returns its input so a direct processor instruction would fail.

#include "../../../src/view_projection_and_weather.cpp"
#include "check.h"

extern real const g_view_fallback_horizontal_fov = 1.0f;

/* The caller expects the result in xmm0 and the argument off the stack. */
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
