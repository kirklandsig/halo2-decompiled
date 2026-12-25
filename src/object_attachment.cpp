// @flags /O2 /arch:SSE /Gr
/* An attached object's position and orientation are relative to a node on its parent.
   These routines keep the object's placement, physics and cluster membership in step as it
   joins or leaves a parent, moves through the map or leaves the game. */

#include "tag_groups.h"
#include "angles.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "object_lifecycle.h"
#include "player_datum.h"
#include "unit_record.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "object_markers.h"
#include "matrix_transform.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>

#include "record_pool.h"
#include "items.h"
#include "render_model_attachment_transforms.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "object_default_placement.h"
#include "game_havok_world.h"
#include "havok_object_deactivation.h"
#include "render_light_setup.h"
#include "vector_angle_and_perpendicular.h"
#include "unit_object_type.h"
#include "object_attachment.h"
#include "object_deletion.h"
#include "object_widgets.h"
#include "havok_memory_pools.h"
#include "havok_island_recovery.h"
#include "object_dispatch_sse.h"
#include "object_velocity_change.h"
#include "object_cluster_walk.h"
#include "unit_view_scaling.h"
#include "object_dispatch.h"
#include "cluster_reference_lists.h"
#include "collision_queries.h"
#include "scenery.h"
#include "game_engine_shared_rules.h"
#include "object_carrier_list.h"
#include "object_base_type.h"
#include "matrix_products.h"
#include "dynamic_lights.h"
#include "object_type_linking.h"
#include "structure_location.h"
#include "cluster_partition_insertion.h"
#include "object_looping_sound_playback.h"
#include "effect_instances.h"
#include "contrail_points.h"
#include "object_baked_lighting.h"
#include "object_set_placement.h"
#include "matrix4x3.h"
#include "object_regions.h"
#include "object_creation.h"
#include "scenario_object_placement.h"
#include "havok_component_collision_damage.h"

#include "object_queries.h"
#include "object_iterator.h"
#include "unit_hit.h"
#include "animation_state.h"
#include "effects.h"
#include "object_placement_data.h"
#include "model_tag.h"
#include "collision_result.h"
#include "simulation_unit_events.h"
#include "game_loop.h"
#include "object_script_values.h"
#include "bitstream_vectors.h"
#include "vector_products.h"

enum
{
	k_object_header_active = 1,
	_object_header_late_update_bit = 2,
	k_object_header_late_update = 1 << _object_header_late_update_bit,
	k_object_header_attached_this_tick = 0x20,
	_object_header_in_clusters_bit = 6,
	k_object_header_in_clusters = 1 << _object_header_in_clusters_bit,
	k_object_header_has_parent = 0x80,
	k_object_header_without_parent = 0x7f
};

enum
{
	_definition_use_parent_markers_bit = 4,
	_definition_use_light_sphere_bit = 12,
	k_object_has_attached_light = 0x10,
	k_object_has_looping_sound = 0x20,
	_object_placement_hidden_bit = 7,
	_object_in_clusters_bit = 8,
	k_object_in_clusters_flag = 1 << _object_in_clusters_bit,
	_object_outside_structure_bit = 18,
	k_object_outside_structure_flag = 1 << _object_outside_structure_bit,
	_object_all_clusters_bit = 21,
	k_object_variant_child_flag = 0x4000000,
	_object_physics_active_bit = 6,
	k_object_physics_at_rest = 0x100,
	k_motion_pending_collision_damage = 8,
	k_component_normalize_axes = 0x10000,
	k_simulation_rest_changed = 0x400,
	k_item_carried_flag = 1,
	k_remove_attached_lights = 1,
	k_add_attached_lights = 1,
	k_scenario_object_name_count = 0x280,
	_placement_source_created_in_game = 2
};

#define k_object_iterator_signature 0x86868686
#define k_cleanup_range_scale 1.2f
#define k_default_cleanup_range_squared 1600.0f
#define k_cluster_move_threshold 0.1f

enum
{
	_attachment_light = 0,
	_attachment_looping_sound = 1,
	_attachment_effect = 2,
	_attachment_contrail = 3,
	_attachment_beam_flare_or_liquid = 5
};

// Function names drive light and sound levels and the two scales of an effect.
struct s_attachment_definition
{
	dword group;
	long tag_index;
	byte unknown08[4];
	word tint_index;
	byte unknown0e[2];
	long function_name;
	long second_function_name;
};
CHECK_SIZE(s_attachment_definition, 0x18);
CHECK_OFFSET(s_attachment_definition, tint_index, 0xc);
CHECK_OFFSET(s_attachment_definition, function_name, 0x10);
CHECK_OFFSET(s_attachment_definition, second_function_name, 0x14);

// The same slot is read by object_attachments_release.
struct s_object_attachment_slot
{
	byte kind;
	byte unknown01[3];
	long index;
};
CHECK_SIZE(s_object_attachment_slot, 8);
CHECK_OFFSET(s_object_attachment_slot, index, 4);

struct s_object_name_entry
{
	byte name[0x20];
	short type;
	short placement_index;
};
CHECK_SIZE(s_object_name_entry, 0x24);
CHECK_OFFSET(s_object_name_entry, placement_index, 0x22);

// The type definition supplies the stride. Only the common part of the placement is needed here.
struct s_scenario_block
{
	long count;
	byte *elements;
};

struct s_scenario_object_placement
{
	short palette_index;
	short name_index;
	byte unknown04[0x28 - 4];
	long unique_id;
};
CHECK_OFFSET(s_scenario_object_placement, name_index, 2);
CHECK_OFFSET(s_scenario_object_placement, unique_id, 0x28);

struct s_object_view
{
	long definition_index;
	dword is_hidden : 1;
	dword : 6;
	dword is_placement_hidden : 1;
	dword is_in_clusters : 1;
	dword uses_colliding_partition : 1;
	dword mirrored : 1;
	dword : 3;
	dword is_on_garbage_list : 1;
	dword : 17;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x30 - 0x18];
	point3f bounds_center;
	real bounds_radius;
	point3f world_bounding_sphere_center;
	real world_bounding_sphere_radius;
	point3f dynamic_light_sphere_center;
	real dynamic_light_sphere_radius;
	byte unknown60[0xa0 - 0x60];
	real scale;
	byte unknown0a4[0xaa - 0xa4];
	byte type;
	byte unknown0ab[0xb4 - 0xab];
	long havok_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	union
	{
		struct
		{
			word : 6;
			word physics_active : 1;
			word skips_physics_on_detach : 1;
			word physics_at_rest : 1;
			word : 2;
			word has_pending_collision_damage : 1;
			word : 4;
		};
		word rigid_body_flags;
	};
	byte unknown0c2[0xd4 - 0xc2];
	long replication_entity_index;
	byte unknown0d8[0x10e - 0xd8];
	short root_node_offset;
	short orientations_size;
	short orientations_offset;
	short node_matrices_size;
	short node_matrices_offset;
	byte unknown118[0x11a - 0x118];
	short region_permutations_offset;
	byte unknown11c[0x12a - 0x11c];
	short animation_state_offset;
	byte item_flags;
	byte unknown12d[0x154 - 0x12d];
	long unit_index;
};
CHECK_OFFSET(s_object_view, node_matrices_offset, 0x116);
CHECK_OFFSET(s_object_view, item_flags, 0x12c);
CHECK_OFFSET(s_object_view, unit_index, 0x154);

struct s_object_header_view
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	byte unknown06[2];
	s_object_view *object;
};

CHECK_SIZE(s_object_header_view, 0xc);
CHECK_OFFSET(s_object_header_view, object, 8);

#define OBJECT_HEADER_GET(index) (&((s_object_header_view *)g_object_headers->data)[(index) & 0xffff])
#define OBJECT_GET(index) (OBJECT_HEADER_GET(index)->object)
#define TAG_DATA(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

__declspec(noinline) void object_unlink_from_parent(long object_index);

// Takes an object out of the list of children of its parent and clears its parent.
// @retail 0xb9890
void object_unlink_from_parent(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);
	s_object_view *object = header->object;
	s_object_view *parent = OBJECT_GET(object->parent_index);
	object_sibling_list_unlink(&((s_object_common_datum *)parent)->first_child_index, object_index);
	header->flags &= k_object_header_without_parent;
	object->parent_index = NONE;
	((s_object_common_datum *)object)->parent_node = NONE;
}

