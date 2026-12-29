// Compares the render request for an object without a depth group. A depth group keeps
// transparent surfaces together in draw order. Checks the depth group type separately
// because the console code can leave it unset.
// @part a agree: selected fields of the render request apart from its depth group type
// @part b differ: the depth group type

#include "../../../src/rendering/visible_object_submit.cpp"
#include "numbers.h"

s_render_view_storage g_render_view_storage;
s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
real g_render_object_screen_size_scale = 0.75f;
static s_visibility_query port_query;
static s_object_render_request port_object;
static bool port_seen;

void visibility_move_lit_models_first(s_visibility_query *) {}
dword visibility_get_geometry_flags(s_visibility_query const *, word flags) { return flags * 3; }

void object_get_distance_fades(long, real distance, byte *object_opacity, byte *shadow_opacity)
{
	*object_opacity = 1 + (byte)(distance * 0.01f);
	*shadow_opacity = 0;
}

/* Prepares a test batch with one first-person model and no overlays. */
void object_render_batch_prepare(bool, long, long, real, real, s_object_render_batch *batch, point3f const *, bool)
{
	batch->model_count = 1;
	batch->uses_first_person_models = true;
	batch->flags = 0;
}

void object_render_request_submit(s_object_render_request const *object, bool)
{
	port_object = *object;
	port_seen = true;
}

static void port_test(void)
{
	static e_visibility_query_mode const modes[] = {
		_visibility_query_camera, _visibility_query_light, _visibility_query_shadow
	};
	static s_record_pool pool;
	static s_object_header_datum record;
	static s_object_common_datum instance;
	static byte list_memory[sizeof(c_visible_item_list)];
	c_visible_item_list &list = *(c_visible_item_list *)list_memory;
	static short flags, cluster_mask_index;
	static long object_index;
	long counter = 0;

	record.object = &instance;
	pool.data = (byte *)&record;
	g_object_headers = &pool;
	list.count = 1;
	list.item_flags = &flags;
	list.item_indices = &object_index;
	list.cluster_mask_indices = &cluster_mask_index;
	port_query.lists[_visibility_list_objects] = &list;
	for (unsigned int i = 0; i < sizeof(g_render_view_storage) / sizeof(real); i++)
		((real *)&g_render_view_storage)[i] = port_between(-2.0f, 2.0f);
	for (int i = 0; i < 20000; i++)
	{
		instance.bounds_center.x = port_between(-50.0f, 50.0f);
		instance.bounds_center.y = port_between(-50.0f, 50.0f);
		instance.bounds_center.z = port_between(-50.0f, 50.0f);
		instance.bounds_radius = port_between(0.1f, 5.0f);
		flags = (short)(port_step() >> 16);
		cluster_mask_index = (short)(port_step() >> 30) - 1;
		port_query.mode = modes[i % NUMBEROF(modes)];
		port_seen = false;
		port_dirty((long)port_step());
		visibility_submit_object(&port_query, 0, false, &counter, i, true);
		s_object_render_request const &o = port_object;
		long const found[] = { port_seen, o.object_index, port_bits(o.bounds_radius), (long)o.geometry_flags, (long)o.part_visibility_flags,
			port_bits(o.projected_diameter), port_bits(o.camera_distance), o.distance_opacity, o.cluster_mask_index, o.depth_group_index, o.has_depth_group,
			o.override_material_index, o.is_camouflage_pass, port_bits(o.camouflage_strength), port_bits(o.overlay_opacity), port_bits(o.group_depth) };
		for (unsigned int j = 0; j < NUMBEROF(found); j++)
			port_put('a', false, 0, found[j]);
		port_put('b', false, 0, o.depth_group_type);
	}
}
