// @flags /O2 /Gr
/* How the AI gives an actor control of a unit or swarm, assigns its squad and team and checks its weapons.
   It also samples motion, predicts where shots start and resets controls when AI is disabled.
   Actors in a group (clump) share records of known objects (props).
   These functions also detach actors and clear references to props, objects and places that are gone.
   A structure BSP is one loadable section of the level.
   ai_object_get gives a partial view. The casts to s_unit_record expose the offhand slot, actor and team.
   Start at actor_initialize_unit_controller and actor_create_with_swarm_support, at the end. */

#include "object_kinds.h"
#include "prop_tracking_samples.h"
#include "string_handles.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "ai_assault.h"
#include "ai_joint_behaviors.h"
#include "unit_control_input.h"
#include "unit_record.h"
#include "squads.h"
#include "props.h"
#include "ai_actor.h"
#include "ai_object_iterators.h"
#include "object_markers.h"
#include "object_queries.h"
#include "ai_actor_traversal.h"
#include "ai_clumps.h"
#include <string.h>
#include <limits.h>

#include "actor_unit_management.h"
#include "actor_movement.h"
#include "simulation_entity_create.h"
#include "unit_weapon_queries.h"
#include "unit_object_type.h"
#include "creature_object_type.h"
#include "units.h"
#include "character_tag_accessors.h"
#include "actor_props.h"
#include "swarm.h"
#include "actor_path_movement.h"
#include "ai_clump_iterators.h"
#include "actor_state_and_controls.h"
#include "squad_management.h"
#include "dynamic_firing_points.h"
#include "command_scripts.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "actor_location_and_unit_state.h"
#include "ai.h"
#include "record_pool.h"
#include "actor_lifecycle.h"
#include "firing_position_ownership.h"
#include "damage.h"
#include "unit_animation_control.h"
#include "weapons.h"

enum
{
	k_neutral_aiming_mode = 1,
	k_character_variant_capacity = 64
};


/* Read the melee bit as a byte. s_weapon_definition groups it with the other flags in a dword. */
struct s_ai_weapon_definition
{
	byte unknown000[0x12f];
	byte is_melee_weapon : 1;
};

/* Return the object index of the actor's active weapon or NONE if there is none.
   For a gunner, try the current weapon of weapon_holder_index first.
   If that supplies no weapon, or the actor is not a gunner, try the actor's own unit. */
// @retail 0x1e1f20
long actor_find_active_weapon(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->is_gunner && actor->weapon_holder_index != NONE)
	{
		long unit_index = actor->weapon_holder_index;
		result = unit_inventory_weapon_index(unit_index, ai_object_get(actor->weapon_holder_index)->current_weapon);
	}
	if (result == NONE && actor->unit_index != NONE)
	{
		long unit_index = actor->unit_index;
		result = unit_inventory_weapon_index(unit_index, ai_object_get(actor->unit_index)->current_weapon);
	}
	return result;
}

/* Returns the offhand weapon or NONE if the actor has none. */
// @retail 0x1e1fd0
long actor_unit_offhand_weapon(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->unit_index != NONE)
	{
		long unit_index = actor->unit_index;
		result = unit_inventory_weapon_index(unit_index, ((s_unit_record *)ai_object_get(actor->unit_index))->weapon_slots[_unit_hand_offhand]);
	}
	return result;
}

// Returns true if the actor has an active non-melee weapon and its own unit, if any, permits firing.
// Only the actor's own unit can impose this restriction, even when a gunner uses another unit's weapon.
// @retail 0x1e2030
bool actor_can_fire(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);
	bool result = false;

	if (weapon_index != NONE)
	{
		s_ai_weapon_definition *definition = (s_ai_weapon_definition *)g_tag_instances[
			ai_object_get(weapon_index)->definition_index & k_tag_index_mask].bytes;
		result = !TEST_FIELD_BIT(definition->is_melee_weapon);
		if (result && actor->unit_index != NONE && (ai_object_get(actor->unit_index)->ai_combat_flags & k_combat_restriction_no_firing))
			result = false;
	}
	return result;
}