// A definition can pass marker lookup up the parent chain. Otherwise a hidden item held in hand
// uses its holder's markers, and all other objects use their own.
// @retail 0xb8ca0 standard
long __stdcall object_get_marker_source(long object_index)
{
	long source_index = 0;
	s_object_view *object = OBJECT_GET(object_index);

	if (object->parent_index != NONE)
	{
		word definition_flags = TAG_DATA(s_object_definition const, object->definition_index)->flags;
		if ((bool)(((dword)definition_flags >> _definition_use_parent_markers_bit) & 1))
		{
			source_index = object_get_marker_source(object->parent_index);
			goto done;
		}
	}
	if (TEST_FIELD_BIT(object->is_hidden) && ((1u << object->type) & k_object_item_mask) && item_is_held_in_hand(object_index))
	{
		source_index = object->unit_index;
		goto done;
	}
	source_index = object_index;

done:
	return source_index;
}

// The first node supplies a fallback transform. Only the empty name counts that as a match.
// With own_markers_only, skip the search for a parent or holder that supplies the markers.
// @retail 0xb8d30
short object_find_markers(long object_index, long marker_name, s_object_marker *markers, short count, bool own_markers_only)
{
	long marker_object_index = object_index;
	short result = 0;

	if (!own_markers_only)
		marker_object_index = object_get_marker_source(object_index);
	if (marker_object_index != NONE)
	{
		s_object_view *object = OBJECT_GET(marker_object_index);
		long model_index = TAG_DATA(s_object_definition, object->definition_index)->model_tag_index;

		if (model_index != NONE)
		{
			s_model_tag_view const *model = TAG_DATA(s_model_tag_view, model_index);
			byte const *region_permutations = (byte *)object + object->region_permutations_offset;
			transform4x3f const *node_matrices = (transform4x3f *)((byte *)object + object->node_matrices_offset);
			bool mirrored = TEST_FIELD_BIT(object->mirrored);

			// The volatile count preserves the node-size read even when marker lookup fails.
			volatile long node_count = object->node_matrices_size / sizeof(transform4x3f);

			long marker_group_index = render_model_marker_group_index(model->render_model_index, marker_name);

			result = render_model_get_group_markers(marker_group_index, model->render_model_index,
				region_permutations, NULL, node_matrices, mirrored, markers, count);
		}
	}

	if (!result)
	{
		s_object_view *object = OBJECT_GET(object_index);

		markers->node_index = 0;
		markers->node_matrix.scale = 1.0f;
		markers->node_matrix.rotation.forward.i = 1.0f;
		markers->node_matrix.rotation.forward.j = 0.0f;
		markers->node_matrix.rotation.forward.k = 0.0f;
		markers->node_matrix.rotation.left.i = 0.0f;
		markers->node_matrix.rotation.left.j = 1.0f;
		markers->node_matrix.rotation.left.k = 0.0f;
		markers->node_matrix.rotation.up.i = 0.0f;
		markers->node_matrix.rotation.up.j = 0.0f;
		markers->node_matrix.rotation.up.k = 1.0f;
		markers->node_matrix.position.x = 0.0f;
		markers->node_matrix.position.y = 0.0f;
		markers->node_matrix.position.z = 0.0f;
		s_object_view *node_object = OBJECT_GET(object_index);
		markers->matrix = *(transform4x3f *)((byte *)node_object + node_object->node_matrices_offset);
		markers->scale = 0.0f;
		if (TEST_FIELD_BIT(object->mirrored))
		{
			vector3f const *left = &markers->matrix.rotation.left;
			markers->matrix.rotation.left.i = 0.0f - left->i;
			markers->matrix.rotation.left.j = 0.0f - left->j;
			markers->matrix.rotation.left.k = 0.0f - left->k;
		}
		if (!marker_name)
			result = 1;
	}
	return result;
}

// Kept out of line to match the original's code.
__declspec(noinline) void __stdcall object_set_physics_at_rest(long object_index, bool disable);
// Sets the rest flag or wakes the object and its parents. Bipeds, vehicles, machines, crates and
// creatures with an active physics component ignore rest requests and wake their rigid bodies on request.
// Only items and projectiles with a replication entity mark the change for sending.
// @retail 0xb9b90
void __stdcall object_set_physics_at_rest(long object_index, bool disable)
{
	s_object_view *object = OBJECT_GET(object_index);
	long type = OBJECT_HEADER_GET(object_index)->type;

	if (((1 << type) & k_object_units_machines_crates_creatures_mask) &&
		TEST_FIELD_BIT(object->physics_active) &&
		object->havok_component_index != NONE)
	{
		if (!disable)
		{
			// Written this way to match the original's code.
			s_havok_component *const &components = (s_havok_component *)g_havok_components->data;
			havok_component_rigid_bodies_activate(&components[object->havok_component_index & 0xffff]);
		}
	}
	else if (disable)
		object->physics_at_rest = true;
	if (!disable)
	{
		object->physics_at_rest = false;
		object_wake_with_parents(object_index);
	}
	if ((1 << type) & k_object_item_mask)
	{
		s_object_view *item = OBJECT_GET(object_index);
		if (item->replication_entity_index != NONE)
			simulation_entity_mark_changed(item->replication_entity_index, k_simulation_rest_changed);
	}
	else if ((1 << type) & k_object_projectile_flag)
	{
		s_object_view *projectile = OBJECT_GET(object_index);
		if (projectile->replication_entity_index != NONE)
			simulation_entity_mark_changed(projectile->replication_entity_index, k_simulation_rest_changed);
	}
}

struct s_animation_state;
struct s_blend_orientation;
bool animation_state_begin_pose_blend(s_animation_state *state, real seconds, long node_count, s_blend_orientation *orientations,
	s_blend_orientation const *targets);

/* Starts a timed blend of an object's node orientations over the given seconds and wakes the object. A longer
   blend that still runs is left alone. */
// @retail 0xba350
void object_blend_node_orientations(long object_index, real seconds)
{
	s_object_view *object = OBJECT_GET(object_index);

	if (OBJECT_GET(object_index)->orientations_offset != NONE &&
		TAG_DATA(s_object_definition, object->definition_index)->model_tag_index != NONE)
	{
		animation_state_begin_pose_blend((s_animation_state *)((byte *)object + object->animation_state_offset), seconds,
			object->orientations_size / sizeof(s_animation_node_orientation),
			(s_blend_orientation *)((byte *)object + object->root_node_offset),
			(s_blend_orientation *)((byte *)object + object->orientations_offset));
		object_wake_with_parents(object_index);
	}
}

// Changes the scale of an object, blending from the old size over the given seconds.
// @retail 0xb7680
void object_change_scale(long object_index, real scale, real seconds)
{
	if (object_index != NONE && scale > 0.0f)
	{
		s_object_view *object = OBJECT_GET(object_index);
		real old_scale = object->scale;

		object->scale = scale;
		if (OBJECT_GET(object_index)->orientations_offset != NONE)
		{
			s_animation_node_orientation *node;
			real ratio;

			object_blend_node_orientations(object_index, seconds);
			node = (s_animation_node_orientation *)((byte *)object + object->root_node_offset);
			ratio = old_scale / scale;
			node->scale *= ratio;
			node->translation.x *= ratio;
			node->translation.y *= ratio;
			node->translation.z *= ratio;
		}
		object_refresh_nodes_and_bounds(object_index);
	}
}

// Tells whether the topmost parent of an object is entered in the clusters of the map.
// @retail 0xb9d20
bool object_root_is_in_clusters(long object_index)
{
	long root_index = NONE;

	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = OBJECT_GET(object_index)->parent_index;
	}
	return (OBJECT_HEADER_GET(root_index)->flags >> _object_header_in_clusters_bit) & 1;
}

