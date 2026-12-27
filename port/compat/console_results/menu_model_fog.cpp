// Checks that a menu model's view supplies empty fog and turns off scaling to avoid a full-screen clear,
// whatever the stack held.
// @with port/compat/msvc_runtime.c

#include "../../../src/render_single_views.cpp"
#include "check.h"

long g_render_world_view_count;
dword g_render_default_near_clip, g_render_default_far_clip;
static s_saved_frame_view port_frame;
static int port_frames;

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
	port_frames++;
}

/* Fills part of the stack with value and returns the last word. The next call can find these words
   where it leaves local variables unset. Keep the frame under 4 KB to avoid the console's stack check. */
static __declspec(noinline) dword port_fill_stack(dword value)
{
	dword volatile words[0x3e0];
	for (int i = 0; i < NUMBEROF(words); i++)
		words[i] = value;
	return words[NUMBEROF(words) - 1];
}

static void port_test(void)
{
	static dword const stack_patterns[] = { 0, 0xffffffff, 0x3f3f3f3f, 0x42000995 };
	int const pattern_count = NUMBEROF(stack_patterns);
	static vector3f const forward = { 0.0f, 1.0f, 0.0f }, up = { 0.0f, 0.0f, 1.0f };
	static point3f const position = { 0.0f, 0.0f, 0.0f };

	for (int i = 0; i < pattern_count; i++)
	{
		int fog = 0;

		port_fill_stack(stack_patterns[i]);
		render_scene_in_rectangle(0, 0, 640, 240, &forward, 1.0f, &up, &position);
		for (int j = 0; j < (int)sizeof(port_frame.fog_state); j++)
			fog += port_frame.fog_state[j] != 0;
		printf("over %08x: fog of its own %d, bytes of it that are not 0: %d; the whole picture cleared %d\n", stack_patterns[i],
			port_frame.effects.sets_fog, fog, port_frame.scaled);
		port_check(port_frame.effects.sets_fog != 0 && !fog, "the view has fog of its own, and that is none");
		port_check(!port_frame.scaled, "and only its own part of a picture is cleared");
	}
	port_check(port_frames == pattern_count && g_render_view_stack_top == NONE, "each view was drawn once");
}
