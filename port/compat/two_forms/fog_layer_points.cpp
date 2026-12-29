// Checks the fog layer points that layered_fog_update chooses for a new view.
// Both coordinates of a point should use the second of two random draws.
// @part a differ: the points of a view's fog layers

#include "../../../src/rendering/view_projection_and_weather.cpp"
#include "numbers.h"

static s_random_globals port_random;
static s_tag_instance port_tags[2];
static s_layered_fog_definition port_definition;
static transform4x3f port_zero_transform;
s_random_globals *g_random_seeds = &port_random;
s_tag_instance *g_tag_instances = port_tags;
transform4x3f *g_real_math_identity_matrix4x3 = &port_zero_transform;

/* The view initializer reads the fallback angle. layered_fog_update
   reads the frame globals and calls the geometry stubs below. */
extern real const g_view_fallback_horizontal_fov = 1.0f;
s_frame_storage g_frame_storage;
s_render_frame_parameters g_frame_parameters;

void point2f_set(point2f *point, real x, real y)
{
	point->x = x;
	point->y = y;
}

void matrix4x3_invert(transform4x3f const *, transform4x3f *) {}
int __fastcall matrix4x3_concatenate(transform4x3f const *, transform4x3f const *, transform4x3f *) { return 0; }

/* Checks the initial fog layer points for a new view with different random seeds.
   Zero depth bounds make the update return before it computes the sheet positions. */
static void port_test(void)
{
	port_tags[1].bytes = (byte *)&port_definition;
	g_frame_storage.sheets_tag_index = 1;
	for (int i = 0; i < 1000; i++)
	{
		port_random.local_seed = port_seed = 277 + i;
		g_layered_fog_view_states[0].initialized = false;
		layered_fog_update();
		for (int j = 0; j < k_layered_fog_sheet_count; j++)
		{
			port_step();
			long both = port_bits(port_draw());
			port_put('a', true, both, port_bits(g_layered_fog_view_states[0].texture_offsets[j].x));
			port_put('a', true, both, port_bits(g_layered_fog_view_states[0].texture_offsets[j].y));
		}
	}
}