// Hides or shows an object, and takes its lights out of the map or puts them back.
// @retail 0xb9c60
void object_hide_or_show(long object_index, bool hide)
{
	bool const *hide_reference = &hide;
	s_object_view *object = OBJECT_GET(object_index);
	if (*hide_reference)
	{
		if (!TEST_FIELD_BIT(object->is_hidden))
		{
			if (object_root_is_in_clusters(object_index))
				object_relink_attached_lights(object_index, k_remove_attached_lights, 0, 0, false);
			object->is_hidden = true;
			object_refresh_cluster_record(object_index);
		}
	}
	else if (TEST_FIELD_BIT(object->is_hidden))
	{
		object->is_hidden = false;
		if (object_root_is_in_clusters(object_index))
			object_relink_attached_lights(object_index, 0, k_add_attached_lights, 0, false);
		object_refresh_cluster_record(object_index);
	}
}

// Replacing a named placement advances the object identifier counter.
struct s_object_list_view
{
	byte structure_loaded;
	byte unknown01[3];
	short active_garbage_count;
	byte unknown06[0x18 - 6];
	long last_identifier;
};
CHECK_OFFSET(s_object_list_view, active_garbage_count, 4);
CHECK_OFFSET(s_object_list_view, last_identifier, 0x18);

/* Makes an object without a parent active, so that it is updated, if it is in a cluster of the map. */
// @retail 0xb7290
void object_make_active(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);

	if (!(header->flags & k_object_header_active) && header->cluster_index != NONE)
	{
		s_object_view *object = header->object;

		if (object->parent_index == NONE)
		{
			header->flags |= k_object_header_active;
			if ((1 << header->type) & k_object_units_machines_crates_creatures_mask)
				havok_object_on_activation(object_index);
			if (TEST_FIELD_BIT(object->is_on_garbage_list))
				((s_object_list_view *)g_object_globals)->active_garbage_count++;
		}
	}
}

__declspec(noinline) void object_make_inactive(long object_index);
// Makes an active object inactive, so that it is no longer updated.
// @retail 0xb7300
void object_make_inactive(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);
	if (header->flags & k_object_header_active)
	{
		s_object_view *object = header->object;
		header->flags &= ~(k_object_header_active | k_object_header_late_update);
		if ((1 << header->type) & k_object_units_machines_crates_creatures_mask)
			havok_object_on_deactivation(object_index);
		if (TEST_FIELD_BIT(object->is_on_garbage_list))
			((s_object_list_view *)g_object_globals)->active_garbage_count--;
	}
}

// Makes forward and up perpendicular unit vectors. If forward is too short, both come from the object.
// If up has no usable component perpendicular to forward, the function builds one from forward.
// @retail 0xb91d0
void object_fix_orientation_vectors(long object_index, vector3f *forward, vector3f *up)
{
	vector3f left;
	cross3f_staged(forward, up, &left);
	cross3f_staged(&left, forward, up);
	if (vector3f_normalize_get_length(forward) > 0.0f)
	{
		if (!(vector3f_normalize_get_length(up) > 0.0f))
			vector3f_get_up_for_forward(forward, up);
	}
	else
	{
		s_object_common_datum *object = (s_object_common_datum *)OBJECT_GET(object_index);
		*forward = object->forward;
		*up = object->up;
	}
}

static __forceinline void object_rotate_direction(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	out->i = matrix->rotation.up.i * z + matrix->rotation.left.i * y + matrix->rotation.forward.i * x;
	out->j = matrix->rotation.up.j * z + matrix->rotation.left.j * y + matrix->rotation.forward.j * x;
	out->k = matrix->rotation.up.k * z + matrix->rotation.left.k * y + matrix->rotation.forward.k * x;
}

// Gets the forward and up vectors of an object in the world, through the node of its parent.
// @retail 0xb9fc0
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up)
{
	s_object_view *object = OBJECT_GET(object_index);
	if (object->parent_index == NONE)
	{
		if (forward)
			*forward = ((s_object_common_datum *)object)->forward;
		if (up)
			*up = ((s_object_common_datum *)object)->up;
	}
	else
	{
		s_object_view *parent = OBJECT_GET(object->parent_index);
		long node = ((s_object_common_datum *)object)->attached_node_index;
		transform4x3f *matrix = (transform4x3f *)((byte *)parent + ((s_object_common_datum *)parent)->node_matrices_offset +
			node * (long)sizeof(transform4x3f));
		if (forward)
			object_rotate_direction(matrix, &((s_object_common_datum *)object)->forward, forward);
		if (up)
			object_rotate_direction(matrix, &((s_object_common_datum *)object)->up, up);
	}
}

__declspec(noinline) void __stdcall object_detach_by_type(long object_index);
// Bipeds and vehicles are pushed off their parent when detached.
// @retail 0xb9a50
void __stdcall object_detach_by_type(long object_index)
{
	s_object_view *object = OBJECT_GET(object_index);
	if (object->parent_index != NONE)
	{
		if ((1 << object->type) & k_object_unit_mask)
			unit_push_off_parent(object_index);
		else
			object_detach_from_parent(object_index);
	}
}

extern void (__stdcall *g_object_deletion_callback_table[8])(long object_index);

// Marks an object and its children for deletion and tells the other systems about it. On a client, children
// that the host replicates are detached instead and stay.
// @retail 0xb83b0
void __stdcall object_prepare_for_freeing(long object_index, bool unused)
{
	s_object_view *object = OBJECT_GET(object_index);
	object_request_deletion(object_index);
	for (dword i = 0; i < NUMBEROF(g_object_deletion_callback_table); i++)
		g_object_deletion_callback_table[i](object_index);
	long child = ((s_object_common_datum *)object)->first_child_index;
	while (child != NONE)
	{
		s_object_view *attached_object = OBJECT_GET(child);
		long next = ((s_object_common_datum *)attached_object)->next_sibling_index;
		bool replicated_child = false;
		if (g_current_game->simulation_mode == _simulation_distributed_client)
			replicated_child = attached_object->replication_entity_index != NONE;
		if (replicated_child)
		{
			if (attached_object->parent_index != NONE)
			{
				if ((1 << attached_object->type) & k_object_unit_mask)
					unit_push_off_parent(child);
				else
					object_detach_from_parent(child);
			}
		}
		else
			object_prepare_for_freeing(child, false);
		child = next;
	}
}

// Frees an object and its children, with their widgets, attachments and physics.
// @retail 0xb8460
void __stdcall object_free_with_children(long object_index, bool detach)
{
	s_object_view *object = OBJECT_GET(object_index);
	if (detach)
	{
		if (object->parent_index != NONE)
			object_unlink_from_parent(object_index);
		object_make_inactive(object_index);
		if (TEST_FIELD_BIT(object->is_in_clusters))
			object_remove_from_clusters(object_index);
	}
	object_widgets_delete(object_index);
	object_attachments_release(object_index);
	long child = ((s_object_common_datum *)object)->first_child_index;
	while (child != NONE)
	{
		long next = ((s_object_common_datum *)OBJECT_GET(child))->next_sibling_index;
		object_free_with_children(child, false);
		child = next;
	}
	bool physics = TEST_FIELD_BIT(OBJECT_GET(object_index)->physics_active);
	if (physics)
		havok_memory_relieve_pressure();
	havok_object_detach(object_index);
	if (physics)
	{
		havok_recover_pending_islands();
		havok_memory_relieve_pressure();
	}
	object_dispatch_remove(object_index);
	object_free(object_index);
}

void __stdcall object_place_relative_to_matrix(long object_index, transform4x3f const *matrix);

// Detaches an object from its parent, keeping its place in the world and the velocity of the parent.
// @retail 0xb9a90
void object_detach_from_parent(long object_index)
{
	s_object_view *object = OBJECT_GET(object_index);
	s_object_view *parent = OBJECT_GET(object->parent_index);
	bool connected = object_root_is_in_clusters(object->parent_index);

	// Reload the parent after walking the hierarchy to locate its node matrices.
	s_object_view *node_parent = OBJECT_GET(*(long volatile *)&object->parent_index);
	long node_offset = ((s_object_common_datum *)object)->parent_node * sizeof(transform4x3f);
	transform4x3f const *matrix = (transform4x3f *)((byte *)node_parent + node_offset + node_parent->node_matrices_offset);
	if (connected)
		object_relink_attached_lights(object_index, k_remove_attached_lights, 0, 0, false);
	object_unlink_from_parent(object_index);
	object_place_relative_to_matrix(object_index, matrix);
	if (connected)
		object_add_to_clusters(object_index, 0);
	if (!TEST_FIELD_BIT(object->skips_physics_on_detach) && !((1 << OBJECT_HEADER_GET(object_index)->type) & k_object_machine_flag))
		object_physics_add_to_world(object_index);
	object_change_velocities_and_wake(object_index, &((s_object_common_datum *)parent)->linear_velocity,
		&((s_object_common_datum *)parent)->angular_velocity);
	object_make_active(object_index);
	object_wake_with_parents(object_index);
	((s_object_common_datum *)object)->object_flags &= ~k_object_variant_child_flag;
}

