// Check that the sheet of water reaches both sides of every player's window, for one to four players in both 4:3 and
// widescreen. In 4:3 also check that the sheet is as wide as the console's: always for one player, and in a split window
// where the console's sheet already reaches both sides. This tests water_update_transform in src/rendering/render_queue.cpp.
// The console widens the sheet to fit the window without the margins a television hides. A PC shows those
// margins, so the console's width can leave gaps at the edges of a wide, short window.
// @with src/rendering/render_queue.cpp src/rendering/shader_pass_parameters.cpp
//
// The windows and their cameras are made as render_view_initialize makes them. The sheets are made up: they reach from
// less far than any level's to farther than any window needs.

#include "../../../src/rendering/view_projection_and_weather.cpp"
#include "water_plane.h"
#include "check.h"

s_frame_storage g_frame_storage;
s_render_view_storage g_render_view_storage;
s_loaded_scenario *g_scenario;
s_cutscene_globals *g_cutscene_globals;
s_current_game *g_current_game;
s_range g_render_clip_distances = { 0.015625f, 1024.0f };
extern real const g_view_fallback_horizontal_fov = 1.22173047f;
static vector3f up = { 0.0f, 0.0f, 1.0f };
vector3f *g_real_math_up3d = &up;
real vector3f_normalize_get_length(vector3f *) { return 1.0f; }     // (the axes here have that length already)

extern point3f g_water_mesh_corners[4];
void water_update_transform(s_water_plane_view const *state);

/* Sets up the camera and projection for one player's window above the water.
   Converts the horizontal field of view of a 4:3 picture to a vertical field of view. */
static void look_through(long window, long windows, double degrees)
{
	long layout = windows == 1 ? _split_screen_none :
		render_is_widescreen() ? _split_screen_columns : _split_screen_rows;
	s_view_grid_point grid, span, place;
	split_screen_choose_grid(windows, layout, &grid);
	split_screen_place_view(window, &grid, &span, windows, layout, &place);
	s_camera_placement player = {};
	player.position.z = 1.0f;
	player.forward.i = player.up.k = 1.0f;
	player.vertical_field_of_view = (real)(2.0 * atan2(tan(degrees * 3.14159265 / 360.0) *
		k_standard_aspect_height_over_width, 1.0));
	s_render_camera_viewport camera = {};
	view_camera_from_placement((s_view_camera_fields *)&camera, &player, &span, &grid);
	split_screen_get_view_bounds(&place, &grid, &span,
		(short_rectangle2d *)&camera.top, &camera.safe_area);
	box2f clip;
	s_projection_scalars terms;
	render_camera_get_clip_bounds(&camera, (real *)&clip);
	render_camera_get_projection_terms((s_view_camera_fields *)&camera, &clip, &terms);
	memcpy(&g_frame_storage.camera, &camera, sizeof(g_frame_storage.camera));
	memcpy(&g_frame_storage.view_left_edge, &terms.left, 4 * sizeof(real));
	g_render_view_storage.camera.forward = player.forward;
}

/* Returns the sheet's sideways reach after the game adjusts its width. own_reach is the starting reach.
   Both measure the half-width at the far edge divided by the distance from the camera to that edge's midpoint.
   The camera sits one unit above the water. Corner 2 of the mesh is one end of the far edge. */
static real sheet_reach(real own_reach)
{
	s_water_plane_view sheet = {};
	sheet.mesh_angle = 1.0f;
	sheet.width_scale = own_reach / tanf(sheet.mesh_angle * 0.5f);
	sheet.far_distance = 100.0f;
	water_update_transform(&sheet);
	point3f const &corner = g_water_mesh_corners[2];
	return corner.y / sqrtf(corner.x * corner.x + 1.0f);
}

/* Checks that the water reaches both sides of every player's window at each field of view.
   In 4:3, also checks that the width matches the console's for one player and for any split
   window where the console's sheet already reaches both sides. */
static void test_windows(bool wide, long windows, char const *what)
{
	static double const cameras[] = { 70.0, 35.0, 7.0 };       // on foot and through two scopes
	bool reaches = true, keeps_console_width = true;

	printf("%s\n", what);
	g_video_widescreen_enabled = wide;
	for (long window = 0; window < windows; window++)
		for (double degrees : cameras)
		{
			look_through(window, windows, degrees);
			real const left = g_frame_storage.view_left_edge, right = g_frame_storage.view_right_edge;
			real const edge = MAX(0.0f - left, right);
			for (real own_reach = 0.7f; own_reach < 1.5f; own_reach += 0.01f)
			{
				real reach = sheet_reach(own_reach);
				/* a view without edges leaves the port's part nothing to add */
				g_frame_storage.view_left_edge = g_frame_storage.view_right_edge = 0.0f;
				real on_the_console = sheet_reach(own_reach);
				g_frame_storage.view_left_edge = left;
				g_frame_storage.view_right_edge = right;
				reaches &= reach >= edge;
				if (windows == 1 || on_the_console >= edge)
					keeps_console_width &= reach == on_the_console;
			}
		}
	port_check(reaches, "the water reaches both edges of each window");
	if (!wide)      /* (in the wide picture the port widens some of those too) */
		port_check(keeps_console_width, "where it did on the console, the sheet is as wide as there");
}

static void port_test(void)
{
	long const horizontal_margin = 48, vertical_margin = 36;
	render_set_screen_bounds(1.0f, horizontal_margin, vertical_margin);
	test_windows(false, 1, "one player, 4:3");
	test_windows(false, 2, "two players, 4:3");
	test_windows(false, 3, "three players, 4:3");
	test_windows(false, 4, "four players, 4:3");
	test_windows(true, 1, "one player, wide");
	test_windows(true, 2, "two players, wide");
	test_windows(true, 3, "three players, wide");
	test_windows(true, 4, "four players, wide");
}
