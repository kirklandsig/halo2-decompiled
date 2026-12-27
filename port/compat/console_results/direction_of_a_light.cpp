// Checks how the renderer turns a light's two angles into a direction by comparing each component with the console.
// @only -O2: without optimization each sine and cosine is rounded before the product.

#include "../../../src/render_lights_shadows_sky.cpp"
#include "check.h"
#include "directions.h"

/* The renderer's octree initializer reads both radii at startup. */
extern real const g_placement_default_leaf_radius = 1.0f, g_placement_default_search_radius = 1.0f;

static void port_direct(vector3f *out, real const *given)
{
	direction_from_angle_pair((s_angle_pair const *)given, out);
}

static void port_test(void) { port_check_directions(port_direct); }
