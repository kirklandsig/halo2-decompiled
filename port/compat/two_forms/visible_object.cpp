// port/compat/two_forms/visible_object.cpp: an object about to be drawn, visibility_submit_object.
// @part a agree: an object to be drawn, but for its kind
// @part b differ: that object's kind

#include "../../../src/visible_object_submit.cpp"
#include "numbers.h"

s_render_view_storage g_render_view_storage;
s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
real g_render_object_screen_size_scale = 0.75f;
static s_bit_vector_pool port_pool;
static s_object_render_request port_object;
static bool port_seen;

void visibility_move_lit_models_first(s_bit_vector_pool *) {}
dword visibility_get_geometry_flags(s_bit_vector_pool const *, word flags) { return flags * 3; }

void object_get_distance_fades(long, real distance, byte *level, byte *other)
{
	*level = 1 + (byte)(distance * 0.01f);
	*other = 0;
}

/* an object with one part, that neither fades nor is hidden */
void object_render_batch_prepare(bool, long, long, real, real, s_object_render_request *from_4, point3f const *, bool)
{
	s_object_render_request *object = (s_object_render_request *)((byte *)from_4 - 4);
	object->model_count = 1;
	object->uses_first_person_models = true;
	object->batch_flags = 0;
}

void object_render_request_submit(s_object_render_request const *object, bool)
{
	port_object = *object;
	port_seen = true;
}

static void port_test(void)
{
	static s_record_pool pool;
	static s_visible_object_header_view record;
	static s_visible_object_view instance;
	static s_visible_item_list_view list;
	static short flags, markers;
	static long objects;
	long counter = 0;

	record.instance = &instance;
	pool.data = (byte *)&record;
	g_object_headers = &pool;
	list.object_count = 1;
	list.flags = &flags;
	list.object_indices = &objects;
	list.cluster_mask_indices = &markers;
	port_pool.lists[2] = (c_entry_list *)&list;
	for (unsigned int i = 0; i < sizeof(g_render_view_storage) / 4; i++)
		((real *)&g_render_view_storage)[i] = port_between(-2.0f, 2.0f);
	for (int i = 0; i < 20000; i++)
	{
		instance.center.x = port_between(-50.0f, 50.0f);
		instance.center.y = port_between(-50.0f, 50.0f);
		instance.center.z = port_between(-50.0f, 50.0f);
		instance.radius = port_between(0.1f, 5.0f);
		flags = (short)(port_step() >> 16);
		markers = (short)(port_step() >> 30) - 1;
		port_pool.mode = i % 3;
		port_seen = false;
		port_dirty((long)port_step());
		visibility_submit_object(&port_pool, 0, false, &counter, i, true);
		s_object_render_request const &o = port_object;
		long const found[] = { port_seen, o.object_index, port_bits(o.bounds_radius), (long)o.geometry_flags, (long)o.part_visibility_flags,
			port_bits(o.projected_diameter), *(long const *)o.camera_distance, o.distance_opacity, o.cluster_mask_index, o.depth_group_index, o.has_depth_group,
			o.override_material_index, o.is_camouflage_pass, port_bits(o.camouflage_strength), port_bits(o.overlay_opacity), port_bits(o.group_depth) };
		for (unsigned int j = 0; j < sizeof(found) / 4; j++)
			port_put('a', false, 0, found[j]);
		port_put('b', false, 0, o.depth_group_type);
	}
}
