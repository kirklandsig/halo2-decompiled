// Checks that a menu model's view supplies empty fog and turns off scaling so shaders can use the screen copy,
// whatever the stack held. The test records frame activations and the scaling flag. It draws no pixels.
// @with port/compat/msvc_runtime.c

#include "../../../src/rendering/render_single_views.cpp"
#include "check.h"

long g_render_world_view_count;
dword g_render_default_near_clip, g_render_default_far_clip;
static s_saved_frame_view port_frame;
static int port_frame_activations;

void location_find_for_position(s_location *, point3f const *) {}
void view_compute_projection_matrices(s_view_camera_fields const *, box2f const *, byte *) {}
bool render_camera_get_clip_bounds(s_render_camera_viewport const *, real *) { return true; }
void first_person_render_models_update(void) {}
void sky_model_build_nodes(void) {}
void lights_update_distance_fades(void) {}
void __stdcall render_view_passes(long, bool, bool, bool, long, long, real) {}
void view_stack_pop(void) { g_render_view_stack_top--; }
void __stdcall view_stack_activate_frame(s_saved_frame_view const *frame)
{
	port_frame = *frame;
	port_frame_activations++;
}

static void port_test(void)
{
	static dword const stack_patterns[] = { 0, 0xffffffff, 0x3f3f3f3f, 0x42000995 };
	int const pattern_count = NUMBEROF(stack_patterns);
	static vector3f const forward = { 0.0f, 1.0f, 0.0f }, up = { 0.0f, 0.0f, 1.0f };
	static point3f const position = { 0.0f, 0.0f, 0.0f };
	bool each_once = true;

	for (int i = 0; i < pattern_count; i++)
	{
		int nonzero_fog_bytes = 0;

		port_fill_stack<dword, 0x3e0>(stack_patterns[i]);
		render_scene_in_rectangle(0, 0, 640, 240, &forward, 1.0f, &up, &position);
		each_once = each_once && port_frame_activations == i + 1 && g_render_view_stack_top == NONE;
		for (int j = 0; j < (int)sizeof(port_frame.fog_state); j++)
			nonzero_fog_bytes += port_frame.fog_state[j] != 0;
		printf("over %08x: fog of its own %d, bytes of it that are not 0: %d; scaled, which clears the whole picture: %d\n", stack_patterns[i],
			port_frame.effects.sets_fog, nonzero_fog_bytes, port_frame.scaled);
		port_check(port_frame.effects.sets_fog != 0 && !nonzero_fog_bytes, "the view has fog of its own, and that is none");
		port_check(!port_frame.scaled, "and it is not scaled, which would clear the whole picture");
	}
	port_check(each_once, "each view's frame was made the current one once, and the view stack was empty again");
}
