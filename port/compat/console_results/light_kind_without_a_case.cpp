// Checks that unhandled light projection modes give the same shadow constants as mode 2, whatever the stack holds.
// A light can have mode zero between levels. The test fills the stack with a large value
// so that a distance left unset by the switch can change the shadow constants.

#include "../../../src/light_shadow_constants.cpp"
#include "check.h"

s_shader_input_state g_shader_input_state;
s_render_view_storage g_render_view_storage;
s_render_queues g_render_queues;
s_texture_stage_storage g_texture_stage_storage;
real g_shadow_map_vertex_constants[36];
static int port_unreached;

void texture_stages_apply(void) {}
void render_target_set_size(long, dword, dword) {}
long real_ceiled_to_long(real value) { return (long)value; }
extern "C" void __cdecl port_assume_reached(const char *, int, const char *) { port_unreached++; }

/* Fills 512 words on the stack with value and returns the last word.
   A later call can read these values if it leaves a local variable unset. */
static __declspec(noinline) real port_fill_stack(real value)
{
	real volatile words[512];
	for (int i = 0; i < 512; i++)
		words[i] = value;
	return words[511];
}

static void port_test(void)
{
	/* a light that looks along (0.25, 0.5, -0.75), 8 far, with an offset of 3 */
	static real source[0x20], shape[0x20], definition[0x40];
	static short const kinds[] = { 1, 2, 0, 3, -1, 256 };
	real of_kind_2[36];

	((s_light_frame_view *)source)->forward.i = 0.25f;
	((s_light_frame_view *)source)->forward.j = 0.5f;
	((s_light_frame_view *)source)->forward.k = -0.75f;
	((s_light_shape_view *)shape)->cone_width = 2.0f;
	((s_light_shape_view *)shape)->aspect = 1.0f;
	((s_light_shape_view *)shape)->cone_angle = 1.0f;
	((s_light_shape_view *)shape)->origin_offset = 3.0f;
	((s_light_shape_view *)shape)->cone_render.far_distance = 8.0f;
	((s_light_projection_definition *)definition)->shadow_size_bias = 1.0f;
	g_shader_input_state.shadow_resolution_scale = 1.0f;
	for (int i = 0; i < (int)(sizeof(kinds) / sizeof(kinds[0])); i++)
	{
		int differ = 0;

		((s_light_projection_definition *)definition)->projection_mode = kinds[i];
		memset(g_shadow_map_vertex_constants, 0, sizeof(g_shadow_map_vertex_constants));
		port_fill_stack(1.0e10f);
		light_shadow_set_constants((s_light_frame_view const *)source, (s_light_shape_view const *)shape, (s_light_projection_definition const *)definition);
		if (kinds[i] == 2)
			memcpy(of_kind_2, g_shadow_map_vertex_constants, sizeof(of_kind_2));
		for (int j = 0; j < 36 && i > 1; j++)
			differ += g_shadow_map_vertex_constants[j] != of_kind_2[j];
		printf("kind %d: the depth row is %g %g %g %g; %d of the 36 numbers are not kind 2's\n", kinds[i], g_shadow_map_vertex_constants[0],
			g_shadow_map_vertex_constants[1], g_shadow_map_vertex_constants[2], g_shadow_map_vertex_constants[3], differ);
		port_check(g_shadow_map_vertex_constants[0] == 0.25f / 8.0f && g_shadow_map_vertex_constants[1] == 0.5f / 8.0f && g_shadow_map_vertex_constants[2] == -0.75f / 8.0f &&
			g_shadow_map_vertex_constants[3] == (kinds[i] == 1 ? -3.0f / 8.0f : 0.0f) && !differ,
			kinds[i] == 1 ? "kind 1 has the offset" : "any other has none");
	}
	port_check(!port_unreached, "no place is reached that the source says is not");
}
