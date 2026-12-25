// port/compat/console_results/unit_vector.cpp: a vector made unit length (src/render_light_setup.cpp).

#include "../../../src/render_light_setup.cpp"
#include "check.h"
#include "unit_vectors.h"

static void port_test(void)
{
	port_normal(vector3f_normalize_get_length, "a vector made unit length");
}
