// port/compat/console_results/direction_of_a_light.cpp: a light's direction from two angles
// (src/render_lights_shadows_sky.cpp).

#include "../../../src/render_lights_shadows_sky.cpp"
#include "check.h"
#include "directions.h"

/* the file's start-up reads these */
extern real const g_placement_default_leaf_radius = 1.0f, g_placement_default_search_radius = 1.0f;
static void port_direct(vector3f *out, real const *given) { direction_from_angle_pair((s_angle_pair const *)given, out); }

static void port_test(void) { port_check_directions(port_direct); }
