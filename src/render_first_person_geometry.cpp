// @flags /O2 /arch:SSE /Gr
/* Builds the visible geometry list for a camera. After the world is drawn, separate passes draw
   first-person models such as the held weapon and apply the lights cached for those models. */

#include "depth_parameters_storage.h"
#include "render_geometry.h"
#include "render_source_storage.h"
#include "object_datum.h"
#include "render_state_cache.h"
#include "material_records_storage.h"

#include "base_definitions.h"
#include "visibility_storage.h"
#include "view_context_storage.h"
#include "globals.h"
#include "index_cache_storage.h"
#include "render_pass_states.h"
#include "selected_source_pass.h"
#include "bit_vector.h"
#include "reset_storage.h"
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

// Builds the visible geometry list and adds the viewer's unit if the search missed it and the list has
// room before its last slot. Depth blur supplies the split distance relative to the near plane.
// The search uses the view's cluster regardless of identifier.
// @retail 0x3f2c0
void visibility_build_for_camera(s_planar_camera_source const *source, byte const *view, long object_index, long identifier)
{
	long const *identifier_reference = &identifier;
	long identifier_copy = *identifier_reference;
	(void)identifier_copy;
	s_planar_camera camera;
	real offset = 0.0f;
	planar_camera_from_view(source, &camera, view);
	s_timed_effect_globals *effect = timed_effect_update(0);
	bool enabled = effect && effect->is_depth_blur_active;
	if (enabled)
	{
		offset = effect->depth_split_distance - camera.near_distance;
	}
	first_person_models_request_resources();
	s_bit_vector_pool *data = visibility_query_run(_visibility_query_camera, 0, &camera, 1,
		&camera.matrix.position, 1024.0f, NULL, enabled, offset, g_render_view_storage.view_context.cluster);
	if (object_index != NONE)
	{
		c_entry_list *list = data->lists[2];
		bool found = false;
		for (long i = 0; i < list->count && !found; ++i)
			found = list->item_indices[(short)i] == object_index;
		if (!found && list->unsigned_count < list->maximum_count - 1)
		{
			list->item_indices[list->unsigned_count] = object_index;
			list->entry_flags[list->unsigned_count] = 0;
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

__declspec(noinline) void *visible_geometry_get_section_data(short index, bool instance, bool load);

/* Clears the lighting and shadow caster queues, appends a cached light's first-person geometry after the view's
   entries and queues its visible parts for lighting. mode is an e_depth_layer_mode. */
// @retail 0x402b0
void first_person_geometry_queue_lit(long cache_index, long mode)
{
	g_render_source_storage.groups[_render_queue_lit].count = 0;
	g_render_source_storage.groups[_render_queue_lit].first = 0;
	g_render_source_storage.groups[_render_queue_lit].flags = 0;
	g_render_source_storage.groups[_render_queue_shadow_casters].count = 0;
	g_render_source_storage.groups[_render_queue_shadow_casters].first = 0;
	g_render_source_storage.groups[_render_queue_shadow_casters].flags = 0;
	if (g_first_person_light_cache.records.blocks[cache_index + 1].count > 0)
	{
		long first = g_material_records_storage.positions.current = g_material_records_storage.positions.previous;
		memcpy(g_material_records_storage.visible_geometry_entries + g_material_records_storage.positions.current,
			g_first_person_light_cache.records.blocks[cache_index + 1].entries,
			g_first_person_light_cache.records.blocks[cache_index + 1].count * sizeof(s_visible_geometry_entry));
		g_material_records_storage.positions.current += g_first_person_light_cache.records.blocks[cache_index + 1].count;

		dword selection = !mode ? ~0UL :
			mode == _depth_layer_near ? VISIBLE_ENTRY_FLAG(_visible_entry_is_behind_plane_bit) :
			VISIBLE_ENTRY_FLAG(_visible_entry_is_in_front_of_plane_bit);

		// Read the cached entries but queue their copies at first + n. The repeated loop test and the pointer beside
		// the counter match the original's code.
		long n = 0;
		if (n < g_first_person_light_cache.records.blocks[cache_index + 1].count)
		{
			for (s_visible_geometry_entry const *entry = g_first_person_light_cache.records.blocks[cache_index + 1].entries;
				n < g_first_person_light_cache.records.blocks[cache_index + 1].count; ++n, ++entry)
			{
				long index = first + n;
				if (entry->render_flags & selection & k_visible_entry_flags_mask &&
					entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit) &&
					VISIBLE_ENTRY_OPACITY(entry) > 0 &&
					(entry->flags & k_visible_entry_depth_group_mask) == k_visible_entry_depth_group_mask)
				{
					byte weight = g_material_records_storage.positions.weights[index];
					long region_index = VISIBLE_ENTRY_REGION(entry->flags);
					byte material_index = g_material_records_storage.positions.material_indices[(short)index];
					long material = NONE;
					if (material_index != k_no_replacement_material)
						material = g_material_records_storage.positions.materials[material_index];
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
									render_queue_add_visible_part(index, part, _render_queue_lit, weight, &context, chosen, true, ~0UL, 0);
							}
						}
					}
				}
			}
		}
	}
}

