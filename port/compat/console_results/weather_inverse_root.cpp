// port/compat/console_results/weather_inverse_root.cpp: the weather's inverse root goes by the console's table, not
// by what the PC's processor answers (src/view_projection_and_weather.cpp).

#include "../../../src/view_projection_and_weather.cpp"
#include "check.h"

extern real const g_view_fallback_horizontal_fov = 1.0f;

/* the port's instruction, with an answer that no processor gives */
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