struct s_object_link_iterator
{
	s_cluster_partition const *owner;
	long index;
};

static __forceinline long next_player_index(s_record_pool *players, long index)
{
	return data_datum_index(players, record_pool_get_next_used_index(players, index == NONE ? 0 : (index & 0xffff) + 1));
}

// Tests visibility for cleanup in the root's visible clusters. Zoom reduces the distance used for the
// radius and range tests. Beyond the radius, the object must lie within 45 degrees of aim plus its
// angular radius and within 1.2 times model range (40 units for nonpositive range, zero without a model).
// @retail 0xbba80
bool object_is_seen_by_player(long object_index)
{
	bool result = false;
	{
		// Only the root owns cluster links. Test it before looking at the child.
		long root = NONE;
		long index = object_index;
		while (index != NONE)
		{
			root = index;
			index = OBJECT_GET(index)->parent_index;
		}
		s_object_header_view *header = OBJECT_HEADER_GET(root);
		s_object_common_datum *root_object = (s_object_common_datum *)header->object;
		if (!(header->flags & k_object_header_active) || !(bool)((root_object->object_flags >> _object_in_clusters_bit) & 1) ||
			(bool)((root_object->object_flags >> _object_outside_structure_bit) & 1))
			goto done;

		// One visible cluster is enough to try the players.
		s_object_link_iterator links;
		dword const *visible_clusters = g_current_game->visible_clusters;
		short cluster = object_cluster_walk_begin(root, &links);
		while (cluster != NONE)
		{
			if (bit_vector_test(visible_clusters, cluster))
			{
				// Allow extra range for cleanup when the model specifies a positive distance.
				s_object_view *object = OBJECT_GET(object_index);
				s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
				s_object_definition *const &kept_definition = definition;
				long model_index = kept_definition->model_tag_index;
				real radius_squared = object->bounds_radius * object->bounds_radius;
				real range_squared;
				if (model_index != NONE)
				{
					byte *model = g_tag_instances[model_index & 0xffff].bytes;
					byte *const &kept_model = model;
					real range = ((s_model_tag_view *)kept_model)->visibility_range;
					if (range > 0.0f)
					{
						range *= k_cleanup_range_scale;
						range_squared = range * range;
					}
					else
						range_squared = k_default_cleanup_range_squared;
				}
				else
					range_squared = 0.0f;

				// Measure from each player's head and allow for zoom.
				long player_index = next_player_index(g_player_records, NONE);
				while (player_index != NONE)
				{
					s_player_datum *player = PLAYER_DATUM_AT(player_index);
					long unit_index = player->unit_index;
					if (unit_index != NONE)
					{
						point3f position;
						unit_locate_head(unit_index, &position);
						// Byte addressing keeps the component differences scalar.
						point3f *center = (point3f *)((byte *)object + (long)offsetof(s_object_view, bounds_center));
						vector3f offset;
						offset.i = center->x - position.x;
						offset.j = center->y - position.y;
						offset.k = center->z - position.z;
						real distance_squared = offset.k * offset.k + offset.j * offset.j + offset.i * offset.i;
						s_unit_record *unit = (s_unit_record *)OBJECT_GET(player->unit_index);
						long zoom_index = unit->zoom_level;
						real zoom = unit_zoom_level_scale(player->unit_index, zoom_index);
						if (zoom > k_real_epsilon)
							distance_squared /= zoom * zoom;
						if (distance_squared < radius_squared)
						{
							result = true;
							goto done;
						}

						// Outside the sphere, widen the view cone by the angular radius of the object.
						if (distance_squared < range_squared)
						{
							offset.i = center->x - position.x;
							offset.j = center->y - position.y;
							offset.k = center->z - position.z;
							vector3f *aim = &((s_unit_record *)OBJECT_GET(player->unit_index))->aim_goal;
							real distance = vector3f_normalize_get_length(&offset);
							real angle = (real)atan2((double)object->bounds_radius, (double)distance) + k_quarter_pi;
							if (offset.k * aim->k + offset.j * aim->j + offset.i * aim->i > cos((double)angle))
							{
								result = true;
								goto done;
							}
						}
					}
					player_index = next_player_index(g_player_records, player_index);
				}
				break;
			}
			cluster = object_cluster_walk_advance(&links);
		}
	}
done:
	return result;
}

static __forceinline transform4x3f const *object_attachment_node_transforms(byte const *object)
{
	return (transform4x3f const *)(object + ((s_object_view const *)object)->node_matrices_offset);
}

// Active crates can take their bounds from physics. The definition can select
// the light sphere for cluster tests. A center shift over 0.1 units or any radius change renews cluster
// membership and returns true. Objects outside the clusters always update and return true without joining.
// @retail 0xbdef0
bool __stdcall object_update_bounding_sphere(long object_index)
{
	s_object_view *object = OBJECT_GET(object_index);
	s_object_definition const *definition = TAG_DATA(s_object_definition const, object->definition_index);
	bool in_clusters = (bool)((((s_object_common_datum *)object)->object_flags >> _object_in_clusters_bit) & 1);
	real *bounds_radius = &object->bounds_radius;
	bool from_physics = false;

	// Active crates can have several moving bodies. Use their combined bounds when available.
	if (object->havok_component_index != NONE && ((1 << object->type) & k_object_crate_flag) &&
		TEST_FIELD_BIT(object->physics_active))
	{
		from_physics = havok_component_bounding_sphere_get(havok_component_get(object->havok_component_index),
			&object->bounds_center, bounds_radius);
	}

	// Otherwise transform the definition's offset by the first node.
	if (!from_physics)
	{
		transform4x3f const *matrix = object_attachment_node_transforms((byte const *)OBJECT_GET(object_index));
		point3f center;
		real_point3d_set(&center, definition->bounding_offset.x,
			definition->bounding_offset.y, definition->bounding_offset.z);
		point3f *output_center = &object->bounds_center;
		if (matrix->scale != 1.0f)
		{
			center.x *= matrix->scale;
			center.y *= matrix->scale;
			center.z *= matrix->scale;
		}
		output_center->x = matrix->up.i * center.z + matrix->left.i * center.y +
			matrix->forward.i * center.x + matrix->position.x;
		output_center->y = matrix->up.j * center.z + matrix->left.j * center.y +
			matrix->forward.j * center.x + matrix->position.y;
		output_center->z = matrix->up.k * center.z + matrix->left.k * center.y +
			matrix->forward.k * center.x + matrix->position.z;
		*bounds_radius = object->scale * definition->cull_radius;
	}

	// Without a separate light sphere, lights use the object bounds.
	if (definition->dynamic_light_sphere_radius > 0.0f)
	{
		point3f *secondary_center = &object->dynamic_light_sphere_center;
		point3f const *offset = &definition->dynamic_light_sphere_offset;
		point3f *primary_center = &object->bounds_center;
		secondary_center->x = primary_center->x + offset->x;
		secondary_center->y = primary_center->y + offset->y;
		secondary_center->z = primary_center->z + offset->z;
		object->dynamic_light_sphere_radius = object->scale * definition->dynamic_light_sphere_radius;
	}
	else
	{
		object->dynamic_light_sphere_center = object->bounds_center;
		object->dynamic_light_sphere_radius = object->bounds_radius;
	}

	// Choose the sphere that drives cluster membership.
	point3f center;
	real radius;
	if ((bool)(((dword)definition->flags >> _definition_use_light_sphere_bit) & 1))
	{
		center = object->dynamic_light_sphere_center;
		radius = object->dynamic_light_sphere_radius;
	}
	else
	{
		center = object->bounds_center;
		radius = object->bounds_radius;
	}

	// Avoid rebuilding cluster links for small shifts with no change in radius.
	bool moved = true;
	if (in_clusters)
	{
		vector3f delta;
		delta.i = center.x - object->world_bounding_sphere_center.x;
		delta.j = center.y - object->world_bounding_sphere_center.y;
		delta.k = center.z - object->world_bounding_sphere_center.z;
		moved = ((delta.k * delta.k + delta.i * delta.i) + delta.j * delta.j > k_cluster_move_threshold * k_cluster_move_threshold ||
			object->world_bounding_sphere_radius != radius);
	}
	if (moved)
	{
		if (in_clusters)
			object_remove_from_clusters(object_index);
		object->world_bounding_sphere_center = center;
		object->world_bounding_sphere_radius = radius;
		if (in_clusters)
			object_add_to_clusters(object_index, 0);
		return true;
	}
	return false;
}

