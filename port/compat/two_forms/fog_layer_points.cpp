// port/compat/two_forms/fog_layer_points.cpp: the random points of a view's drifting fog layers,
// layered_fog_update_wind by layered_fog_update. A point's two coordinates share one draw.
// @part a differ: the points of a view's fog layers

#include "../../../src/view_projection_and_weather.cpp"
#include "numbers.h"

static s_random_globals port_random;
static s_tag_instance port_tags[2];
static byte port_definition[0x400];
static transform4x3f port_identity;
s_random_globals *g_random_seeds = &port_random;
s_tag_instance *g_tag_instances = port_tags;
transform4x3f *g_real_math_identity_matrix4x3 = &port_identity;

/* what the file's start-up line reads and the function below calls */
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

/* the first call for a view draws its four points; with no depth to fill (every bound 0) it ends soon after */
static void port_test(void)
{
	port_tags[1].bytes = port_definition;
	g_frame_storage.tag_index = 1;
	for (int i = 0; i < 1000; i++)
	{
		port_random.seed = port_seed = 277 + i;
		g_layered_fog_view_states[0].initialized = false;
		layered_fog_update();
		for (int j = 0; j < 4; j++)
		{
			port_step();
			long both = port_bits(port_draw());
			port_put('a', true, both, port_bits(g_layered_fog_view_states[0].points[j].x));
			port_put('a', true, both, port_bits(g_layered_fog_view_states[0].points[j].y));
		}
	}
}
