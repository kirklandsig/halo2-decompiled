// @flags /O2 /arch:SSE /Gr
/* Prepares the objects that a visibility query finds and submits their models for drawing.
   Start at visibility_submit_objects. For each object, visibility_submit_object works out its size on screen
   and its fade. submit_object_with_children handles the overlays for object functions, shields and camouflage.
   It also walks the attachments and sends the models to the visible geometry list. */
#include "object_kinds.h"
#include "object_render_setup.h"
#include "projection_storage.h"
#include "base_definitions.h"
#include "visibility_query_record.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "visible_geometry_entries.h"
#include "depth_groups_storage.h"
#include <math.h>
#include "visible_object_submit.h"
#include "render_lights_shadows_sky.h"
#include "visibility_query.h"
#include "object_render_request_submit.h"
#include "render_visibility_lists.h"
#include "port_differences.h"

// Returns the distance between two points, worked out in doubles.
PRIVATE __forceinline real visible_object_get_distance(point3f const *first_point, point3f const *second_point)
{
	double delta_x = (double)first_point->x - second_point->x;
	double delta_y = (double)first_point->y - second_point->y;
	double delta_z = (double)first_point->z - second_point->z;
	return (real)sqrt(delta_z * delta_z + delta_y * delta_y + delta_x * delta_x);
}

// The two pragmas around the function match the original's code.
#pragma inline_depth(0)
// Submits the objects found by the query for drawing, starting with models that have vertex lighting data.
// If a light pass selects first-person models, it revisits the object for the ordinary model's shadow.
// The first-person models themselves cast no shadow.
// @retail 0x133720
void visibility_submit_objects(s_visibility_query *query, bool includes_children)
{
	visibility_move_lit_models_first(query);
	long group_counter = 0;
	bool only_casts_shadow = false;
	long list_index = 0;
	while (list_index < query->lists[_visibility_list_objects]->count)
	{
		bool used_first_person = visibility_submit_object(query, (short)list_index, only_casts_shadow,
			&group_counter, NONE, includes_children);
		only_casts_shadow = false;
		if (used_first_person && query->mode == _visibility_query_light)
		{
			only_casts_shadow = true;
			list_index--;
		}
		list_index++;
	}
}
#pragma inline_depth(255)