// Predicts the aim origin for a unit. Other objects use their bounds center.
// @retail 0x1e3b00
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference,
	void const *forward, void const *offsets, point3f *position)
{
	s_object_common_datum *object = (s_object_common_datum *)ai_object_get(object_index);
	// Taking these addresses keeps the original argument passing.
	const long *mode_reference = &mode;
	const point3f *const *origin_reference = &reference;
	const void *const *facing_pointer = &forward;
	const void *const *offset_reference = &offsets;
	if ((1 << object->object_type) & k_object_unit_mask)
		unit_predict_aim_origin(object_index, (short)*mode_reference, *origin_reference,
			(const vector3f *)*facing_pointer, (const real *)*offset_reference, position);
	else
		*position = object->bounds_center;
}

/* Detaches the actor from its unit and requests deactivation of the unit.
   The function is declared __stdcall to match the original's code. */
// @retail 0x1e1250 standard
void __stdcall actor_unlink_from_unit(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unit_index;
	if (unit_index != NONE)
	{
		((s_unit_record *)ai_object_get(unit_index))->actor_index = NONE;
		actor->unit_index = NONE;
		unit_set_active(unit_index, false);
	}
}

// Gives the actor a unit to control. It leaves the unit it had, and an actor that controlled the new one is
// removed.
// @retail 0x1e0d50
void actor_take_control(long actor_index, long unit_index)
{
	// The unit index stays on the stack to match the original's code.
	long const *unit_reference = &unit_index;
	s_actor_view *actor = actor_get(actor_index);
	s_unit_record *unit = (s_unit_record *)ai_object_get(*unit_reference);
	long old_actor = unit->actor_index;
	if (old_actor != actor_index)
	{
		if (old_actor != NONE)
			actor_release_and_unlink(old_actor, 0);
		if (actor->unit_index != NONE)
			actor_unlink_from_unit(actor_index);
		actor->unit_index = *unit_reference;
		unit->actor_index = actor_index;
		unit_set_active(*unit_reference, true);
	}
}

// Give the unit neutral controls while preserving its facing, aim and gaze.
// Request deactivation even though a living unit with an actor stays active.
// @retail 0x1e31b0
void actor_neutralize_unit_controls(long unit_index)
{
	s_unit_control_input state;
	unit_control_state_set_defaults(&state);
	state.stance_name = _animation_mode_after_script;
	state.aiming_mode = k_neutral_aiming_mode;
	object_get_facing_vector(unit_index, &state.desired_heading);
	s_unit_record *unit = (s_unit_record *)ai_object_get(unit_index);
	state.target_direction = unit->aim_direction;
	state.head_direction = unit->look_vector;
	unit_apply_control_state(unit_index, &state);
	unit_set_active(unit_index, false);
}

// Returns the common object fields, including the parent link used to find the root.
PRIVATE inline s_object_common_datum *actor_query_object(long index)
{
	return (s_object_common_datum *)ai_object_get(index);
}

/* Follows attachments to the outermost parent. */
PRIVATE inline long actor_query_root(long index)
{
	long result = NONE;
	while (index != NONE)
	{
		result = index;
		index = actor_query_object(index)->parent_index;
	}
	return result;
}

// Samples the object's world position and stored facing, but takes velocity and location from the root object.
// The sight point is the head marker on bipeds and vehicles, or the first node if missing.
// Other objects use their world position.
// @retail 0x1e3a00
void actor_sample_object_motion(long object_index, s_actor_perception_origin *sample)
{
	// The sample pointer stays on the stack to match the original's code.
	s_actor_perception_origin *const *sample_reference = &sample;
	point3f *point_output = &(*sample_reference)->sight_point;
	s_object_common_datum *object = actor_query_object(object_index);
	object_get_world_position(object_index, &(*sample_reference)->position);
	(*sample_reference)->object_forward = object->forward;
	if ((1 << object->object_type) & k_object_unit_mask)
	{
		s_object_marker marker;
		object_find_markers(object_index, _marker_head, &marker, 1, false);
		memcpy(point_output, &marker.matrix.position, sizeof(point3f));
	}
	else
		memcpy(point_output, &point_output[1], sizeof(point3f)); /* Copy sample->position, which follows the sight point. */
	object_root_read_velocities(object_index, &(*sample_reference)->velocity, NULL);
	s_object_common_datum *root = actor_query_object(actor_query_root(object_index));
	(*sample_reference)->location = root->location;
}

