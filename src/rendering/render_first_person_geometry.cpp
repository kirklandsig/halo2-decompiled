// @flags /O2 /arch:SSE /Gr
/* Builds the visible geometry list for a camera and draws first-person models such as the held weapon.
   Start at visibility_build_for_camera for the search. For a layer that draws first-person models,
   start at first_person_geometry_draw after the world is drawn. Then first_person_geometry_draw_lights
   applies the cached lights and first_person_geometry_draw runs again for fog. */

#include "depth_of_field_layers.h"
#include "render_geometry.h"
#include "render_queue_sources.h"
#include "object_datum.h"
#include "render_state_cache.h"
#include "visible_geometry_list.h"

#include "base_definitions.h"
#include "visibility_query_record.h"
#include "view_context_storage.h"
#include "globals.h"
#include "visible_geometry_entries.h"
#include "render_pass_states.h"
#include "render_mode_pass.h"
#include "bit_vector.h"
#include "shader_input_state.h"
#include <string.h>
#include <xtl.h>

#include "render_first_person_geometry.h"
#include "first_person_model_request.h"
#include "render_queue.h"
#include "timed_effects.h"
#include "timed_effect.h"
#include "visibility_query.h"
#include "render_visibility_lists.h"
#include "visible_clusters.h"
#include "visible_geometry_parts.h"
#include "render_device.h"
#include "dynamic_lights.h"
#include "render_filters_and_visibility.h"
#include "particle_simulation_and_rendering.h"
#include "render_lights_shadows_sky.h"

struct s_planar_camera_source;

// The radius of the search in world units. From 3 units on, visibility_query_run goes through the portals
// between clusters of the level. Only its sphere search, for smaller radii, tests distances against the radius.
#define k_camera_search_radius 1024.0f
#define k_all_depth_layers_mask (~0UL)

// Builds the list of geometry that the camera sees. Adds the viewer's unit if the search missed it and the
// list has room before its last slot. Depth blur splits the view into a near and a far layer. plane_offset
// places the plane between them, measured from the near plane. The search uses the view's cluster and
// ignores cluster_index.
// @retail 0x3f2c0
void visibility_build_for_camera(
	s_planar_camera_source const *camera_source, byte const *projection, long object_index, long cluster_index)
{
	// Nothing uses this copy. It stands to match the original's code.
	long const *cluster_index_reference = &cluster_index;
	long cluster_index_copy = *cluster_index_reference;
	(void)cluster_index_copy;
	s_planar_camera camera;
	real plane_offset = 0.0f;
	planar_camera_from_view(camera_source, &camera, projection);
	s_timed_effect_globals *effect = timed_effect_update(0);
	bool is_split = effect && effect->is_depth_blur_active;
	if (is_split)
	{
		plane_offset = effect->depth_split_distance - camera.near_distance;
	}
	first_person_models_request_resources();
	s_visibility_query *query = visibility_query_run(_visibility_query_camera, 0, &camera, 1,
		&camera.matrix.position, k_camera_search_radius, NULL, is_split, plane_offset, g_render_view_storage.view_context.cluster);
	if (object_index != NONE)
	{
		c_visible_item_list *list = query->lists[_visibility_list_objects];
		bool found = false;
		for (long i = 0; i < list->count && !found; ++i)
			found = list->item_indices[(short)i] == object_index;
		if (!found && list->unsigned_count < list->maximum_count - 1)
		{
			list->item_indices[list->unsigned_count] = object_index;
			list->item_flags[list->unsigned_count] = 0;
			list->unused_values[list->unsigned_count] = 0;
			list->cluster_mask_indices[list->unsigned_count] = NONE;
			++list->unsigned_count;
		}
	}
	visible_geometry_collect(true);
	visible_entries_mark_parts();
}

#include "render_depth_layer.h"
#include "light_datum.h"

extern long g_first_person_geometry_count, g_first_person_light_count;
extern long g_render_active_mode, g_render_mode_target;
extern byte g_transparent_objects_rendering, g_first_person_rendering, g_light_pass_active;
extern real g_render_near_depth, g_render_far_depth;

// Returns an untyped pointer to the draw geometry of a model section, level cluster or instance.
__declspec(noinline) void *visible_geometry_get_section_data(short index, bool is_instance, bool load);

/* The first-person geometry cached for one light. Block 0 overlaps other storage, so the lights start at
   block k_first_person_light_first_block (visible_geometry_entries.h). */
#define FIRST_PERSON_LIGHT_BLOCK(cache_index) \
	(g_first_person_light_cache.records.blocks[(cache_index) + (long)k_first_person_light_first_block])

/* Queues the visible first-person parts that one cached light reaches, for lighting. mode is an
   e_depth_layer_mode. The plane faces away from the camera, so the near layer lies behind it and the
   far layer in front. _depth_layer_none takes both sides. Only entries without a depth group qualify.
   They have all bits of k_visible_entry_depth_group_mask set.
   First clears the lighting and shadow caster queues and copies the light's geometry after the entries
   of the view. */
