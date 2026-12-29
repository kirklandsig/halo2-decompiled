// @flags /O2 /arch:SSE /Gr
// Creates an object from its placement and adds it to the map and the physics world.
// Start at object_new_from_placement. It allocates the object and its extra blocks, then calls the
// object's types to finish setting it up. The failure paths at the end undo creation and free the object.

#include "object_kinds.h"
#include "object_placement_data.h"
#include "base_definitions.h"
#include "biped_platform_contact.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "object_queries.h"
#include "animation_state.h"
#include "effects.h"
#include "bit_vector.h"
#include "placement_identifier.h"
#include <string.h>
#include "tag_links.h"

#include "object_creation.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"
#include "object_deletion.h"
#include "physlib_memory_pools.h"
#include "object_type_linking.h"
#include "object_baked_lighting.h"
#include "object_dispatch_sse.h"
#include "object_regions.h"
#include "object_base_type.h"
#include "object_transforms.h"
#include "visibility_slots.h"
#include "object_carrier_list.h"
#include "game_physlib_world.h"
#include "damage.h"
#include "record_pool.h"
#include "object_dispatch.h"
#include "object_lifecycle.h"
#include "port_differences.h"
#include "drawn_node_count.h"

enum
{
	_placement_source_unset = 0xff,

	_object_animation_initialized_bit = 11,
	_object_has_lightmap_models_bit = 31,

	k_object_initial_awake_ticks = 6,
	k_object_damage_timer_unset = 0xff,
	k_empty_attachment_byte = 0xff, // Both the attachment kind and its index start at NONE.
	k_minimum_node_count = 1,
	k_minimum_region_count = 1,
	k_object_byte_alignment_bits = 0,
	k_object_orientation_alignment_bits = 4,
	k_object_skip_orientations_mask = k_object_projectile_flag | k_object_scenery_flag |
		k_object_device_mask | k_object_sound_scenery_flag,
	k_device_keep_orientations = 4
};

// Device fields follow the common definition in a device tag.
struct s_device_orientation_definition
{
	s_object_definition object;
	byte flags_low;
};
CHECK_OFFSET(s_device_orientation_definition, flags_low, 0xbc);
CHECK_OFFSET(s_object_definition, tint_sets.count, 0xac);
CHECK_OFFSET(s_object_common_datum, previous_orientations_size, 0x10c);
CHECK_OFFSET(s_object_common_datum, animation_state_size, 0x128);
CHECK_SIZE(s_animation_node_orientation, 0x20);
CHECK_SIZE(s_animation_state, 0x90);
CHECK_SIZE(transform4x3f, 0x34);
CHECK_SIZE(color3f, 0xc);

#define OBJECT_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])

// These macros reach fields through byte addresses to keep each load and store as the original has it.
// LAST_OBJECT_IDENTIFIER is read again after it is raised. OBJECT_SHORT keeps the two placement stores separate.
// The DEFINITION macros load only the low word of a count and the low byte of the type.
// Reading the tag through its aligned type widens those loads.
#define LAST_OBJECT_IDENTIFIER (*(long *)((byte *)g_object_globals + (long)offsetof(s_object_globals, last_identifier)))
#define OBJECT_SHORT(object, field) (*(short *)((byte *)(object) + (long)offsetof(s_object_common_datum, field)))
#define DEFINITION_COUNT_LOW(definition, block) (*(word *)((byte *)(definition) + (long)offsetof(s_object_definition, block.count)))
#define DEFINITION_TYPE_LOW(definition) (((byte *)(definition))[offsetof(s_object_definition, object_type_low)])

#define TEST_BIT(flags, bit) ((bool)(((flags) >> (bit)) & 1))