// Return the model variant override for a new unit of this character, or 0 if none is available.
// If the character lists one variant, return its override directly. Otherwise, count how many
// of the character's units use each eligible variant. Choose at random among the least used.
// @retail 0x1e06b0
long actor_choose_character_variant(long tag_index)
{
	long result = 0;
	s_character_definition *definition = (s_character_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	if (definition->variant_count == 1)
	{
		result = definition->variants[0].model_variant_override;
		goto done;
	}
	if (definition->variant_count > 1)
	{
		signed char counts[k_character_variant_capacity];
		signed char tied_entry_indices[k_character_variant_capacity];
		memset(counts, 0, sizeof(counts));
		s_actor_iterator iterator;
		actor_iterator_initialize(&iterator, false);
		s_actor_view *actor;
		while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (actor->character_index == tag_index && actor->unit_index != NONE)
			{
				signed char variant = ((s_object_common_datum *)ai_object_get(actor->unit_index))->variant_index;
				if (variant >= 0 && variant < k_character_variant_capacity)
					counts[variant]++;
			}
		}

		// The least common eligible variants enter the draw.
		short choice_count = 0;
		short minimum = SHRT_MAX;
		for (short i = 0; i < definition->variant_count; i++)
		{
			s_actor_variant_entry *entry = &definition->variants[i];
			if (entry->model_variant_override && entry->model_variant_index >= 0 && entry->model_variant_index < k_character_variant_capacity)
			{
				short count = counts[entry->model_variant_index];
				if (count < minimum)
				{
					tied_entry_indices[0] = (signed char)i;
					choice_count = 1;
					minimum = count;
				}
				else if (count == minimum)
					tied_entry_indices[choice_count++] = (signed char)i;
			}
		}

		// The game's deterministic seed breaks ties.
		if (choice_count > 0)
		{
			// Even a single surviving choice advances the seed when the tag lists several variants.
			// The separate seed update keeps the draw in the original order.
			dword seed = g_random_seeds->deterministic_seed * k_random_multiplier + k_random_increment;
			g_random_seeds->deterministic_seed = seed;
			short choice = (short)(((seed >> k_random_result_shift) * choice_count) >> k_random_result_shift);
			result = definition->variants[tied_entry_indices[choice]].model_variant_override;
		}
	}
done:
	return result;
}

// Sets the team of the actor and of its unit or swarm.
// @retail 0x1e1150
void actor_assign_allegiance(long actor_index, short team)
{
	s_actor_view *actor = actor_get(actor_index);
	actor->team = team;
	if (actor->is_swarm)
		swarm_set_team(actor->swarm_index, team);
	else if (actor->unit_index != NONE)
		((s_unit_record *)ai_object_get(actor->unit_index))->team = team;
}

// Give awake actors' units neutral controls and reset swarm creatures' orientation when AI is switched off.
// Mark the actors for reactivation. They stay awake.
// @retail 0x1e3240
void actor_on_ai_disabled(void)
{
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, true);
	while (actor_iterator_advance(&iterator))
	{
		s_actor_view *actor = actor_get(iterator.actor_index);
		if (actor->is_swarm && actor->swarm_index != NONE)
			swarm_reset_orientations(actor->swarm_index);
		else
			actor_neutralize_unit_controls(actor->unit_index);
		actor->needs_reactivation = 1;
	}
}