// @retail 0x402b0
void first_person_geometry_queue_lit(long cache_index, long mode)
{
	g_render_queues.groups[_render_queue_lit].count = 0;
	g_render_queues.groups[_render_queue_lit].first = 0;
	g_render_queues.groups[_render_queue_lit].flags = 0;
	g_render_queues.groups[_render_queue_shadow_casters].count = 0;
	g_render_queues.groups[_render_queue_shadow_casters].first = 0;
	g_render_queues.groups[_render_queue_shadow_casters].flags = 0;
	if (FIRST_PERSON_LIGHT_BLOCK(cache_index).count > 0)
	{
		long first = g_visible_geometry.list.entry_count = g_visible_geometry.list.camera_entry_count;
		memcpy(g_visible_geometry.visible_geometry_entries + g_visible_geometry.list.entry_count,
			FIRST_PERSON_LIGHT_BLOCK(cache_index).entries,
			FIRST_PERSON_LIGHT_BLOCK(cache_index).count * sizeof(s_visible_geometry_entry));
		g_visible_geometry.list.entry_count += FIRST_PERSON_LIGHT_BLOCK(cache_index).count;

		dword selection = !mode ? k_all_depth_layers_mask :
			mode == _depth_layer_near ? VISIBLE_ENTRY_FLAG(_visible_entry_is_behind_plane_bit) :
			VISIBLE_ENTRY_FLAG(_visible_entry_is_in_front_of_plane_bit);

		// Read the cached entries but queue their copies at first + n. The repeated loop test and the pointer beside
		// the counter match the original's code.
		long n = 0;
		if (n < FIRST_PERSON_LIGHT_BLOCK(cache_index).count)
		{
			for (s_visible_geometry_entry const *entry = FIRST_PERSON_LIGHT_BLOCK(cache_index).entries;
				n < FIRST_PERSON_LIGHT_BLOCK(cache_index).count; ++n, ++entry)
			{
				long index = first + n;
				if (entry->render_flags & selection & k_visible_entry_flags_mask &&
					entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit) &&
					VISIBLE_ENTRY_OPACITY(entry) > 0 &&
					(entry->packed_indices & k_visible_entry_depth_group_mask) == k_visible_entry_depth_group_mask)
				{
					byte weight = g_visible_geometry.list.screen_size_weights[index];
					long region_index = VISIBLE_ENTRY_REGION(entry->packed_indices);
					byte material_index = g_visible_geometry.list.material_indices[(short)index];
					long material = NONE;
					if (material_index != k_no_replacement_material)
						material = g_visible_geometry.list.materials[material_index];
					s_draw_geometry *geometry = (s_draw_geometry *)visible_geometry_get_section_data(
						(short)index, (bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1), false);
					if (geometry)
					{
						for (long part = 0; part < geometry->part_count; ++part)
						{
							s_visible_part_sort_context context;
							if (visible_part_get_sort_info((short)index, &context, (short)part, (short)region_index) &&
								visible_geometry_part_is_visible(VISIBLE_ENTRY_SUBPARTS(entry), (short)index, part))
							{
								long chosen = context.material;
								if (material != NONE)
									chosen = material;
								if (chosen != NONE)
									render_queue_add_visible_part(index, part, _render_queue_lit, weight, &context, chosen, true,
										k_keep_all_pass_flags, k_add_no_pass_flags);
							}
						}
					}
				}
			}
		}
	}
}

