// Check how two split-screen windows light the same vehicle or machine at different detail levels.
// The console lights the object once per picture at the first window's level. Parts missing from
// that level find no light and can look flat. HALO2_PORT_SPLIT_SCREEN_DETAIL asks light_transfer_light_object
// to light the object again for that window. With the setting off, the console's result must stand.
// @with src/rendering/spherical_harmonics.cpp src/base/math/matrix4x3.cpp src/base/math/matrix_products.cpp
//
// The model is made up: two levels of detail with one part each, and light numbers of their own for each level.

#include "../../../src/rendering/fullscreen_passes.cpp"
#include "check.h"

s_structure_bsp_tag *g_loaded_level_section;
s_lightmap_tag_view *g_level_baked_lighting;    // (none: the light comes from straight above)

byte g_render_split_screen_active = true;
extern "C" long __cdecl port_split_screen_full_detail(void) { return 0; }
bool geometry_cache_block_acquire(s_geometry_block_info *, dword) { return true; }

/* the finest level of detail and the next one, and the part of the model that each draws */
enum { k_near = k_light_transfer_max_detail_level, k_far = k_near - 1, k_near_part = 0, k_far_part = 16 };

// A vertex takes its light from a color group, which has a base color and one color change per vertex weight.
// This model has one group and one weight. The base and the change each use nine coefficients per color
// channel, for 54 input values.
// The result holds three base values, one unused slot and three changes.
enum { k_level_reals = 54, k_node_reals = 7 };

static s_light_transfer_definition model;

/* Give each detail level its own coefficients and let both share the vertex stream. */
static void make_model()
{
	static s_light_transfer_section near_part = { k_near_part, k_light_transfer_values_per_vertex };
	static s_light_transfer_section far_part = { k_far_part, k_light_transfer_values_per_vertex };
	static s_light_transfer_level levels[] = { { 0, 1, &near_part }, { k_level_reals, 1, &far_part } };
	static real light[NUMBEROF(levels) * k_level_reals];
	static s_stream_description stream;
	for (long i = 0; i < NUMBEROF(light); i++)
		light[i] = port_draw();
	s_coefficient_layout *layout = (s_coefficient_layout *)&model;
	layout->order = k_spherical_harmonics_order;
	layout->group_count = layout->weights_per_group = 1;
	layout->data = light;
	model.count = NUMBEROF(levels);
	model.groups = levels;
	model.data = (byte *)&stream;
}

/* Starts a new picture with an empty table of lit objects and an empty rendering workspace. */
static void begin_picture()
{
	g_light_transfer_entry_count = 0;
	g_render_memory_arena.workspace.size = 0;
}

/* Requests lighting for the object at the given level of detail and looks up the part's vertex stream.
   Returns true if the part finds a stream to draw with.
   If light is supplied and the object has a cache entry, copies the cached light even when the part
   finds no stream. Without an entry, the output stays unchanged. */
static bool window_shows(long object, long level, real *light = NULL)
{
	static s_render_model_matrix_set const nodes = {
		0, 0, { { 0, 1 } }, /* The first region uses one matrix, starting at index zero. */
		{ { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } } } }
	};
	static byte const part = 0;
	static point3f const center = {};
	light_transfer_light_object((s_coefficient_layout const *)&model, level, object,
		&nodes, 1, &part, NONE, &center);
	long entry = find_light_transfer_entry(object);
	if (light && entry != NONE)
		memcpy(light, table_entry_data(g_light_transfer_objects[entry].data_handle), k_node_reals * sizeof(real));
	return light_transfer_get_vertex_stream(object, &model, level == k_near ? k_near_part : k_far_part) != NULL;
}

static void port_test(void)
{
	real alone_near[k_node_reals], alone_far[k_node_reals], light[k_node_reals];
	make_model();
	begin_picture();
	bool is_lit = window_shows(1, k_near, alone_near);
	begin_picture();
	is_lit &= window_shows(1, k_far, alone_far);
	port_check(is_lit && memcmp(alone_near, alone_far, sizeof(light)), "one window: lit at each level, by its own numbers");

	begin_picture();
	window_shows(1, k_near);
	port_check(!window_shows(1, k_far, light) && !memcmp(light, alone_near, sizeof(light)),
		"off: another level in the second window finds no light, as on the console");
	port_check(window_shows(1, k_near) && g_light_transfer_entry_count == 1, "off: the first window's level finds it");

	g_split_screen_full_detail = true;
	begin_picture();
	window_shows(1, k_near);
	port_check(window_shows(1, k_far, light) && !memcmp(light, alone_far, sizeof(light)),
		"on: another level in the second window is lit as for one player");
	port_check(window_shows(1, k_near, light) && !memcmp(light, alone_near, sizeof(light)), "on: and the first level again in a third");
	long used = g_render_memory_arena.workspace.size;
	window_shows(1, k_near);
	port_check(g_render_memory_arena.workspace.size == used, "on: the same level in a fourth window is not lit anew");

	begin_picture();
	for (long object = 0; object < k_light_transfer_object_limit; object++)
		window_shows(object, k_near);
	bool all_lit = window_shows(0, k_far);
	for (long object = 1; object < k_light_transfer_object_limit; object++)
		all_lit &= window_shows(object, k_near, light) && !memcmp(light, alone_near, sizeof(light));
	port_check(all_lit && g_light_transfer_entry_count == k_light_transfer_object_limit,
		"on: with a full table too, and all other objects keep their light");
}