// Gives up the actor's firing position, clears firing position goals (types 4 to 6) and the four
// positions in its history, and notifies the behaviors. With dynamic_only set, the goal and history
// lose only positions created around an object while the game runs.
// @retail 0x1e22d0
void actor_release_position_claims(long actor_index, bool dynamic_only)
{
	s_actor_view *actor = actor_get(actor_index);
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->goal_type == _goal_firing_position || actor->goal_type == _goal_direct_firing_position ||
		actor->goal_type == _goal_perch)
	{
		if (!dynamic_only || (actor->goal_position_block_or_type & k_dynamic_firing_position_flag))
			actor_reset_movement_goal(actor_index);
	}

	// With dynamic_only set, the history also loses only dynamic positions.
	// The walk uses a byte stride from the first reference to match the original's code in callers.
	byte *entry = (byte *)actor + (long)offsetof(s_actor_view, firing_position_history) +
		(long)offsetof(s_reference_entry, reference);
	long count = k_firing_position_history_count;
	do
	{
		if (!dynamic_only || ((word)((s_reference *)entry)->block_or_type & k_dynamic_firing_position_flag))
			*(s_reference *)entry = g_firing_position_none;
		entry += (long)sizeof(s_reference_entry);
	} while (--count);
	for (short slot_index = 0; slot_index <= actor->current; ++slot_index)
	{
		short type = actor->slots[slot_index].type;

		// Read the callback from the live handler table.
		s_slot_handler volatile const *handler = g_actor_behavior_handler_table[type];
		t_slot_notify callback = handler->on_position_claims_released;
		if (callback)
			callback(actor_index, slot_index < k_actor_behavior_depth ? &actor->slots[slot_index] : NULL, dynamic_only);
	}
}

// Makes the actor forget a removed prop reference and notifies the swarm and active behaviors.
// Clear matching targets, threats, hazards, direction override, idle aim and idle gaze.
// Cancel a matching prop goal without erasing the stored goal_prop_ref_index.
// @retail 0x1e2150
void actor_on_prop_removed(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->prop_ref_index == prop_ref_index)
		actor->prop_ref_index = NONE;
	if (actor->highest_threat_prop_ref_index == prop_ref_index)
		actor->highest_threat_prop_ref_index = NONE;
	if (actor->threat_prop_ref_index == prop_ref_index)
		actor->threat_prop_ref_index = NONE;
	if (actor->hazard_prop_ref_index == prop_ref_index)
	{
		actor->hazard_prop_ref_index = NONE;
		actor->hazard_type = _hazard_none;
	}
	if (actor->target_type == k_actor_target_prop && actor->target_prop_ref_index == prop_ref_index)
	{
		actor->target_prop_ref_index = NONE;
		actor->target_type = _actor_target_none;
	}
	if (actor->grenade_target_prop_ref_index == prop_ref_index)
		actor->grenade_target_prop_ref_index = NONE;
	if (actor->surprise_prop_ref_index == prop_ref_index)
		actor->surprise_prop_ref_index = NONE;
	if (actor->goal_type == _goal_prop && actor->goal_prop_ref_index == prop_ref_index)
	{
		actor->goal_type = _goal_none;
		actor->target_object_index = NONE;
	}
	if (actor->override_direction_type == _actor_direction_prop && actor->override_target_index == prop_ref_index)
		actor->override_target_index = NONE;
	if (actor->idle_aiming_direction_type == _actor_direction_prop && actor->idle_aiming_target_index == prop_ref_index)
		actor->idle_aiming_target_index = NONE;
	if (actor->idle_looking_direction_type == _actor_direction_prop && actor->idle_looking_target_index == prop_ref_index)
		actor->idle_looking_target_index = NONE;
	if (actor->is_swarm && actor->swarm_index != NONE)
		swarm_forget_prop(actor->swarm_index, prop_ref_index);
	for (short i = 0; i <= actor->current; ++i)
	{
		s_slot *slot = &actor->slots[i];
		t_slot_release callback = g_actor_behavior_handler_table[slot->type]->on_prop_removed;
		if (callback)
			callback(actor_index, i < k_actor_behavior_depth ? &actor->slots[i] : NULL, prop_ref_index);
	}
}

/* Clears the location within the loaded section of the level (BSP). The leaf identifies a
   region of space and the cluster groups leaves for visibility tests. The BSP index stays current. */
PRIVATE inline void location_make_empty(s_location *location)
{
	location->leaf_index = NONE;
	location->cluster_index = NONE;
	location->bsp_index = g_scenario_loaded_structure;
}

