// Checks that unhandled light projection modes give the same shadow constants as mode 2, whatever the stack holds.
// The mode says where a light's depth is measured from: 1 is the near plane and 2 is the light itself.
// The output and of_kind_2 call the mode a kind. It is not the light's e_light_kind.
// A light can have mode zero between levels. The test fills the stack with a large value
// so that a distance left unset by the switch can change the shadow constants.

#include "../../../src/rendering/light_shadow_constants.cpp"
#include "check.h"

s_shader_input_state g_shader_input_state;
s_render_view_storage g_render_view_storage;
s_render_queues g_render_queues;
s_texture_stage_storage g_texture_stage_storage;
real g_shadow_map_vertex_constants[k_shadow_row_count * k_shadow_row_width];
static int port_assume_hits;

void texture_stages_apply(void) {}
void render_target_set_size(long, dword, dword) {}
long real_ceiled_to_long(real value) { return (long)value; }
extern "C" void __cdecl port_assume_reached(const char *, int, const char *) { port_assume_hits++; }

/* Check the depth row and compare unhandled modes with the constants for mode 2.
   Call this function with mode 2 before any unhandled mode. That call saves the reference constants. */
static void port_check_mode(short mode)
{
	static s_light_frame_view source;
	static s_light_shape_view shape;
	static s_light_projection_definition definition;
	static real of_kind_2[NUMBEROF(g_shadow_map_vertex_constants)];
	int unhandled_differences = 0;

	source.forward = { 0.25f, 0.5f, -0.75f };
	shape.cone_width = 2.0f;
	shape.aspect = 1.0f;
	shape.cone_angle = 1.0f;
	shape.origin_offset = 3.0f;
	shape.cone_render.far_distance = 8.0f;
	definition.shadow_size_bias = 1.0f;
	definition.projection_mode = mode;
	g_shader_input_state.shadow_resolution_scale = 1.0f;

	memset(g_shadow_map_vertex_constants, 0, sizeof(g_shadow_map_vertex_constants));
	port_fill_stack<real, 512>(1.0e10f);
	light_shadow_set_constants(&source, &shape, &definition);
	bool const has_offset = mode == _light_depth_from_near_plane;
	/* Only unhandled modes contribute to the difference count. Mode 1 has its own offset
	   and mode 2 supplies the reference values. */
	if (mode == _light_depth_from_light)
		memcpy(of_kind_2, g_shadow_map_vertex_constants, sizeof(of_kind_2));
	else if (!has_offset)
		for (int j = 0; j < NUMBEROF(of_kind_2); j++)
			unhandled_differences += g_shadow_map_vertex_constants[j] != of_kind_2[j];

	real const *depth = &g_shadow_map_vertex_constants[k_shadow_row_depth];
	printf("kind %d: the depth row is %g %g %g %g\n", mode, depth[0], depth[1], depth[2], depth[3]);
	if (unhandled_differences)
		printf("kind %d: %d of the %d numbers are not kind 2's\n", mode, unhandled_differences, (int)NUMBEROF(of_kind_2));
	port_check(depth[0] == 0.25f / 8.0f && depth[1] == 0.5f / 8.0f && depth[2] == -0.75f / 8.0f &&
		depth[3] == (has_offset ? -3.0f / 8.0f : 0.0f) && !unhandled_differences,
		has_offset ? "kind 1 has the offset" : "any other has none");
}

static void port_test(void)
{
	static short const unhandled[] = { 0, 3, -1, 256 };

	port_check_mode(_light_depth_from_near_plane);
	port_check_mode(_light_depth_from_light);
	for (int i = 0; i < NUMBEROF(unhandled); i++)
		port_check_mode(unhandled[i]);
	port_check(!port_assume_hits, "no place is reached that the source says is not");
}