// Stops an object that was moved at once and builds its physics again at the new place.
// @retail 0xb73b0
void object_reset_after_teleport(long object_index)
{
	vector3f const *velocity = g_real_math_zero_vector3d;
	object_change_velocities_and_wake(object_index, velocity, velocity);
	object_set_physics_at_rest(object_index, false);
	bool active = TEST_FIELD_BIT(OBJECT_GET(object_index)->physics_active);
	if (active)
		havok_memory_relieve_pressure();
	havok_object_detach(object_index);
	if (active)
	{
		havok_recover_pending_islands();
		havok_memory_relieve_pressure();
	}
	object_dispatch_physics_detached(object_index);
	havok_memory_relieve_pressure();
	havok_object_attach(object_index);
	havok_recover_pending_islands();
	havok_memory_relieve_pressure();
}

// Takes an object and its lights out of the clusters of the map.
// @retail 0xb87b0
void __stdcall object_remove_from_clusters(long object_index)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);
	s_object_view *object = header->object;
	object_relink_attached_lights(object_index, k_remove_attached_lights, 0, 0, false);
	s_cluster_partition *partition = TEST_FIELD_BIT(object->uses_colliding_partition)
		? &g_partition_colliding_storage
		: &g_partition_noncolliding_storage;
	cluster_partition_remove(partition, object_index, &((s_object_common_datum *)object)->cluster_partition_index);
	object->is_in_clusters = false;
	header->flags &= ~k_object_header_in_clusters;
}

// A clear path to an object already in a cluster succeeds without moving it. Otherwise the object
// moves to the trace position if that position has a cluster, or the function returns false.
// @retail 0xbc1d0
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index)
{
	s_object_view *object = OBJECT_GET(object_index);
	vector3f displacement;
	byte collision_storage[sizeof(s_collision_test_result)];
	s_location *collision_location = (s_location *)&((s_collision_test_result *)collision_storage)->end_location;
	((s_collision_test_result *)collision_storage)->material_type = NONE;
	displacement.i = *(real *)((byte *)object + (long)offsetof(s_object_common_datum, position.x)) - point->x;
	displacement.j = ((s_object_common_datum *)object)->position.y - point->y;
	bool result = false;
	displacement.k = ((s_object_common_datum *)object)->position.z - point->z;
	if (!collision_trace_line((k_collision_level_geometry_mask | k_collision_adjust_hit_point_flag), point, &displacement,
		object_index, ignore_unit_index, (s_collision_test_result *)collision_storage)
		&& ((s_object_common_datum *)object)->location.cluster_index != NONE)
		result = true;
	else if (collision_location->cluster_index != NONE)
	{
		object_set_position_and_axes(object_index, &((s_collision_test_result *)collision_storage)->point, 0, 0,
			collision_location, false);
		result = true;
	}
	return result;
}

bool simulation_unit_is_local_on_client(long object_index, long which);

// Reports to the host, from a client, what the melee attack of a local player hit.
// @retail 0xa9260
void __stdcall simulation_event_request_melee_damage(long unit_index, s_unit_melee_hit const *hit, long damage_definition_index)
{
	if (!simulation_unit_is_local_on_client(unit_index, true))
		return;
	bool unreplicated_target = false;
	if (hit->object_index == NONE)
	{
		if (hit->bsp_surface_index == NONE)
			return;
	}
	else
		unreplicated_target = OBJECT_GET(hit->object_index)->replication_entity_index == NONE;
	if (unreplicated_target)
		return;
	long objects[2] = { unit_index, hit->object_index };
	s_unit_melee_damage_event_data event;
	memset(&event, 0, sizeof(event));
	event.damage_definition_index = damage_definition_index;
	event.breakable_index = hit->shatter_bit_slot;
	event.instance_index = hit->level_instance_slot;
	event.collision_surface_index = hit->bsp_surface_index;
	event.material_index = hit->material_index;
	event.scale = hit->damage_scale;
	event.kind_and_modifier = hit->damage_reporting_type;
	simulation_event_send_excluding_player(NONE, _simulation_event_melee_damage, (long)NUMBEROF(objects), (long)objects,
		sizeof(event), &event, g_network_configuration.simulation_event_settings[_simulation_event_melee_damage].send_timeout);
}

static __forceinline void object_rotation_from_axes(transform4x3f *out, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	real k = up->i * forward->j - up->j * forward->i;
	real j = up->k * forward->i - up->i * forward->k;
	real i = up->j * forward->k - up->k * forward->j;
	out->left.i = i;
	out->left.j = j;
	out->left.k = k;
	out->up = *up;
	out->position.x = 0.0f;
	out->position.y = 0.0f;
	out->position.z = 0.0f;
}

static __forceinline void object_translation_matrix(transform4x3f *out, point3f const *position)
{
	out->scale = 1.0f;
	out->forward.i = 1.0f;
	out->forward.j = 0.0f;
	out->forward.k = 0.0f;
	out->left.i = 0.0f;
	out->left.j = 1.0f;
	out->left.k = 0.0f;
	out->up.i = 0.0f;
	out->up.j = 0.0f;
	out->up.k = 1.0f;
	out->position = *position;
}

// Moves an object to where the given matrix takes its own position and orientation.
// @retail 0xb98e0
void __stdcall object_place_relative_to_matrix(long object_index, transform4x3f const *matrix)
{
	s_object_view *object = OBJECT_GET(object_index);
	transform4x3f translation;
	object_translation_matrix(&translation, &((s_object_common_datum *)object)->position);
	transform4x3f orientation;
	object_rotation_from_axes(&orientation, &((s_object_common_datum *)object)->forward, &((s_object_common_datum *)object)->up);
	transform4x3f result;
	matrix4x3_concatenate(matrix, &translation, &result);
	matrix4x3_concatenate(&result, &orientation, &result);
	object_set_position_and_axes(object_index, &result.position, &result.forward, &result.up, 0, false);
}

// Makes all objects inactive and takes them out of the clusters before the structure is unloaded.
// @retail 0xb6c50
void objects_leave_structure_bsp()
{
	lights_disconnect_unattached();
	struct
	{
		s_object_view *object;
		s_object_table_cursor iterator;
	} iteration;
	iteration.iterator.signature = k_object_iterator_signature;
	iteration.iterator.type_mask = NONE;
	iteration.iterator.flags = 0;
	iteration.iterator.index = 0;
	iteration.iterator.object_index = NONE;
	iteration.object = (s_object_view *)object_advance_walk(&iteration.iterator);
	while (iteration.object)
	{
		long index = iteration.iterator.object_index;
		s_object_header_view *header = OBJECT_HEADER_GET(index);
		byte flags = OBJECT_HEADER_GET(index)->flags;
		if (flags & k_object_header_active)
		{
			s_object_view *current = OBJECT_GET(index);
			header->flags = flags & ~(k_object_header_active | k_object_header_late_update);
			if ((1 << header->type) & k_object_units_machines_crates_creatures_mask)
				havok_object_on_deactivation(index);
			if ((bool)current->is_on_garbage_list)
				--((s_object_list_view *)g_object_globals)->active_garbage_count;
		}
		if ((bool)iteration.object->is_in_clusters)
			object_remove_from_clusters(index);
		object_dispatch_structure_unloading(index);
		header->cluster_index = NONE;

		// Byte addresses preserve the reload of the iterator between stores.
		*(long *)((byte *)iteration.object + (long)offsetof(s_object_common_datum, leaf_index)) = NONE;
		*(short *)((byte *)iteration.object + (long)offsetof(s_object_common_datum, location.cluster_index)) = NONE;
		((s_object_common_datum *)iteration.object)->location.bsp_index = g_scenario_loaded_structure;
		iteration.object = (s_object_view *)object_advance_walk(&iteration.iterator);
	}
	((s_object_list_view *)g_object_globals)->structure_loaded = 0;
}