// Clear the actor's movement goal, path and the BSP locations of the actor and its props. Notify the behaviors
// and mark searches for investigation points to restart.
// @retail 0x1e23c0
void actor_clear_bsp_locations(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	location_make_empty(&actor->object_location);
	actor->cached_location_flag = 0;
	actor->path_location.sector_index = NONE;
	actor_reset_state(actor_index);
	if (actor->goal_type == _goal_point)
		actor->goal_sector_index = NONE;
	actor->destination_sector_index = NONE;
	if (actor->is_swarm && actor->swarm_index != NONE)
		swarm_creatures_clear_bsp_locations(actor->swarm_index);
	for (short i = 0; i <= actor->current; ++i)
	{
		t_slot_proc callback = g_actor_behavior_handler_table[actor->slots[i].type]->on_bsp_locations_cleared;
		if (callback)
			callback(actor_index, i < k_actor_behavior_depth ? &actor->slots[i] : NULL);
	}
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_datum *prop_ref;
	while ((prop_ref = actor_advance_contact_walk(&iterator)) != NULL)
	{
		// The observation can belong to the shared prop or to this actor's tracking record.
		/* The pragma keeps the next call from being inlined, to match the original's code. */
#pragma inline_depth(0)
		s_actor_object_observation *observation = prop_state_get_from_ref(prop_ref);
#pragma inline_depth()
		// prop_node_view calls prop_view_get_from_node through the behavior's partial view.
		// The wrapper preserves the original inlining. The full tracking view has the search fields.
		s_prop_tracking_view *view = (s_prop_tracking_view *)prop_node_view((s_prop_node_view *)prop_ref);
		location_make_empty(&observation->location);
		observation->sector_index = NONE;
		if (view && view->search_mode == _search_investigation_point)
		{
			view->is_joint_search_complete = false;
			view->is_search_complete = false;
			view->has_search_failed = false;
			view->search_mode = _search_last_known_position;
			view->needs_search_restart = true;
			view->needs_joint_search_restart = true;
			view->is_last_position_checked = false;
			view->position_check_ticks = 0;
			view->last_position_detection = _detection_none;
		}
	}
}

// Releases firing positions and moves the actor to another squad, or to the unassigned list for NONE.
// An actor that cannot activate yet waits on that list with its squad in intended_squad_index.
// @retail 0x1e3400
void actor_reassign_squad_membership(long actor_index, short squad_index)
{
	s_actor_view *actor = actor_get(actor_index);
	actor_release_position_claims(actor_index, false);
	if (actor->unassigned_flag)
		actor_remove_from_unassigned_list(actor_index);
	else if (actor->squad_index != NONE)
		squad_remove_actor(actor_index, false);
	if (actor_can_activate(actor_index))
	{
		if (squad_index != NONE)
		{
			squad_add_actor(actor_index, squad_index, true);
			return;
		}
	}
	else
		actor->intended_squad_index = squad_index;
	actor_add_to_unassigned_list(actor_index);
}

// Makes the actor forget an object that is deleted, such as its vehicle, the holder of its weapon or what
// blocks its path, and tells its behaviors and its command script.
// @retail 0x1e17d0
void actor_on_object_deleted(long actor_index, long object_index)
{
	// The deleted object's index stays on the stack across callbacks to match the original's code.
	const long *object_reference = &object_index;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->vehicle_index == *object_reference)
	{
		actor->vehicle_index = NONE;
		actor->is_driver = 0;
		actor->is_passenger = 0;
		actor->steering_mode = _actor_steer_unit;
	}
	if (actor->weapon_holder_index == *object_reference)
	{
		actor->weapon_holder_index = NONE;
		actor->is_gunner = 0;
	}
	if (actor->blocking_object_index == *object_reference)
	{
		actor->blocking_object_index = NONE;
		actor->obstacle_action = NONE;
	}
	if (actor->sight_blocker_index == *object_reference)
		actor->sight_blocker_index = NONE;
	if (actor->transition_object_index == *object_reference)
	{
		actor->transition_object_index = NONE;
		actor->transition_memory_ticks = 0;
	}
	if (actor->last_vehicle_index == *object_reference)
		actor->last_vehicle_index = NONE;
	if (actor->grenade_target_vehicle_index == *object_reference)
		actor->grenade_target_vehicle_index = NONE;
	if (actor->location_record_owner_index == *object_reference)
		dynamic_firing_points_set_owner(actor_index, NONE);
	for (short i = 0; i <= actor->current; ++i)
	{
		s_slot *slot = &actor->slots[i];
		t_slot_release callback = g_actor_behavior_handler_table[slot->type]->on_object_deleted;
		if (callback)
			callback(actor_index, i < k_actor_behavior_depth ? &actor->slots[i] : NULL, *object_reference);
	}
	command_script_forget_object(actor_index, *object_reference);
}