// Sets or clears one bit in a single dword. The bit vector setter also selects a dword.
static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Creates an object from its placement and returns its index, or NONE on failure.
// Creation can change the placement and fill in its location. If the object stays inactive,
// the placement rules can cause this function to request deletion before returning its index.
// @retail 0xb7b40
long __stdcall object_new_from_placement(void *creation)
{
	s_object_placement_data *placement = (s_object_placement_data *)creation;
	long result = NONE;
	bool out_of_memory = false;

	// Give the type a chance to change or cancel the placement before allocating anything.
	if (!(placement->flags & k_placement_skip_adjustment_flag) && placement->tag_index != NONE)
		object_dispatch_adjust_placement((long *)placement);
	if (placement->tag_index != NONE)
	{
		s_object_definition *definition =
			(s_object_definition *)g_tag_instances[placement->tag_index & k_tag_index_mask].bytes;
		short type = definition->object_type;
		s_object_type_definition *object_type = g_object_type_definition_table[type];
		s_model_tag_view *model = NULL;
		long model_index = definition->model_tag_index;
		if (model_index != NONE)
			model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;

		// Make room for types that can put pressure on the physics pools.
		if ((1 << type) & k_object_units_machines_crates_creatures_mask)
			physlib_memory_relieve_pressure();
		result = object_allocate(object_type->datum_size);
		if (result != NONE)
		{
			s_object_header_datum *header = OBJECT_HEADER_GET(result);
			s_object_common_datum *object = OBJECT_DATUM_AT(result);
			bool has_animation_state = false;

			// Defer the first regular update until a tick ends with the object active and awake.
			header->flags |= (long)k_object_header_deferred;
			header->type = definition->object_type_low;
			object->definition_index = placement->tag_index;
			// This pointer starts at the unique ID so the following stores reach the type, source and origin BSP
			// (the level section of the placement) through the same base as in the original.
			s_placement_identifier *identifier = &object->placement_identifier;

			// Only a placement without a source needs a new identifier.
			if (placement->source == _placement_source_unset)
			{
				/* The type is read before the counter changes to match the original's code. */
				long identifier_type = definition->object_type;
				LAST_OBJECT_IDENTIFIER += 1;
				identifier->type = (char)identifier_type;
				identifier->source = _placement_source_created_in_game;
				identifier->origin_bsp = NONE;
				identifier->unique_id = LAST_OBJECT_IDENTIFIER;
				object->scenario_placement_index = NONE;
				object->bsp_index = (byte)g_scenario_loaded_structure;
			}
			else
			{
				object->unique_id = placement->unique_id;
				object->origin_bsp_type_source = placement->origin_bsp_type_source;
				OBJECT_SHORT(object, scenario_placement_index) = placement->scenario_placement_index_low;
				object->bsp_index = (byte)OBJECT_SHORT(object, origin_bsp_index);
			}

			// Copy the transform and select the spatial partition from the collision model.
			object->position = placement->position;
			object->forward = placement->forward;
			object->up = placement->up;
			object->linear_velocity = placement->linear_velocity;
			object->angular_velocity = placement->angular_velocity;
			object->scale = placement->scale;
			flags_set_bit(&object->object_flags, _object_is_mirrored_bit, TEST_BIT(placement->flags, _placement_mirrored_bit));
			flags_set_bit(&object->object_flags, _object_is_collidable_bit,
				model && model->collision_model_index != NONE);
			long lightmap_render_index;
			long lightmap_collision_index;
			flags_set_bit(&object->object_flags, _object_has_lightmap_models_bit,
				object_get_lightmap_models(result, &lightmap_render_index, &lightmap_collision_index));

			// Start outside the map and unattached to any other object.
			header->cluster_index = NONE;
			object->leaf_index = NONE;
			object->location.cluster_index = NONE;
			object->location.bsp_index = g_scenario_loaded_structure;
			object->cluster_partition_index = NONE;
			object->bsp_policy = placement->bsp_policy;
			object->parent_index = NONE;
			object->next_sibling_index = NONE;
			object->first_child_index = NONE;
			object->name_index = NONE;
			object->map_item_index = NONE;
			object->shield_damage_ticks = k_object_damage_timer_unset;
			object->body_damage_ticks = k_object_damage_timer_unset;
			if (definition->flags_low & k_definition_shadow_disabled)
				object->object_flags |= k_object_shadow_disabled;
			object_hide_or_show(result, false);

			// Keep the owner for damage attribution and carry over the placement's physics state.
			object->owner_team = placement->owner.team;
			object->credited_player_index = placement->owner.player_index;
			object->owner_object_index = placement->owner.object_index;
			object->variant_index = NONE;
			object->lighting_cache_index = NONE;
			object->baked_lighting_index = NONE;
			object->rigid_body_flags = 0;
			word_flags_set(&object->rigid_body_flags, _object_physics_at_rest_bit,
				TEST_BIT(placement->flags, _placement_at_rest_bit));
			object->physlib_component_index = NONE;
			object->replication_entity_index = NONE;
			object->smoothing_flags = 0;
			object->broken_constraint_mask = placement->broken_constraint_mask;
			object->loosened_constraint_mask = placement->loosened_constraint_mask;

			// After map startup, keep animated objects awake briefly unless they are machines.
			// Clear the countdown below if the object has no animation state.
			if (!((1 << header->type) & k_object_machine_flag) && g_game_time_globals->game_time >= k_object_initial_awake_ticks)
				object->awake_ticks = k_object_initial_awake_ticks;
			else
				object->awake_ticks = 0;

			// Reserve space for at least one node and one region, even without a model.
			long node_count = k_minimum_node_count;
			long region_count = k_minimum_region_count;
			long damage_region_count = 0;
			bool needs_orientations = false;
			if (model)
			{
				if (model->node_count >= k_minimum_node_count)
					node_count = model->node_count;
				// What is drawn can have more nodes than the model says. The console writes them over the rest of the object.
				PORT_ONLY(node_count = node_count_with_drawn_nodes(model, node_count);)
				if (model->region_count >= k_minimum_region_count)
					region_count = model->region_count;
				if (model->damage_info_count > 0)
					damage_region_count = model->damage_info->region_count;
				if (model->animation_graph_index != NONE)
				{
					// Test the graph before allocating a pose. Some devices opt in to storing orientations.
					s_animation_state trial_state;
					if (trial_state.initialize(model->animation_graph_index, definition->model_tag_index, true))
					{
						has_animation_state = true;
						needs_orientations = !((1 << DEFINITION_TYPE_LOW(definition)) & k_object_skip_orientations_mask);
						if (((1 << definition->object_type_low) & k_object_device_mask) &&
							(((s_device_orientation_definition *)
								g_tag_instances[placement->tag_index & k_tag_index_mask].bytes)->flags_low &
								k_device_keep_orientations))
							needs_orientations = true;
					}
					trial_state.channels_clear_partial();
				}
			}

			// The common datum records a size and offset for each block. The tag counts
			// here are read as unsigned low words. Both orientation arrays need 16-byte alignment.
			bool has_creation_capacity = object_memory_append(result, (long)offsetof(s_object_common_datum, attachments_size),
				(word)(DEFINITION_COUNT_LOW(definition, attachments) * (long)sizeof(s_object_attachment_slot)),
				k_object_byte_alignment_bits) &&
				object_memory_append(result, (long)offsetof(s_object_common_datum, region_states_size),
					damage_region_count * (long)sizeof(s_object_region_state), k_object_byte_alignment_bits) &&
				object_memory_append(result, (long)offsetof(s_object_common_datum, change_colors_size),
					(word)(DEFINITION_COUNT_LOW(definition, tint_sets) * (k_object_tint_array_count * (long)sizeof(color3f))),
					k_object_byte_alignment_bits) &&
				object_memory_append(result, (long)offsetof(s_object_common_datum, node_matrices_size),
					node_count * (long)sizeof(transform4x3f), k_object_byte_alignment_bits) &&
				object_memory_append(result, (long)offsetof(s_object_common_datum, region_permutations_size),
					region_count * k_region_permutation_bytes, k_object_byte_alignment_bits) &&
				object_memory_append(result, (long)offsetof(s_object_common_datum, orientations_size),
					needs_orientations ? node_count * (long)sizeof(s_animation_node_orientation) : 0,
					k_object_orientation_alignment_bits) &&
				// Save a second pose to blend from when the animation changes.
				object_memory_append(result, (long)offsetof(s_object_common_datum, previous_orientations_size),
					needs_orientations ? node_count * (long)sizeof(s_animation_node_orientation) : 0,
					k_object_orientation_alignment_bits) &&
				object_memory_append(result, (long)offsetof(s_object_common_datum, animation_state_size),
					has_animation_state ? (long)sizeof(s_animation_state) : 0, k_object_byte_alignment_bits) &&
				// Some types also need room in the physics component pool.
				physlib_object_type_can_have_component(placement->tag_index);
			if (!has_creation_capacity)
				out_of_memory = true;

			// Appending blocks can move the object. Initialize the animation after the move.
			object = OBJECT_DATUM_AT(result);
			if (has_creation_capacity)
			{
				if (has_animation_state)
				{
					s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
					state->reset();
					flags_set_bit(&object->object_flags, _object_animation_initialized_bit,
						state->initialize(model->animation_graph_index, definition->model_tag_index, true));
				}
				else
					object->awake_ticks = 0;
				if (definition->attachments.count > 0)
					memset((byte *)object + object->attachments_offset, k_empty_attachment_byte,
						(object->attachments_size / sizeof(s_object_attachment_slot)) * (long)sizeof(s_object_attachment_slot));

				// Type callbacks may grow the object again.
				bool type_created = object_dispatch_create(result, (long)placement, (long)&out_of_memory) != 0;
				object = OBJECT_DATUM_AT(result);
				if (type_created)
				{
					// Let the object enter the clusters before enforcing the placement's deletion policy.
					bool delete_on_deactivation = TEST_BIT(object->object_flags, _object_delete_on_deactivation_bit);
					if ((placement->flags & k_placement_prevent_inactive_deletion_flag) || (placement->flags & k_placement_allow_no_cluster_flag))
						flags_set_bit(&object->object_flags, _object_delete_on_deactivation_bit, false);

					// Choose the appearance and vitality before computing the initial bounds.
					object_set_variant(result, (string_handle)placement->model_variant_override);
					object_choose_permutations(result, placement->hidden_region_mask);
					object_choose_tint_colors(result, placement->tint_mask, placement->tint_colors);
					object_set_vitality_limits(result, NULL, NULL);
					object_update_tint_colors(result);
					object->emblem_settings = placement->emblem_settings;
					if (OBJECT_DATUM_AT(result)->animation_state_offset != NONE)
						object_cancel_pose_blend(result);
					object_refresh_nodes_and_bounds(result);

					// Use the supplied location when possible, otherwise find the cluster from the bounds.
					if (g_object_globals && g_object_globals->structure_loaded)
					{
						if (!placement->has_location)
							placement->has_location = object_find_location(result, &placement->location);
						object_add_to_clusters(result, placement->has_location ? (long)&placement->location : 0);
					}

					// Add the finished pose to physics before starting widgets and effects.
					// Widgets are antennas, cloth and liquids attached to the object.
					object_adjust_node_matrices(result);
					object_wake_with_parents(result);
					word_flags_set(&object->rigid_body_flags, _was_carried_by_platform_bit,
						TEST_BIT(placement->flags, _placement_was_carried_bit));
					object_physics_add_to_world(result);
					object_widgets_and_attachments_new(result);
					object_dispatch_finish_creation(result);
					long creation_effect_index = definition->creation_effect.tag_index;
					if (creation_effect_index != NONE)
						effect_start_at_object_position(creation_effect_index, &placement->owner, result, 0.0f, 0.0f, 0, 0);
					visibility_slots_release_light_and_sky_flares(result);
					flags_set_bit(&object->object_flags, _object_delete_on_deactivation_bit, delete_on_deactivation);
					object_carrier_list_insert(result);

					// The no-cluster exception ends as soon as the object has a cluster.
					if (TEST_BIT(object->object_flags, _object_delete_on_deactivation_bit) &&
						!(header->flags & k_object_header_active) && (byte)objects_are_connected_to_map() &&
						!(placement->flags & k_placement_prevent_inactive_deletion_flag) &&
						(!(placement->flags & k_placement_allow_no_cluster_flag) || object->location.cluster_index != NONE))
						object_request_deletion(result);
					goto done;
				}

				// Unwind type creation before freeing the object memory.
				object_dispatch_remove(result);
			}
			object_free(result);
			result = NONE;
		}
	}
done:
	return result;
}
