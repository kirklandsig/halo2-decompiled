// Check which version of a wall the game draws for one to four players sharing a screen.
// The wall gets full detail above a fraction of the window height. In split screen the console
// counts the wall as smaller, so it looks flatter and paler at a distance. With HALO2_PORT_SPLIT_SCREEN_DETAIL
// on, render_set_split_screen_detail uses the single-player scale. With it off, the console's scale applies.
// Check that the game reads the setting once and keeps the console's settings for shadows,
// glow, object size and object detail.
// @with src/render_queue.cpp src/render_pass_states.cpp
//
// The material is made up; its two limits are the most frequent ones of a canyon in the campaign.

#include "../../../src/render_lights_shadows_sky.cpp"
#include "geometry_materials.h"
#include "shader_pass_records.h"
#include "check.h"

/* the file's start-up reads these */
extern real const g_placement_default_leaf_radius = 1.0f, g_placement_default_search_radius = 1.0f;

s_tag_instance *g_tag_instances;
s_render_view_storage g_render_view_storage;
s_cutscene_globals *g_cutscene_globals;
bool material_choose_detail_pass(long level, long tag, real screen_size, long *out);

static long setting, times_asked;
extern "C" long __cdecl port_split_screen_full_detail(void)
{
	times_asked++;
	return setting;
}

/* the console's scale of a wall's size, and the height of a window, for one to four players */
static struct { real scale; short height; } const g_windows[] = {
	{ 0.85f, 480 }, { 0.3f, 240 }, { 0.3f, 240 }, { 0.25f, 240 } };

enum { k_wall = 0, k_template = 1, k_wall_forms = 3 };
static s_shader_stage_group g_forms[k_wall_forms];

/* Link the wall to its template and the three detail passes selected by screen size. */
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

/* Return true if the game selects the expected wall detail for all 256 sizes.
   Each step adds four pixels before scaling. The game uses g_render_detail_scale.
   We use scale and the player's window height to calculate the expected detail. */
static bool forms_follow_scale(long players, real scale)
{
	bool right = true;
	for (long weight = 0; weight < 256; weight++)
	{
		long form;
		material_choose_detail_pass(0, k_wall, weight * g_render_detail_scale * 4.0f, &form);
		right &= form == expected_form(weight * scale * 4.0f, g_windows[players - 1].height);
	}
	return right;
}

static void test_setting(bool on)
{
	bool forms = true, others = true, full_detail_flag_correct = true;
	setting = on;
	times_asked = 0;
	g_split_screen_full_detail = NONE;
	for (long picture = 0; picture < 3; picture++)
		for (long players = 1; players <= NUMBEROF(g_windows); players++)
		{
			g_render_view_storage.camera.bottom = g_windows[players - 1].height;
			material_detail_update_scales();
			render_set_split_screen_detail(players);
			full_detail_flag_correct &= split_screen_has_full_detail() == (on && players > 1);
			forms &= forms_follow_scale(players, on ? g_windows[0].scale : g_windows[players - 1].scale);
			others &= g_render_shadows_enabled == (players == 1) && g_render_glow_pass_enabled == (players == 1) &&
				g_render_object_screen_size_scale == (players == 1 ? 1.0f : players == 4 ? 0.7f : 0.8f) &&
				g_render_object_detail_level_limit == (players == 1 ? 4 : players == 4 ? 2 : 3);
		}
	port_check(forms, on ? "on: with two to four players each wall gets the form that one player's scale gives"
		: "off: with one to four players each wall gets the console's form");
	port_check(others, "shadows, glow and objects are the console's");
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