/* Free the actor after detaching its unit or swarm and notifying the other actors.
   Stop its behaviors, withdraw from shared behaviors, leave the squad and clump,
   and release its prop references and firing positions.
   For a casualty, squad_remove_actor keeps the squad count.
   The game tracks casualties among characters with the assault flag to decide when
   actors call out an assault. Removing one of these actors reduces the number still
   present and cancels its pending call. A casualty also adds to the casualty count.
   The __stdcall declaration matches the original's code. */
// @retail 0x1e1a00 standard
void __stdcall actor_release_and_unlink(long actor_index, bool count_casualty)
{
	s_actor_view *actor = actor_get(actor_index);
	for (short slot_index = 0; slot_index <= actor->current; ++slot_index)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[actor->slots[slot_index].type];
		if (handler->stop)
			handler->stop(actor_index, slot_index < k_actor_behavior_depth ? &actor->slots[slot_index] : NULL);
	}
	actor->current = NONE;
	command_script_clear_queue(actor_index);

	// Withdraw outstanding invitations before releasing group membership.
	for (short memory_index = 0; memory_index < k_maximum_joint_invitations; memory_index++)
	{
		if (actor->joint_invitations[memory_index].type != NONE)
		{
			s_actor_view *owner = actor_get(actor_index);
			s_joint_invitation *memory = &owner->joint_invitations[memory_index];
			joint_state *joint = (joint_state *)(g_joint_states->data +
				(memory->joint_index & k_record_pool_index_mask) * (long)sizeof(joint_state));
			joint->participants[memory->participant_index].actor_index = NONE;
			joint->participants[memory->participant_index].status = _participant_withdrawn;
			owner->joint_invitations[memory_index].type = NONE;
		}
	}

	// Remove the actor from the squad lists and its clump.
	if (actor->unassigned_flag)
		actor_remove_from_unassigned_list(actor_index);
	else
		squad_remove_actor(actor_index, count_casualty);
	if (actor->clump_index != NONE)
		clump_detach_member(actor->clump_index, actor_index);

	// Release private observations and tracking records.
	s_iterator prop_walk;
	actor_prop_iterator_begin(actor_index, &prop_walk);
	while (actor_advance_contact_walk(&prop_walk))
	{
		actor_on_prop_removed(actor_index, prop_walk.index);
		s_prop_node_view *node = prop_node_get(prop_walk.index);
		if (node->tracking_index != NONE)
			record_pool_release(g_prop_trackings, node->tracking_index);
		record_pool_release(g_prop_references, prop_walk.index);
	}
	actor->first_prop_ref_index = NONE;

	// Clear references in shared props and notify the other actors.
	s_record_pool_iterator prop_iterator;
	s_ai_prop *prop;
	prop_iterator.data = g_props;
	prop_iterator.index = NONE;
	while ((prop = (s_ai_prop *)data_iterator_next_inlined(&prop_iterator)) != NULL)
	{
		if (prop->actor_index == actor_index)
			prop->actor_index = NONE;
	}
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, false);
	s_actor_view *other;
	while ((other = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		if (actor != other)
			actor_on_actor_removed(iterator.actor_index, actor_index);
	}

	// Give up the firing position and detach the controlled unit or swarm.
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->location_record_index != NONE)
		dynamic_firing_points_detach_actor(actor_index);
	if (actor->is_swarm)
	{
		if (actor->swarm_index != NONE)
			swarm_leader_detach(actor_index);
	}
	else
	{
		if (actor->unit_index != NONE)
		{
			s_biped_record *unit = (s_biped_record *)ai_object_get(actor->unit_index);
			/* The biped keeps the character index after its controller is removed. */
			if (unit->object_type == _object_kind_biped)
				unit->character_definition_index = actor->character_index;
		}
		actor_unlink_from_unit(actor_index);
	}

	// Update the assault totals and cancel any pending line for this actor.
	s_actor_creation_definition *general_settings = character_general_settings_get(actor_get(actor_index)->character_index);
	bool counted = false;
	if (general_settings)
		counted = ((general_settings->flags >> _character_assault_bit) & 1) != 0;
	if (counted)
	{
		s_ai_assault_state *assault = (s_ai_assault_state *)g_ai_assault_state;
		--assault->eligible_actor_count;
		if (count_casualty)
		{
			++assault->casualty_count;
			assault->last_casualty_time = g_game_time_globals->game_time;
		}
		long i = 0;
		do
		{
			if (assault->speaker_actor_indices[i] == actor_index)
			{
				assault->speaker_actor_indices[i] = NONE;
				assault->speaker_delay_ticks[i] = 0;
			}
		} while (++i < k_assault_speaker_count);
	}

	// Balance the awake count before returning the actor to the pool.
	s_actor_view *actor_view = actor_get(actor_index);
	if (actor_view->is_awake)
	{
		actor_view->is_awake = false;
		actor_view->deactivation_time = g_game_time_globals->game_time;
		--g_ai_shared_state->awake_actor_count;
	}
	record_pool_release(g_actors, actor_index);
}

