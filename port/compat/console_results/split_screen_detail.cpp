// Check which version of a wall the game draws for one to four players sharing a screen.
// The wall gets full detail above a fraction of the window height. In split screen the console
// counts the wall as smaller, so it looks flatter and paler at a distance. With HALO2_PORT_SPLIT_SCREEN_DETAIL
// on, render_set_split_screen_detail uses the single-player scale. With it off, the console's scale applies.
// Check that render_lights_shadows_sky.cpp reads the setting once and keeps the console's settings for shadows,
// glow, object size and object detail.
// @with src/rendering/render_queue.cpp src/rendering/render_pass_states.cpp
//
// The material is made up; its two limits are the most frequent ones of a canyon in the campaign.

#include "../../../src/rendering/render_lights_shadows_sky.cpp"
#include "geometry_materials.h"
#include "shader_pass_records.h"
#include "check.h"

/* the file's start-up reads these */
extern real const g_placement_default_leaf_radius = 1.0f, g_placement_default_search_radius = 1.0f;

s_tag_instance *g_tag_instances;
s_render_view_storage g_render_view_storage;
s_cutscene_globals *g_cutscene_globals;
bool material_choose_detail_pass(long level, long tag, real screen_size, long *out);

/* Keep the original model detail while testing the separate material setting. */
extern "C" int __cdecl port_model_detail_views(int view_count) { return view_count; }

static long setting, times_asked;
extern "C" long __cdecl port_split_screen_full_detail(void)
{
	times_asked++;
	return setting;
}

/* The console's settings for one to four players, in order. */
static struct s_port_window
{
	real wall_scale;
	short height;
	real object_scale;
	long object_detail_limit;
} const g_windows[] =
{
	{ 0.85f, 480, 1.0f, 4 },
	{ 0.3f,  240, 0.8f, 3 },
	{ 0.3f,  240, 0.8f, 3 },
	{ 0.25f, 240, 0.7f, 2 }
};

enum { k_wall = 0, k_template = 1, k_wall_forms = 3 };
enum { k_detail_by_window_height = 0, k_wall_size_step = 4 };
static s_shader_stage_group g_forms[k_wall_forms];

/* Link the wall to its template and its three forms. A form is one version of the wall, a group of drawing passes
   that the game selects by screen size. Form 0 has the most detail and serves the largest sizes. */
static void make_wall()
{
	static s_material_shader wall;
	static s_material_shader_data data;
	static s_material_shader_template shader;
	static s_shader_pass_tables tables;
	static s_tag_instance tags[2];

	g_forms[0].detail_threshold = 0.533f;
	g_forms[1].detail_threshold = 0.313f;
	tables.group_count = k_wall_forms;
	tables.groups = g_forms;
	wall.data = &data;
	data.template_index = k_template;
	shader.tables = &tables;
	tags[k_wall].bytes = (byte *)&wall;
	tags[k_template].bytes = (byte *)&shader;
	g_tag_instances = tags;
}

static long expected_form(real size, real height)
{
	long form = 0;
	while (form < k_wall_forms - 1 && 1.0f / height * size < g_forms[form].detail_threshold)
		form++;
	return form;
}

/* Return true if the game selects the expected form for all 256 sizes. A weight is the wall's size on the screen
   before scaling, in steps of four pixels, which the game keeps in one byte. The game uses g_render_detail_scale.
   We use scale and the player's window height to calculate the expected detail. */
static bool forms_follow_scale(real height, real scale)
{
	bool right = true;
	for (long weight = 0; weight < 256; weight++)
	{
		long form;
		material_choose_detail_pass(k_detail_by_window_height, k_wall,
			weight * g_render_detail_scale * k_wall_size_step, &form);
		right &= form == expected_form(weight * scale * k_wall_size_step, height);
	}
	return right;
}

static void test_setting(bool on)
{
	bool forms = true, full_detail_flag_correct = true;
	bool shadows_glow_and_objects_unchanged = true;
	setting = on;
	times_asked = 0;
	g_split_screen_full_detail = NONE;
	for (long picture = 0; picture < 3; picture++)
		for (long players = 1; players <= NUMBEROF(g_windows); players++)
		{
			s_port_window const &window = g_windows[players - 1];
			g_render_view_storage.camera.bottom = window.height;
			material_detail_update_scales();
			render_set_split_screen_detail(players);
			full_detail_flag_correct &= split_screen_has_full_detail() == (on && players > 1);
			forms &= forms_follow_scale(window.height, on ? g_windows[0].wall_scale : window.wall_scale);
			shadows_glow_and_objects_unchanged &= g_render_shadows_enabled == (players == 1) &&
				g_render_glow_pass_enabled == (players == 1) &&
				g_render_object_screen_size_scale == window.object_scale &&
				g_render_object_detail_level_limit == window.object_detail_limit;
		}
	port_check(forms, on ? "on: with two to four players each wall gets the form that one player's scale gives"
		: "off: with one to four players each wall gets the console's form");
	port_check(shadows_glow_and_objects_unchanged, "shadows, glow and objects are the console's");
	port_check(full_detail_flag_correct, on ? "a split screen has one player's detail, one player's picture is no split screen"
		: "no split screen has one player's detail");
	port_check(times_asked == 1, "the setting is read once, not in each picture");
}

static void port_test(void)
{
	make_wall();
	test_setting(false);
	test_setting(true);
}