// Lights the first-person geometry of a depth layer with the cached lights and always returns true.
// Skips lights with no geometry and draws no shadows. mode is an e_depth_layer_mode.
// @retail 0x404b0
bool first_person_geometry_draw_lights(long mode)
{
	// Starting at the first light keeps the block offset out of the loop, as in the original.
	s_first_person_light_block const *lights = &FIRST_PERSON_LIGHT_BLOCK(0);
	for (long cache_index = 0; cache_index < g_first_person_light_count; ++cache_index)
	{
		if (lights[cache_index].count <= 0)
			continue;
		long light_index = lights[cache_index].light_index;
		s_light_datum *light = (s_light_datum *)(g_lights->data + (light_index & k_record_pool_index_mask) * (long)sizeof(s_light_datum));
		byte *definition = g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
		s_light_shape shape;
		light_prepare_for_render(light_index, &shape, true);
		// This walk up to the root object has no effect. It stands to match the original's code.
		if (light->attachment_index != NONE)
		{
			long parent = light->owner_index;
			while (parent != NONE)
				parent = OBJECT_DATUM_AT(parent)->parent_index;
		}
		first_person_geometry_queue_lit(cache_index, mode);
		// The frame view extends past the frame to the light's texture offsets.
		// The shape view covers the prefix through the far distance. The tag supplies the projection settings.
		light_begin_rendering(light_index, (s_light_frame_view *)&light->frame, (s_light_shape_view *)&shape,
			(s_light_projection_definition *)definition, k_unused_light_render_scale, false, 1.0f);
		g_render_view_storage.is_rendering_light = true;
		dword flags = (short)shape.kind == _light_kind_sphere ? 1 << _view_light_is_omnidirectional_bit : 0;
		bit_vector_set(&flags, _view_light_has_second_color_bit,
			g_shader_input_state.colors.secondary_color.i > 0.0f || g_shader_input_state.colors.secondary_color.j > 0.0f ||
			g_shader_input_state.colors.secondary_color.k > 0.0f);
		g_render_view_storage.flags = flags & ~k_view_light_shadow_flags;
		draw_render_mode(_render_mode_shadow_receivers);
		draw_render_mode(_render_mode_light_offscreen);
		draw_render_mode(_render_mode_light_color);
		if ((g_render_view_storage.flags & (1 << _view_light_is_omnidirectional_bit)) &&
			(bool)((g_render_view_storage.flags >> _view_light_has_second_color_bit) & 1))
			draw_render_mode(_render_mode_light_second_color);
		g_light_pass_active = false;
		g_render_state_cache[_render_state_stencil_enabled] = 0;
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
		D3DDevice_SetScissors(0, FALSE, 0);
		D3DDevice_SetDepthClipPlanes(g_render_near_depth, g_render_far_depth, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		g_render_view_storage.is_rendering_light = false;
		g_render_view_storage.flags = 0;
	}
	return true;
}

// Queues and draws the visible first-person parts and particles of a depth layer and always returns true.
// For each layer that draws first-person models, the first call comes before first_person_geometry_draw_lights.
// It tries the passes here except the fog, including _render_mode_after_lights. The second call comes after
// the lights, sets only_fog and tries just the fog pass. mode chooses the layer,
// as in first_person_geometry_queue_lit.
// @retail 0x3fdf0
bool first_person_geometry_draw(long mode, bool only_fog)
{
	// First-person draws start after the entries already queued.
	g_transparent_queue.first_draw_index = g_transparent_queue.count;
	dword selection = !mode ? k_all_depth_layers_mask :
		mode == _depth_layer_near ? VISIBLE_ENTRY_FLAG(_visible_entry_is_behind_plane_bit) :
		VISIBLE_ENTRY_FLAG(_visible_entry_is_in_front_of_plane_bit);
	g_render_queues.groups[_render_queue_view].saved_flags = g_render_queues.groups[_render_queue_view].flags;
	g_render_queues.groups[_render_queue_view].flags = 0;
	g_render_queues.groups[_render_queue_view].first = g_render_queues.groups[_render_queue_view].count;
	particle_systems_queue_for_view(true);
	for (long n = 0; n < g_first_person_geometry_count; ++n)
	{
		// Each index gives the place of a first-person entry in visible_geometry_entries.
		// The indices follow the last light block. first_person_geometry_reset fills them with NONE through
		// the eighth record of FIRST_PERSON_LIGHT_RECORDS, whose values start here.
		// As a short, an empty entry equals NONE.
		short index_bits = (short)g_first_person_light_cache.records.indices[n];
		if (index_bits == NONE)
			continue;
		long index = (short)index_bits;
		s_visible_geometry_entry const *entry = &g_visible_geometry.visible_geometry_entries[index];
		if (!((entry->render_flags & selection) & k_visible_entry_flags_mask) ||
			!(entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit)) ||
			VISIBLE_ENTRY_OPACITY(entry) <= 0 ||
			(entry->packed_indices & k_visible_entry_depth_group_mask) != k_visible_entry_depth_group_mask)
			continue;

		// A replacement material applies to every visible part of this section.
		byte weight = g_visible_geometry.list.screen_size_weights[index];
		long region_index = VISIBLE_ENTRY_REGION(entry->packed_indices);
		byte material_index = g_visible_geometry.list.material_indices[index];
		long material = NONE;
		if (material_index != k_no_replacement_material)
			material = g_visible_geometry.list.materials[material_index];
		s_draw_geometry *geometry = (s_draw_geometry *)visible_geometry_get_section_data(
			(short)index_bits, (bool)((entry->render_flags >> _visible_entry_is_instance_bit) & 1), false);
		if (!geometry)
			continue;
		for (long part = 0; part < geometry->part_count; ++part)
		{
			s_visible_part_sort_context context;
			if (visible_part_get_sort_info((short)index_bits, &context, (short)part, (short)region_index) &&
				visible_geometry_part_is_visible(VISIBLE_ENTRY_SUBPARTS(entry), index, part))
			{
				long chosen = context.material;
				if (material != NONE)
					chosen = material;
				if (chosen != NONE)
					render_queue_add_visible_part(index, part, _render_queue_view, weight, &context, chosen, false,
						k_keep_all_pass_flags, k_add_no_pass_flags);
			}
		}
	}
	// After lighting, only the fog pass remains.
	if (only_fog)
		draw_render_mode(_render_mode_fog);
	else
	{
		draw_render_mode(_render_mode_offscreen);
		draw_render_mode(_render_mode_lightmap);
		draw_render_mode(_render_mode_before_lights);
		draw_render_mode(_render_mode_second_before_lights);
		draw_render_mode(_render_mode_last_before_lights);
		if (render_mode_begin_pass(_render_mode_after_lights)) { render_mode_draw_queue(); render_mode_end(); }
	}
	g_render_queues.groups[_render_queue_view].flags = g_render_queues.groups[_render_queue_view].saved_flags;
	g_render_queues.groups[_render_queue_view].first = 0;
	return true;
}