/* The behavior_class selects a default team when neither squad nor unit supplies one. */
extern short const g_actor_default_team_table[k_character_default_team_count];

// Creates a unit controller and returns its actor index, or NONE on failure.
// If creation fails, the unit keeps its controller. Taking control frees the old actor before
// placement, so failed placement leaves the unit without a controller.
// Prefer the team in the scenario's squad placement, then the unit's current team,
// then the class default. Joining the squad can already have changed the unit's team.
// start_inactive suppresses behavior ticks until activity resumes.
// @retail 0x1e0160
long __stdcall actor_initialize_unit_controller(long character_index, long squad_index, long unit_index, bool start_inactive)
{
	long actor_index = NONE;
	long resolved_squad = squad_index;
	// The unit index and start_inactive stay on the stack across calls to match the original's code.
	long const *unit_reference = &unit_index;
	bool const *inactive_reference = &start_inactive;
	s_squad_datum *squad = NULL;
	if (squad_index != NONE)
		squad = (s_squad_datum *)(g_squads->data +
			(squad_index & k_record_pool_index_mask) * (long)sizeof(s_squad_datum));
	if (*unit_reference != NONE && character_index != NONE)
	{
		actor_index = actor_create(character_index);
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			actor_take_control(actor_index, *unit_reference);
			if (squad_index == NONE)
				actor_add_to_unassigned_list(actor_index);
			else
			{
				// If the index contains only the slot number, fill its high bits with the squad's identifier.
				if (!(squad_index & k_squad_identifier_mask))
					resolved_squad = (squad->salt << k_record_pool_salt_shift) |
						(squad_index & k_record_pool_index_mask);
				squad_add_actor(actor_index, (short)resolved_squad, false);
			}
			s_unit_record *unit = (s_unit_record *)ai_object_get(*unit_reference);

			// Prefer the placed squad team, then the unit team, then the character default.
			short entry_team = k_actor_team_unspecified;
			if (resolved_squad != NONE)
			{
				// squad_data supplies the bytes of g_scenario->squads.
				// Byte addressing of the squad placement preserves the code around the null test.
				s_squad_placement_definition *entry = (s_squad_placement_definition *)(g_scenario->squad_data +
					(resolved_squad & k_record_pool_index_mask) * (long)sizeof(s_squad_placement_definition));
				if (entry)
					entry_team = entry->team;
			}
			// Byte addressing keeps the original 16-bit read of unit->team.
			short unit_team;
			if (entry_team != k_actor_team_unspecified)
				actor_assign_allegiance(actor_index, entry_team);
			else if (unit && (unit_team = *(short *)((byte *)unit + (long)offsetof(s_unit_record, team))) != NONE &&
				unit_team != k_actor_team_unspecified)
				actor_assign_allegiance(actor_index, unit_team);
			else
				actor_assign_allegiance(actor_index, g_actor_default_team_table[actor->behavior_class]);
			if (squad && !squad->team_byte && actor->team != k_actor_team_unspecified)
				squad->team_byte = (byte)actor->team;
			actor->activity_mode = *inactive_reference ? _activity_inactive : _activity_intermediate;

			// Undo creation if the actor has no cluster in the loaded BSP.
			actor_refresh_movement_state(actor_index);
			if (actor->object_location.cluster_index == NONE)
			{
				if (actor->swarm_index != NONE)
					swarm_leader_detach(actor_index);
				actor_release_and_unlink(actor_index, 0);
				actor_index = NONE;
			}
		}
	}
	return actor_index;
}