// Prepares one object for drawing and returns true if it selects first-person models.
// The result holds even if no models are submitted. The function submits the object
// and its requested attachments unless it has faded out or a light or shadow pass
// skips it because of camouflage. A depth group keeps transparent surfaces together in the draw order.
// group_counter counts the depth groups allocated for overlays.
// @retail 0x133790
bool visibility_submit_object(s_visibility_query *query, short list_index, bool only_casts_shadow,
	long *group_counter, long group_index, bool includes_children)
{
	bool ignores_first_person = query->mode == _visibility_query_shadow || only_casts_shadow;
	c_entry_list *object_list = query->lists[_visibility_list_objects];
	long list_offset = list_index;
	long source_object_index = object_list->item_indices[list_offset];
	s_object_common_datum const *object = OBJECT_DATUM_AT(source_object_index);
	s_object_render_request request;
	request.object_index = source_object_index;
	request.bounds_center = object->bounds_center;
	request.bounds_radius = object->bounds_radius;
	// How large the object is on the screen: its depth in the view, then its diameter in pixels. One operation in
	// each statement, so that every product and sum is rounded as in the original.
	point3f const *sphere_center = &request.bounds_center;
	real depth_from_y = sphere_center->y * g_render_view_storage.projection.camera.world_y_axis.k;
	real view_depth = sphere_center->z * g_render_view_storage.projection.camera.world_z_axis.k;
	view_depth += depth_from_y;
	real depth_from_x = sphere_center->x * g_render_view_storage.projection.camera.world_x_axis.k;
	view_depth += depth_from_x;
	view_depth += g_render_view_storage.projection.camera.world_origin.z;
	if (!(view_depth >= 0.0f))
		view_depth = 0.0f - view_depth;
	if (!(view_depth > k_visibility_minimum_depth))
		view_depth = k_visibility_minimum_depth;
	real pixels_per_unit = g_render_view_storage.projection.scale.y / view_depth;
	real projected_radius = pixels_per_unit * request.bounds_radius;
	request.projected_diameter = g_render_object_screen_size_scale * (projected_radius * 2.0f);

	// Distance fading uses the scaled distance to the camera, even for a light or shadow query.
	request.camera_distance = visible_object_get_distance(&request.bounds_center,
		&g_render_view_storage.camera.position) * g_render_view_storage.camera.scale;
	byte shadow_opacity;
	object_get_distance_fades(source_object_index, request.camera_distance, &request.distance_opacity, &shadow_opacity);

	// Start with the caller's group index. An overlay can allocate a group of its own below.
	object_list = query->lists[_visibility_list_objects];
	long item_flags = object_list->entry_flags[list_offset];
	request.geometry_flags = visibility_get_geometry_flags(query, item_flags);
	request.is_in_sky = (item_flags & k_visible_item_is_in_sky_flag) != 0;
	request.group_depth = 0.0f;
	request.has_depth_group = false;
	request.depth_group_counter = group_counter;
	request.depth_group_index = group_index;
	request.override_material_index = NONE;
	// The original sets the type only for an object with a depth group but tests it for every object. NONE is the
	// value object_render_request_submit uses for no group.
	PORT_SET(request.depth_group_type, NONE);
	request.is_camouflage_pass = false;
	request.camouflage_strength = 0.0f;
	request.overlay_opacity = 0.0f;
	request.cleared_on_setup = 0;
	request.cluster_mask_index = NONE;
	short cluster_mask_index = item_flags & k_visible_item_is_contained_flag ? NONE : object_list->cluster_mask_indices[list_offset];
	if (cluster_mask_index != NONE)
	{
		request.part_visibility_flags = VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit);
		request.cluster_mask_index = cluster_mask_index;
	}
	else
		request.part_visibility_flags = VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
	// Choose its models and the overlays.
	object_render_batch_prepare(ignores_first_person, query->mode, request.object_index, request.camera_distance,
		request.projected_diameter, &request.batch, &request.bounds_center, request.is_in_sky);
	request.part_visibility_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_has_strips_bit) | VISIBLE_ENTRY_FLAG(_visible_entry_has_cluster_mask_bit);
	if (only_casts_shadow)
	{
		request.batch.uses_first_person_models = false;
		request.geometry_flags = (request.geometry_flags & ~VISIBLE_ENTRY_FLAG(_visible_entry_is_lit_bit)) | VISIBLE_ENTRY_FLAG(_visible_entry_casts_shadow_bit);
	}
	else if (request.batch.uses_first_person_models && query->mode == _visibility_query_light)
		request.geometry_flags &= ~VISIBLE_ENTRY_FLAG(_visible_entry_casts_shadow_bit);
	bool used_first_person = request.batch.uses_first_person_models;
	if (request.distance_opacity > 0)
	{
		if (!(request.batch.flags & k_render_batch_camouflage_flag) || query->mode == _visibility_query_camera)
		{
			query->submit_object_with_children(&request, includes_children, false, ignores_first_person);
			used_first_person = request.batch.uses_first_person_models;
		}
	}
	else
		query->lists[_visibility_list_objects]->entry_flags[list_offset] |= k_visible_item_is_faded_out_flag;
	return used_first_person;
}