struct s_partition_location;
struct s_object_partition_record_ab
{
	short type;
	word flags;
	point3f center;
	real radius;
};
bool simulation_object_is_client_copy(long object_index);

// The partition tracks the clusters reached by the sphere unless the object spans the entire map.
// The first valid cluster triggers physics attachment for the object and its children.
// @retail 0xb8600
void __stdcall object_add_to_clusters(long object_index, long supplied_location)
{
	s_object_header_view *header = OBJECT_HEADER_GET(object_index);
	s_object_common_datum *object = (s_object_common_datum *)header->object;
	struct s_object_delete_inactive_flag
	{
		unsigned long : 17;
		unsigned long delete_when_inactive : 1;
	};
	bool unplaced = header->cluster_index == NONE;
	s_location local_location;
	s_location const *location = (s_location const *)supplied_location;

	// Try the sphere center first, then the object origin if the center falls outside the map.
	if (!location)
	{
		location_find_for_position(&local_location, &object->world_bounding_sphere_center);
		location = &local_location;
		// Read through the pointer. This matches the original's code.
		if (location->cluster_index == NONE)
			location_find_for_position(&local_location, &object->position);
	}
	if (*(short const *)((byte const *)location + (long)offsetof(s_location, cluster_index)) != NONE)
	{
		object->location = *location;
		header->cluster_index = object->location.cluster_index;
		object->object_flags &= ~k_object_outside_structure_flag;
	}
	else
		object->object_flags |= k_object_outside_structure_flag;

	// A full mask lets this object participate in every cluster.
	dword cluster_bits[k_game_cluster_mask_words];
	dword *bits = 0;
	if ((bool)((object->object_flags >> _object_all_clusters_bit) & 1))
	{
		long word_count = (((s_game_cluster_bsp *)g_loaded_level_section)->cluster_count + 31) >> 5;
		memset(cluster_bits, 0xff, word_count * sizeof(dword));
		bits = cluster_bits;
	}
	s_object_partition_record_ab record;
	object_build_cluster_record(object_index, &record);
	s_cluster_partition *partition = TEST_FIELD_BIT(((s_object_view *)object)->uses_colliding_partition) ?
		(s_cluster_partition *)&g_partition_colliding_storage :
		(s_cluster_partition *)&g_partition_noncolliding_storage;
	bool overflow;
	cluster_partition_add(bits, partition, object_index, &object->cluster_partition_index,
		&object->world_bounding_sphere_center, object->world_bounding_sphere_radius, (s_partition_location *)&object->location,
		sizeof(record), &record, &overflow);
	object->object_flags |= k_object_in_clusters_flag;
	header->flags |= k_object_header_in_clusters;
	object_relink_attached_lights(object_index, 0, k_add_attached_lights, 0, false);

	// Leave deletion of a client copy to its host.
	if (object_is_in_clusters(object_index, g_current_game->active_clusters))
		object_make_active(object_index);
	else if (TEST_FIELD_BIT(((s_object_delete_inactive_flag *)&object->object_flags)->delete_when_inactive) &&
		!simulation_object_is_client_copy(object_index))
		object_request_deletion(object_index);
	else
		object_make_inactive(object_index);
	if (unplaced && header->cluster_index != NONE)
	{
		havok_memory_relieve_pressure();
		havok_object_attach_recursive(object_index, object_index);
		havok_recover_pending_islands();
		havok_memory_relieve_pressure();
	}
}

// One slot per tag entry keeps the attachment indices stable, even for a missing tag.
// Beams, lens flares and liquids share a kind and get no instance here.
// @retail 0xbeca0
void __stdcall object_start_attachments(long object_index)
{
	s_object_common_datum *object = (s_object_common_datum *)OBJECT_GET(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	if (definition->attachments.count > 0)
	{
		s_object_attachment_slot *attachments = (s_object_attachment_slot *)((byte *)object + object->attachments_offset);
		for (long i = 0; i < definition->attachments.count; ++i)
		{
			s_attachment_definition *entry = &((s_attachment_definition *)definition->attachments.address)[i];
			short kind = NONE;
			long index = kind;
			long tag = entry->tag_index;
			if (tag != NONE)
			{
				switch (entry->group)
				{

				case _tag_code_sprite_beam:
				case _tag_code_lens_flare:
				case _tag_code_liquid:
					kind = _attachment_beam_flare_or_liquid;
					break;

				case _tag_code_effect:
					kind = _attachment_effect;
					break;

				case _tag_code_contrail:
					kind = _attachment_contrail;
					break;

				case _tag_code_looping_sound:
					kind = _attachment_looping_sound;
					break;

				case _tag_code_light:
					kind = _attachment_light;
					break;
				}
			}
			switch (kind)
			{
			case _attachment_light:
				index = light_create_for_attachment(tag, object_index, (short)i, entry->function_name, entry->tint_index);
				if (index != NONE)
					object->object_flags |= k_object_has_attached_light;
				break;
			case _attachment_looping_sound:
				index = looping_sound_new_attached(tag, object_index, (short)i, entry->function_name);
				if (index != NONE)
					object->object_flags |= k_object_has_looping_sound;
				break;
			case _attachment_effect:
				index = effect_new_as_object_attachment(object_index, tag, entry->function_name,
					entry->second_function_name, entry->tint_index);
				break;

			case _attachment_contrail:
				index = contrail_create_for_attachment(object_index, (short)i, tag);
				break;
			}
			attachments[i].kind = (byte)kind;
			attachments[i].index = index;
		}
	}
}

// Adds parentless objects to the new structure's clusters unless their placement is hidden.
// Restores baked lighting and reconnects unattached lights after notifying the objects.
// @retail 0xb6bb0
void objects_enter_structure_bsp()
{
	((s_object_list_view *)g_object_globals)->structure_loaded = 1;
	struct
	{
		s_object_view *object;
		s_object_table_cursor iterator;
	} iteration;
	iteration.iterator.signature = k_object_iterator_signature;
	iteration.iterator.type_mask = NONE;
	iteration.iterator.flags = 0;
	iteration.iterator.index = 0;
	iteration.iterator.object_index = NONE;
	iteration.object = (s_object_view *)object_advance_walk(&iteration.iterator);
	while (iteration.object)
	{
		long index = iteration.iterator.object_index;
		if (iteration.object->parent_index == NONE && !((bool)iteration.object->is_placement_hidden))
		{
			s_location location;
			object_find_location(index, &location);
			object_add_to_clusters(index, (long)&location);
		}
		object_dispatch_structure_loaded(index);
		iteration.object = (s_object_view *)object_advance_walk(&iteration.iterator);
	}
	objects_match_baked_lighting();
	lights_connect_unattached();
}

__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up);

// Moves and turns the object so its marker matches the target position and orientation.
// @retail 0xb92d0
void object_move_by_marker(long object_index, s_object_marker const *marker, transform4x3f const *target)
{
	s_object_common_datum *object = (s_object_common_datum *)OBJECT_GET(object_index);
	transform4x3f local, inverse;
	matrix4x3_from_position_and_axes(&local, &object->position, &object->forward,
		&object->up);
	matrix4x3_invert(&local, &inverse);
	matrix4x3_concatenate(&inverse, &marker->matrix, &inverse);
	matrix4x3_invert(&inverse, &inverse);
	matrix4x3_concatenate(target, &inverse, &local);
	vector3f forward = local.forward, up = local.up;
	object_fix_orientation_vectors(object_index, &forward, &up);
	object_set_placement(object_index, &local.position, &forward, &up, 0, true, true, false, false);
}

// Only the first two fields of the simulation creation data are needed here.
struct s_entity_info
{
	long placement_index;
	long definition_index;
};
bool simulation_object_can_create_here(s_object_placement_data *placement);
void __stdcall simulation_object_create_entities(long index);
void simulation_object_delete_keep_entity(long index);

