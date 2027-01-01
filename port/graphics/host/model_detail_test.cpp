/* Print the game's drawing rules for the view count in argv[1] and draw
   one scene with those rules. model_detail_test.py supplies the game's
   detail switch in model_detail_rules.h for both builds, with and without
   the port's changes. With the camera fixed, the wheel has 4, 8 or 16 sides.
   Its shadow, when enabled, has as many. The foreground wheel always has 16. */
#include "test_drawing.h"
#include "base_definitions.h"
#include "port_differences.h"
#define PORT_SPLIT_SCREEN_DETAIL
#define PORT_C_LABEL(name)
#include "split_screen_detail.h"
extern "C" int port_model_detail_views(int view_count);
#include "model_detail_rules.h"

static void wheel(int x, int y, int sides, DWORD color)
{
	static const int rim[16][2] = {
		{80, 0}, {74, 31}, {57, 57}, {31, 74}, {0, 80}, {-31, 74}, {-57, 57}, {-74, 31},
		{-80, 0}, {-74, -31}, {-57, -57}, {-31, -74}, {0, -80}, {31, -74}, {57, -57}, {74, -31}
	};
	D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	set_colored_window_vertex(x, y, 0.5f, 1, color);
	for (int i = 0; i <= 16; i += 16 / sides)
		set_colored_window_vertex(x + rim[i % 16][0], y + rim[i % 16][1], 0.5f, 1, color);
	D3DDevice_End();
}

int main(int argc, char **argv)
{
	if (argc != 2)
		return 1;
	render_set_split_screen_detail(atoi(argv[1]));
	long limit = g_render_object_detail_level_limit;
	if (limit < 2 || limit > 4)
		return 1;
	/* Print every output of the switch, with exact values for the three scales. */
	printf("%ld %a %a %a %d %d %d %d %d %d\n", limit, g_render_detail_scale, g_render_object_screen_size_scale,
		g_render_split_screen_share, g_render_split_screen_active, g_render_shadows_enabled,
		g_render_pass_before_lights_enabled, g_render_pass_after_lights_enabled, g_render_glow_pass_enabled,
		g_render_placements_enabled);

	D3DPRESENT_PARAMETERS parameters = present_parameters(640, 480);
	D3DDevice *device = NULL;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, &device);
	if (!device)
		return 1;
	set_viewport(0, 0, 640, 480);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, 0xffeeeeee, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	load_own_program(NULL, 0);
	set_window_constants(640, 480, DEPTH_STEPS);
	if (g_render_shadows_enabled)
		wheel(200, 240, 1 << limit, 0xff505050);
	wheel(180, 200, 1 << limit, 0xff208060);
	wheel(460, 360, 16, 0xff405090);
	D3DDevice_Swap(0);
	return test_end();
}