// Submits an object's overlays, then its ordinary models and what is attached to it.
// Each overlay calls this function again with is_overlay set. That call draws the overlay
// without creating more overlays. It passes is_overlay on to any children it visits.
// Camouflage replaces the ordinary draw and shares a depth group with the object function
// overlay if both are present. Shield overlays exclude attached objects.
// Function and camouflage overlays request children even if the original request did not.
// First-person batches never walk the attachments.
// @retail 0x133ab0
void s_visibility_query::submit_object_with_children(s_object_render_request *entry, bool includes_children,
	bool is_overlay, bool ignores_first_person)
{
	long child_index;
	if (entry->batch.model_count > 0)
	{
		bool is_camouflaged = false;
		if (!is_overlay)
		{
			// The model names a value on the object and supplies an overlay material.
// A positive value sets the strength of this overlay.
			if (entry->batch.flags & k_render_batch_function_overlay_flag)
			{
				vector3f delta;
				vector3d_from_points3d(&this->center, &entry->bounds_center, &delta);
				entry->group_depth = dot3f(&delta, &g_render_view_storage.camera.forward);
				is_camouflaged = false;
				if (!entry->has_depth_group)
				{
					long *counter = entry->depth_group_counter;
					entry->has_depth_group = true;
					entry->depth_group_index = (*counter)++;
					entry->depth_group_type = _depth_group_overlay;
				}
				s_object_render_request function_overlay = *entry;
				function_overlay.geometry_flags = function_overlay.part_visibility_flags;
				function_overlay.part_visibility_flags = 0;
				function_overlay.override_material_index = function_overlay.batch.overlays.function_material;
				function_overlay.overlay_opacity = function_overlay.batch.overlays.function_strength;
				submit_object_with_children(&function_overlay, true, true, ignores_first_person);
			}
			// Camouflage reuses the function overlay group if the object already has one.
			if (entry->batch.flags & k_render_batch_camouflage_flag)
			{
				vector3f delta;
				vector3d_from_points3d(&this->center, &entry->bounds_center, &delta);
				real forward_distance = dot3f(&delta, &g_render_view_storage.camera.forward);
				is_camouflaged = true;
				if (!entry->has_depth_group)
				{
					long *counter = entry->depth_group_counter;
					entry->has_depth_group = true;
					entry->depth_group_index = (*counter)++;
					entry->depth_group_type = _depth_group_camouflage;
				}
				s_object_render_request camouflage_overlay = *entry;
				camouflage_overlay.geometry_flags = entry->part_visibility_flags;
				camouflage_overlay.part_visibility_flags = 0;
				camouflage_overlay.override_material_index = camouflage_overlay.batch.overlays.camouflage_material;
				camouflage_overlay.is_camouflage_pass = true;
				camouflage_overlay.camouflage_strength = camouflage_overlay.batch.overlays.camouflage_strength;
				camouflage_overlay.group_depth = forward_distance;
				submit_object_with_children(&camouflage_overlay, true, true, ignores_first_person);
			}
			// Submit the shield hit and overcharge overlays.
			// The overcharge strength is 1 minus shield vitality, which is negative
			// for an overcharged shield. visible_geometry_add clamps its opacity to zero.
			// Each overlay gets a copy of the request before its flag is cleared on the parent.
			// The shield overlays skip attachments. Each child later copies the parent's request,
			// but preparing the child's models sets its own batch flags.
			dword batch_flags = entry->batch.flags;
			if (batch_flags & k_render_batch_shield_hit_flag)
			{
				batch_flags &= ~k_render_batch_shield_hit_flag;
				s_object_render_request shield_hit_overlay = *entry;
				shield_hit_overlay.geometry_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_overrides_material_bit);
				shield_hit_overlay.override_material_index = shield_hit_overlay.batch.overlays.shield_hit_material;
				shield_hit_overlay.overlay_opacity = shield_hit_overlay.batch.overlays.shield_hit_strength;
				entry->batch.flags = batch_flags;
				is_camouflaged = (bool)((batch_flags >> _render_batch_camouflage_bit) & 1);
				submit_object_with_children(&shield_hit_overlay, false, true, ignores_first_person);
			}
			dword batch_flags_now = entry->batch.flags;
			if (batch_flags_now & k_render_batch_overcharge_flag)
			{
				batch_flags_now &= ~k_render_batch_overcharge_flag;
				s_object_render_request overcharge_overlay = *entry;
				overcharge_overlay.geometry_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_overrides_material_bit);
				overcharge_overlay.override_material_index = overcharge_overlay.batch.overlays.overcharge_material;
				overcharge_overlay.overlay_opacity = overcharge_overlay.batch.overlays.overcharge_strength;
				entry->batch.flags = batch_flags_now;
				is_camouflaged = (bool)((batch_flags_now >> _render_batch_camouflage_bit) & 1);
				submit_object_with_children(&overcharge_overlay, false, true, ignores_first_person);
			}
		}
		if (is_overlay || !is_camouflaged)
			object_render_request_submit(entry, !includes_children);
	}

	// Children inherit the parent's distance, projected diameter and bounds, even if the parent has no models.
	if (includes_children && !entry->batch.uses_first_person_models)
	{
		child_index = OBJECT_DATUM_AT(entry->object_index)->first_child_index;
		while (child_index != NONE)
		{
			s_object_render_request child_request = *entry;
			child_request.object_index = child_index;
			// An objective weapon leaves the camouflage group and uses its own material.
			if (child_request.depth_group_type == _depth_group_camouflage)
			{
				s_object_common_datum const *child = OBJECT_DATUM_AT(child_index);
				if (child->object_type == _object_kind_weapon ?
					(bool)((s_weapon_definition *)g_tag_instances[child->definition_index & k_tag_index_mask].bytes)->objective_type :
					false)
				{
					child_request.has_depth_group = false;
					child_request.depth_group_index = k_no_depth_group;
					child_request.depth_group_type = NONE;
					child_request.override_material_index = NONE;
					child_request.is_camouflage_pass = false;
					child_request.camouflage_strength = 0.0f;
				}
			}
			// Drop the parent's cluster mask and mark the child as visible in part_visibility_flags.
			// Function and camouflage overlays also carry the parent's part flags in geometry_flags.
			// Submission combines both sets of flags.
			child_request.part_visibility_flags =
				(child_request.part_visibility_flags & ~VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit)) |
				VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
			child_request.cluster_mask_index = NONE;
			object_render_batch_prepare(ignores_first_person, this->mode, child_index, child_request.camera_distance,
				child_request.projected_diameter, &child_request.batch, &child_request.bounds_center, child_request.is_in_sky);
			submit_object_with_children(&child_request, true, is_overlay, ignores_first_person);
			child_index = OBJECT_DATUM_AT(child_index)->next_sibling_index;
		}
	}
}