// Applies each cached light to first-person geometry without shadows. The walk up to the
// light's root object has no effect. The result is always true.
// @retail 0x404b0
bool first_person_geometry_draw_lights(long mode)
{
	for (long cache_index = 0; cache_index < g_first_person_light_count; ++cache_index)
	{
		if (FIRST_PERSON_LIGHT_RECORDS[cache_index].count <= 0)
			continue;
		long light_index = FIRST_PERSON_LIGHT_RECORDS[cache_index].index;
		s_light_datum *light = (s_light_datum *)(g_lights->data + (light_index & 0xffff) * (long)sizeof(s_light_datum));
		byte *definition = g_tag_instances[light->tag_index & 0xffff].bytes;
		s_light_shape shape;
		light_prepare_for_render(light_index, &shape, true);
		if (light->attachment_index != NONE)
		{
			long parent = light->owner_index;
			while (parent != NONE)
				parent = OBJECT_DATUM_AT(parent)->parent_index;
		}
		first_person_geometry_queue_lit(cache_index, mode);
		light_begin_rendering(light_index, (s_light_frame_view *)&light->frame, (s_light_shape_view *)&shape,
			(s_light_projection_definition *)definition, 1024.0f, false, 1.0f);
		g_render_view_storage.is_rendering_light = true;
		dword flags = (short)shape.kind == _light_kind_sphere ? 1 << _view_light_is_omnidirectional_bit : 0;
		bit_vector_set(&flags, _view_light_has_second_color_bit,
			g_reset_storage.colors.second.i > 0.0f || g_reset_storage.colors.second.j > 0.0f ||
			g_reset_storage.colors.second.k > 0.0f);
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

// Queues the visible first-person geometry and draws its passes, or only its fog with single_pass set. Each
// depth layer calls it twice, before and after the lights. mode is the layer, as in first_person_geometry_queue_lit.
// @retail 0x3fdf0
bool first_person_geometry_draw(long mode, bool single_pass)
{
	// First-person draws start after the entries already queued.
	g_transparent_queue.first_draw_index = g_transparent_queue.count;
	dword selection = !mode ? ~0UL :
		mode == _depth_layer_near ? VISIBLE_ENTRY_FLAG(_visible_entry_is_behind_plane_bit) :
		VISIBLE_ENTRY_FLAG(_visible_entry_is_in_front_of_plane_bit);
	g_render_source_storage.groups[_render_queue_view].saved_flags = g_render_source_storage.groups[_render_queue_view].flags;
	g_render_source_storage.groups[_render_queue_view].flags = 0;
	g_render_source_storage.groups[_render_queue_view].first = g_render_source_storage.groups[_render_queue_view].count;
	particle_systems_queue_for_view(true);
	for (long n = 0; n < g_first_person_geometry_count; ++n)
	{
		// The indices follow the last light block, where they read as the values of the eighth record.
		short index_bits = ((short const *)FIRST_PERSON_LIGHT_RECORDS[k_first_person_light_limit - 1].values)[n];
		if (index_bits == NONE)
			continue;
		long index = (short)index_bits;
		s_visible_geometry_entry const *entry = &g_material_records_storage.visible_geometry_entries[index];
		if (!((entry->render_flags & selection) & k_visible_entry_flags_mask) ||
			!(entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit)) ||
			VISIBLE_ENTRY_OPACITY(entry) <= 0 ||
			(entry->flags & k_visible_entry_depth_group_mask) != k_visible_entry_depth_group_mask)
			continue;

		// A replacement material applies to every visible part of this section.
		byte weight = g_material_records_storage.positions.weights[index];
		long region_index = VISIBLE_ENTRY_REGION(entry->flags);
		byte material_index = g_material_records_storage.positions.material_indices[index];
		long material = NONE;
		if (material_index != k_no_replacement_material)
			material = g_material_records_storage.positions.materials[material_index];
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
					render_queue_add_visible_part(index, part, _render_queue_view, weight, &context, chosen, false, ~0UL, 0);
			}
		}
	}
	// After lighting, only the fog pass remains.
	if (single_pass)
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
	g_render_source_storage.groups[_render_queue_view].flags = g_render_source_storage.groups[_render_queue_view].saved_flags;
	g_render_source_storage.groups[_render_queue_view].first = 0;
	return true;
}