// Creates the object of a scenario placement, unless its name is in use, and replicates it.
// @retail 0xbf0f0
long object_create_from_scenario(s_scenario_object_placement const *datum, long type, long placement_index,
	s_scenario_block *palette, bool test_placement, bool enabled)
{
	long result = NONE;
	short name_index;
	byte creation[sizeof(s_object_placement_data)];
	s_scenario_object_placement const *placement = datum;
	if (placement->palette_index == NONE)
		goto done;
	name_index = placement->name_index;
	if (name_index != NONE && name_index >= 0 && name_index < k_scenario_object_name_count &&
		g_object_indices_by_name[name_index] != NONE)
		goto done;
	if (!object_placement_build_from_scenario(palette, type, placement_index, datum, enabled, (s_object_placement_data *)creation))
		goto done;
	if (test_placement && !simulation_object_can_create_here((s_object_placement_data *)creation))
		goto done;
	result = object_new_from_placement(creation);
	if (result != NONE)
	{
		object_dispatch_place(result, (long)datum);
		if (placement->name_index != NONE)
			object_claim_scenario_name(result, placement->name_index);
		simulation_object_create_entities(result);
	}
done:
	return result;
}

/* Creates the scenario object that a name refers to and returns its index, or NONE when the name has no
   placement or its object exists already. With force, an existing object first loses the name and gets a new
   identifier, so that a second one can be made. The definition is read twice to match the original's code. */
// @retail 0xbb670
long __stdcall object_create_by_scenario_name(short name_index, bool force)
{
	long existing = name_index >= 0 && name_index < k_scenario_object_name_count ? g_object_indices_by_name[name_index] : NONE;
	long result = NONE;
	if (force && existing != NONE)
	{
		s_object_header_view *header = OBJECT_HEADER_GET(existing);
		s_object_common_datum *object = (s_object_common_datum *)header->object;
		long type = header->type;
		object_release_scenario_name(existing);
		object->scenario_placement_index = NONE;
		((s_object_list_view *)g_object_globals)->last_identifier += 1;
		object->object_type = (byte)type;

		// The byte store preserves the reload of the identifier counter below.
		((byte *)object)[offsetof(s_object_common_datum, placement_source)] = _placement_source_created_in_game;
		object->origin_bsp_index = NONE;
		object->identifier = ((s_object_list_view *)g_object_globals)->last_identifier;
		object->bsp_policy = 0;
	}
	else if (existing != NONE)
		return result;
	s_loaded_scenario *scenario = g_scenario;
	s_object_name_entry *name = (s_object_name_entry *)(scenario->object_names + name_index * (long)sizeof(s_object_name_entry));
	short placement_index = name->placement_index;
	if (placement_index != NONE)
	{
		long type = name->type;
		long palette_offset = g_object_type_definition_table[type]->scenario_palette_offset;
		s_object_type_definition *definition = g_object_type_definition_table[name->type];
		long placement_size = definition->scenario_datum_size;
		long placement_offset = definition->scenario_datums_offset;
		byte *placements = ((s_scenario_block *)((byte *)scenario + placement_offset))->elements;
		byte *datum = placements + placement_index * placement_size;
		result = object_create_from_scenario((s_scenario_object_placement *)datum,
			type, placement_index, (s_scenario_block *)((byte *)scenario + palette_offset), true, false);
	}
	return result;
}

// Deletes the object with the placement's identifier before checking the palette, keeping its entity.
// Creates a replacement only if the palette entry matches the received definition.
// @retail 0xa73b0
long __stdcall simulation_object_create_from_scenario(s_entity_info *info)
{
	long type = TAG_DATA(s_object_definition, info->definition_index)->object_type;
	s_object_type_definition *definition = g_object_type_definition_table[type];
	long result = NONE;
	if (definition->scenario_datums_offset != NONE && definition->scenario_palette_offset != NONE)
	{
		byte *scenario = (byte *)g_scenario;
		s_scenario_block *placements = (s_scenario_block *)(scenario + g_object_type_definition_table[type]->scenario_datums_offset);
		long stride = g_object_type_definition_table[type]->scenario_datum_size;
		long const &index = info->placement_index;
		long clamped = index < 0 ? 0 : index > placements->count - 1 ? placements->count - 1 : index;
		if (clamped == index)
		{
			s_scenario_object_placement *datum = (s_scenario_object_placement *)(placements->elements + index * stride);
			long old_object = object_find_by_identifier(&datum->unique_id);
			if (old_object != NONE)
				simulation_object_delete_keep_entity(old_object);
			definition = g_object_type_definition_table[type];
			s_scenario_block *palette = (s_scenario_block *)(scenario + definition->scenario_palette_offset);
			short palette_index = datum->palette_index;
			if (palette_index != NONE)
			{
				clamped = palette_index < 0 ? 0 : palette_index > palette->count - 1 ? palette->count - 1 : palette_index;
				if (clamped == palette_index)
				{
					if (((s_scenario_palette_entry *)palette->elements)[palette_index].tag_index == info->definition_index)
					{
						long placement_index = info->placement_index;
						result = object_create_from_scenario(datum, type, placement_index, palette, false, false);
					}
				}
			}
		}
	}
	return result;
}

// Copies position, orientation and velocity from the rigid body of an object, and notes whether it rests. An
// object without active physics inherits its parent's rest flag or rests if it has no parent.
// @retail 0xbc5e0
void __stdcall object_copy_physics_motion(long index)
{
	s_object_view *object = OBJECT_GET(index);
	bool at_rest;
	if (TEST_FIELD_BIT(object->physics_active))
	{
		s_havok_component *component = havok_component_get(object->havok_component_index);
		bool active = havok_component_any_rigid_body_active(component);
		if (!active)
		{
			if (!TEST_FIELD_BIT(object->physics_at_rest))
				goto motion_done;
		}
		else
			component->flags &= ~k_component_normalize_axes;

		// A point-tracked or immovable object contributes no velocity here.
		if (component->rigid_bodies.size > 0)
		{
			if (!TEST_FIELD_BIT(component->is_point_tracked) && havok_component_main_rigid_body_movable(component))
			{
				transform4x3f matrix;
				havok_component_object_matrix_get(component, &matrix);
				vector3f *forward = &matrix.forward, *up = &matrix.up;
				if (TEST_FIELD_BIT(component->is_rotation_locked))
					up = forward = 0;
				else
					object_fix_orientation_vectors(index, forward, up);
				object_set_placement(index, &matrix.position, forward, up, 0, false, false, false, true);
				if (active)
				{
					vector3f linear, angular;
					vector3f *angular_pointer = 0;
					havok_component_rigid_body_linear_velocity_get(component, 0, &linear);
					if (!TEST_FIELD_BIT(component->is_rotation_locked))
					{
						havok_component_rigid_body_angular_velocity_get(component, 0, &angular);
						angular_pointer = &angular;
					}
					object_store_velocities(index, &linear, angular_pointer, false);
				}
				else
					object_store_velocities(index, g_real_math_zero_vector3d, g_real_math_zero_vector3d, false);
			}
			else
				object_store_velocities(index, g_real_math_zero_vector3d, g_real_math_zero_vector3d, false);
		}
	motion_done:
		at_rest = !active;

		// Leave collision damage pending on distributed clients.
		if (g_current_game->simulation_mode != _simulation_distributed_client && TEST_FIELD_BIT(object->has_pending_collision_damage))
		{
			havok_component_apply_collision_damage(object->havok_component_index);
			((s_object_common_datum *)object)->motion_state_flags &= ~k_motion_pending_collision_damage;
		}
	}
	else
	{
		long parent = object->parent_index;
		at_rest = parent != NONE ?
			TEST_FIELD_BIT(OBJECT_GET(parent)->physics_at_rest) : true;
	}
	word *flags = &object->rigid_body_flags;
	if (at_rest)
		*flags |= k_object_physics_at_rest;
	else
		*flags &= ~k_object_physics_at_rest;
}

PRIVATE __forceinline void object_attachment_point(transform4x3f const *matrix, point3f const *point, point3f *result)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	real scale = matrix->scale;
	if (scale != 1.0f)
	{
		x *= scale;
		y *= scale;
		z *= scale;
	}
	result->x = matrix->forward.i * x + matrix->left.i * y + matrix->up.i * z + matrix->position.x;
	result->y = matrix->forward.j * x + matrix->left.j * y + matrix->up.j * z + matrix->position.y;
	result->z = matrix->forward.k * x + matrix->left.k * y + matrix->up.k * z + matrix->position.z;
}