// Creates an actor to control a unit or, if unit_index is NONE, to lead a swarm. Returns the actor's
// index or NONE on failure. A previous swarm leader is detached but stays alive.
// @retail 0x1e02f0
long __stdcall actor_create_with_swarm_support(long character_index, long squad_index, long unit_index, long swarm_index, bool start_inactive)
{
	long actor_index = NONE;
	// The unit and swarm indices and start_inactive stay on the stack across calls to match the original's code.
	long const *unit_reference = &unit_index;
	long const *swarm_reference = &swarm_index;
	bool const *inactive_reference = &start_inactive;
	s_squad_datum *squad = NULL;
	if (squad_index != NONE)
		squad = (s_squad_datum *)(g_squads->data +
			(squad_index & k_record_pool_index_mask) * (long)sizeof(s_squad_datum));
	if ((*unit_reference != NONE || *swarm_reference != NONE) && character_index != NONE)
	{
		actor_index = actor_create(character_index);
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			if (*unit_reference != NONE)
				actor_take_control(actor_index, *unit_reference);
			else if (*swarm_reference != NONE)
				swarm_leader_attach(actor_index, *swarm_reference);
			if (squad_index == NONE)
				actor_add_to_unassigned_list(actor_index);
			else
			{
				// If the index contains only the slot number, fill its high bits with the squad's identifier.
				if (!(squad_index & k_squad_identifier_mask))
					squad_index = (squad->salt << k_record_pool_salt_shift) |
						(squad_index & k_record_pool_index_mask);
				squad_add_actor(actor_index, (short)squad_index, false);
			}
			s_unit_record *unit = *unit_reference != NONE ? (s_unit_record *)ai_object_get(*unit_reference) : NULL;

			// Prefer the placed squad team, then the unit team, then the character default.
			short entry_team = k_actor_team_unspecified;
			if (squad_index != NONE)
			{
				// squad_data supplies the bytes of g_scenario->squads.
				// Byte addressing of the squad placement preserves the code around the null test.
				s_squad_placement_definition *entry = (s_squad_placement_definition *)(g_scenario->squad_data +
					((squad_index & k_record_pool_index_mask)) * (long)sizeof(s_squad_placement_definition));
				if (entry)
					entry_team = entry->team;
			}
			// Byte addressing keeps the original 16-bit read of unit->team.
			short unit_team;
			if (entry_team != k_actor_team_unspecified)
				actor_assign_allegiance(actor_index, entry_team);
			else if (unit && (unit_team = *(short *)((byte *)unit + (long)offsetof(s_unit_record, team))) != NONE &&
				unit_team != k_actor_team_unspecified)
				actor_assign_allegiance(actor_index, unit_team);
			else
				actor_assign_allegiance(actor_index, g_actor_default_team_table[actor->behavior_class]);
			if (squad && !squad->team_byte && actor->team != k_actor_team_unspecified)
				squad->team_byte = (byte)actor->team;
			actor->activity_mode = *inactive_reference ? _activity_inactive : _activity_intermediate;

			// Undo creation if the actor has no cluster in the loaded BSP.
			actor_refresh_movement_state(actor_index);
			if (actor->object_location.cluster_index == NONE)
			{
				if (actor->swarm_index != NONE)
					swarm_leader_detach(actor_index);
				actor_release_and_unlink(actor_index, 0);
				actor_index = NONE;
			}
		}
	}
	return actor_index;
}