// Attaches an object to a node of a parent, keeping its place in the world. It does nothing if the object has
// a parent already, is held by another unit, or would become its own ancestor.
// @retail 0xb93b0
void __stdcall object_link_to_parent_node(long parent_index, long child_index, short node)
{
	s_record_pool *pool = g_object_headers;
	long offset = (child_index & 0xffff) * (long)sizeof(s_object_header_datum);
	s_object_common_datum *object = ((s_object_header_datum *)(pool->data + offset))->object;

	// Reject an existing attachment, an item carried elsewhere or a cycle in the parent chain.
	bool allowed = true;
	if (object->parent_index != NONE)
		allowed = false;
	else if (object->next_sibling_index != NONE)
		allowed = false;
	if (((1 << object->object_type) & k_object_item_mask) && (((s_object_view *)object)->item_flags & k_item_carried_flag) &&
		((s_object_view *)object)->unit_index != parent_index)
		allowed = false;
	for (long ancestor = parent_index; ancestor != NONE;
		ancestor = ((s_object_header_datum *)pool->data)[ancestor & 0xffff].object->parent_index)
		if (ancestor == child_index)
			return;
	if (allowed)
	{
		s_object_header_view *header = (s_object_header_view *)(pool->data + offset);
		s_object_common_datum *parent = ((s_object_header_datum *)pool->data)[parent_index & 0xffff].object;
		bool needs_late_update = (bool)((header->flags >> _object_header_late_update_bit) & 1);
		if ((bool)((object->object_flags >> _object_placement_hidden_bit) & 1))
		{
			dword_flag_set(&object->object_flags, _object_placement_hidden_bit, false);
			if (!(bool)((object->object_flags >> _object_in_clusters_bit) & 1) && g_object_globals &&
				((s_object_list_view *)g_object_globals)->structure_loaded)
				object_add_to_clusters(child_index, 0);
		}

		// The parent will now supply cluster membership and physics.
		object_make_inactive(child_index);
		if ((bool)((object->object_flags >> _object_in_clusters_bit) & 1))
			object_remove_from_clusters(child_index);
		if ((bool)((object->rigid_body_flags >> _object_physics_active_bit) & 1) && !((1 << header->type) & k_object_machine_flag))
			object_physics_remove_from_world(child_index);
		transform4x3f const *parent_matrices = object_attachment_node_transforms((byte const *)OBJECT_GET(parent_index));

		// Insert the child at the head of the sibling list.
		object->parent_index = parent_index;
		short node_index = node;
		// Keep the node store unsigned and one byte wide.
		((byte *)object)[offsetof(s_object_common_datum, attached_node_index)] = (byte)node_index;
		((s_object_common_datum *)OBJECT_GET(child_index))->next_sibling_index = parent->first_child_index;
		parent->first_child_index = child_index;
		header->flags |= k_object_header_has_parent;
		object->leaf_index = NONE;
		object->location.cluster_index = NONE;
		object->location.bsp_index = g_scenario_loaded_structure;

		// Keep the world pose by expressing it relative to the chosen parent node.
		transform4x3f inverse;
		matrix4x3_invert(&parent_matrices[node_index], &inverse);
		point3f position;
		vector3f forward, up;
		object_attachment_point(&inverse, &object->position, &position);
		matrix_transform_vector(&inverse, &object->forward, &forward);
		matrix_transform_vector(&inverse, &object->up, &up);
		object_fix_orientation_vectors(child_index, &forward, &up);
		object_set_placement(child_index, &position, &forward, &up, 0, true, true, false, false);
		object_set_physics_at_rest(child_index, true);
		if (object_root_is_in_clusters(parent_index))
			object_relink_attached_lights(child_index, 0, k_add_attached_lights, 0, false);
		object_refresh_nodes_and_bounds(child_index);
		header->flags |= k_object_header_attached_this_tick;

		// The root must take over any pending late update from the child.
		long root = object_get_root(child_index);
		s_object_header_view *root_header = OBJECT_HEADER_GET(root);
		if (!(root_header->flags & k_object_header_active) && root_header->cluster_index != NONE &&
			bit_vector_test(g_current_game->active_clusters, OBJECT_HEADER_GET(root)->cluster_index))
			object_make_active(root);
		if (needs_late_update && !(root_header->flags & k_object_header_late_update))
			object_request_late_update(root);
		object_wake_with_parents(parent_index);
		object_wake_with_parents(child_index);
		if (object->havok_component_index == NONE)
		{
			havok_memory_relieve_pressure();
			havok_object_attach_recursive(child_index, child_index);
			havok_recover_pending_islands();
			havok_memory_relieve_pressure();
		}
	}
}

// Attaches an object to a parent so that its marker meets the marker of the parent. Without a name for the
// object's own marker, its origin goes there.
// @retail 0xb8ee0
void __stdcall object_attach_by_markers(long parent_index, long parent_marker_name, long child_index, long child_marker_name)
{
	s_object_common_datum *object = (s_object_common_datum *)OBJECT_GET(child_index);
	object_make_inactive(child_index);
	if ((bool)((object->object_flags >> _object_in_clusters_bit) & 1))
		object_remove_from_clusters(child_index);
	s_object_marker parent_marker, attachment_marker;
	object_find_markers(parent_index, parent_marker_name, &parent_marker, 1, false);
	object_find_markers(child_index, child_marker_name, &attachment_marker, 1, false);
	if (child_marker_name != NONE && child_marker_name != 0)
		object_move_by_marker(child_index, &attachment_marker, &parent_marker.matrix);
	else
	{
		transform4x3f inverse;
		matrix4x3_invert(&attachment_marker.node_matrix, &inverse);
		point3f position;
		vector3f forward, up;
		object_attachment_point(&inverse, &parent_marker.matrix.position, &position);
		matrix_transform_vector(&inverse, &parent_marker.matrix.forward, &forward);
		matrix_transform_vector(&inverse, &parent_marker.matrix.up, &up);
		object_fix_orientation_vectors(child_index, &forward, &up);
		object_set_placement(child_index, &position, &forward, &up, 0, true, true, false, false);
	}
	object_link_to_parent_node(parent_index, child_index, (short)parent_marker.node_index);
}

// Creates the children listed by the model variant and attaches them at their markers.
// Detaching a child clears its variant flag.
// @retail 0xbe760
void __stdcall object_create_variant_objects(long index)
{
	s_object_common_datum *object = (s_object_common_datum *)OBJECT_GET(index);
	signed char variant_index = (signed char)object->variant_index;
	if (variant_index == NONE)
		return;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	s_model_tag_view *model = TAG_DATA(s_model_tag_view, definition->model_tag_index);
	s_model_variant *variant = (s_model_variant *)((byte *)model->variants +
		variant_index * (long)sizeof(s_model_variant));
	for (long i = 0; i < variant->child_count; ++i)
	{
		s_model_variant_child *attachment = &variant->children[i];
		long tag = attachment->child_tag_index;
		if (tag == NONE)
			continue;

		// Keep the owner reads separate when reloading the parent for each child.
		object = (s_object_common_datum *)OBJECT_GET(index);
		s_effect_owner owner;
		owner.object_index = *(long *)((byte *)object + (long)offsetof(s_object_common_datum, owner_object_index));
		owner.player_index = *(long *)((byte *)object + (long)offsetof(s_object_common_datum, credited_player_index));
		owner.team = *(short *)((byte *)object + (long)offsetof(s_object_common_datum, owner_team));
		byte creation[sizeof(s_object_placement_data)];
		object_placement_set_defaults(creation, tag, index, &owner);
		object_get_world_position(index, &((s_object_placement_data *)creation)->position);
		long child = object_new_from_placement(creation);
		if (child != NONE)
		{
			s_object_common_datum *child_object = (s_object_common_datum *)OBJECT_GET(child);
			object_attach_by_markers(index, attachment->name, child, attachment->child_marker_name);
			child_object->object_flags |= k_object_variant_child_flag;
		}
	}
}
