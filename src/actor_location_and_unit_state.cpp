// @flags /O2 /arch:SSE /Gr
/* This file has two subjects. actor_update_bsp_locations updates the location records of an actor
   and its props when the loaded section of the level (BSP) changes. Props represent the objects
   and swarms an actor knows about.
   The other functions test for combat, request an actor's death and control camouflage.
   Their callers are the script commands in ai_script_commands.cpp, the squad statistics,
   the squad orders and the prop updates. */

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "props.h"
#include "actor_location_and_unit_state.h"
#include "actor_unit_management.h"
#include "actor_state_and_controls.h"
#include "dynamic_firing_points.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "actor_behavior_command_script.h"
#include "simulation_entity_create.h"
#include "unit_active_camouflage.h"
#include "swarm.h"
#include "squad_management.h"
#include "actor_props.h"
#include "structure_geometry.h"
#include "actor_behavior.h"
#include "actor_threat_assessment.h"
#include "unit_record.h"
#include "unit_object_type.h"
#include "unit_player_and_surface_entities.h"

enum
{
	k_combat_state_seconds = 20
};

#define k_location_sample_height 0.1f
#define k_end_camouflage_rate 1.0f

/* Updates the locations of the actor and its props for the loaded section of the level.
   Returns whether the actor can activate in g_scenario_loaded_structure.
   First clear old locations, mark searches using an investigation point to restart at the
   last known position and release firing positions. On success, locate the actor and its
   props 0.1 units above their positions.
   The references to the parameter and result match the original's code. */
// @retail 0x1e1500
bool actor_update_bsp_locations(long actor_index)
{
	const long *index_reference = &actor_index;
	s_actor_datum *actor = actor_datum_get(*index_reference);

	// Drop claims and detach from dynamic firing points before testing the new BSP.
	// The location_record fields name the dynamic firing point and the object that supplies it.
	// state is the same record as actor, looked up again.
	actor_clear_bsp_locations(*index_reference);
	actor_release_position_claims(*index_reference, false);
	s_actor_datum *state = actor_datum_get(*index_reference);
	if (state->location_record_owner_index != NONE)
	{
		if (state->location_record_index != NONE)
			dynamic_firing_points_detach_actor(*index_reference);
		state->location_record_owner_index = NONE;
		state->location_record_failed_update_ticks = 0;
	}

	bool result = actor_can_activate(*index_reference);
	bool const *result_reference = &result;
	if (*result_reference)
	{
		actor->bsp_index = g_scenario_loaded_structure;
		point3f point;
		point.x = actor->position.x + g_real_math_up3d->i * k_location_sample_height;
		point.y = actor->position.y + g_real_math_up3d->j * k_location_sample_height;
		point.z = actor->position.z + g_real_math_up3d->k * k_location_sample_height;
		location_find_for_position(&actor->object_location, &point);

		// The lookup is inlined in the loop over the actor's prop references to match the original's code.
		long prop_ref_index = actor_get(*index_reference)->first_prop_ref_index;
		struct s_prop_step
		{
			static __forceinline s_prop_node_view *next(long *cursor)
			{
				long index = *cursor;
				if (index == NONE)
					return NULL;
				s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data +
					(index & k_record_pool_index_mask) * (long)sizeof(s_prop_node_view));
				*cursor = node->next_index;
				return node;
			}
		};
		s_prop_node_view *prop;
		while ((prop = s_prop_step::next(&prop_ref_index)) != NULL)
		{
			// The observation lookup takes the full reference behind the list node.
			s_actor_object_observation *known_prop = prop_state_get_from_ref((s_prop_datum *)prop);
			s_prop_tracking_view *view = NULL;
			if (prop->tracking_index != NONE)
			{
				s_prop_tracking *tracking = tracking_get(prop->tracking_index);
				if (tracking)
					view = &tracking->view;
			}
			point.x = known_prop->position.x + g_real_math_up3d->i * k_location_sample_height;
			point.y = known_prop->position.y + g_real_math_up3d->j * k_location_sample_height;
			point.z = known_prop->position.z + g_real_math_up3d->k * k_location_sample_height;
			if (g_scenario_loaded_structure == NONE)
			{
				known_prop->location.leaf_index = NONE;
				known_prop->location.cluster_index = NONE;
			}
			else
			{
				// Start at node zero, the root of the BSP tree.
				long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, &point);
				known_prop->location.leaf_index = leaf;
				known_prop->location.cluster_index = leaf != NONE ? g_loaded_level_section->leaves[leaf].cluster_index : NONE;
			}
			known_prop->location.bsp_index = g_scenario_loaded_structure;
			known_prop->sector_index = NONE;

			// Repeat the reset from actor_clear_bsp_locations for any remaining investigation points.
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
	return *result_reference;
}

// Returns the unit record for the object index, including its death request flags.
inline s_unit_record *actor_unit_get(long object_index)
{
	return (s_unit_record *)OBJECT_DATUM_AT(object_index);
}

// Return true if the actor still counts as engaged in combat.
// It must be awake, have a threat level above _threat_search_complete and have no more than
// 20 seconds of combat inactivity. Running the retreat group rules out engagement.
// @retail 0x1e1de0
bool actor_is_engaged_in_combat(long actor_index)
{
	s_actor_datum *actor = actor_datum_get(actor_index);
	bool result = true;

	if (actor->is_awake && actor->threat_level > _threat_search_complete &&
		actor->combat_inactivity_ticks <= g_game_time_globals->ticks_per_second * k_combat_state_seconds)
	{
		if (actor_behavior_find_level(actor_index, _behavior_retreat_group) != NONE)
			result = false;
	}
	else
	{
		result = false;
	}
	return result;
}

// Request death for the unit or the whole swarm. A silent death suppresses the normal damage reaction.
// Unless kept, the actor is freed immediately and counted as a casualty.
// The script command keeps the actor whose update is running.
// @retail 0x1e2a00
void actor_request_death(long actor_index, bool silent, bool keep_actor)
{
	s_actor_datum *actor = actor_datum_get(actor_index);
	long squad_index = actor->squad_index;

	if (actor->is_swarm)
	{
		if (actor->swarm_index != NONE)
			swarm_request_creature_deaths(actor->swarm_index, silent);
	}
	else
	{
		s_unit_record *unit = actor_unit_get(actor->unit_index);
		if (silent)
			unit->vitality_flags_word |= (long)k_vitality_request_silent_death;
		else
			unit->vitality_flags_word |= (long)k_vitality_request_death;
		object_wake_with_parents(actor->unit_index);
	}

	if (!keep_actor)
	{
		actor_release_and_unlink(actor_index, true);
		if (squad_index != NONE)
			squad_update_statistics(squad_index);
	}
}

/* Return the unit record for the object index.
   This version of actor_unit_get reads the header array first to match the original's code. */
static __forceinline s_unit_record *actor_unit_get_from_headers(long object_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	return (s_unit_record *)headers[object_index & k_object_pool_index_mask].object;
}

// Enable the unit's camouflage, or begin fading it out if enable is false.
// Return true if the actor has a unit and the camouflage request is applied.
// An actor without a unit cannot cloak.
// @retail 0x1e32e0
bool actor_toggle_unit_cloaking(long actor_index, bool enable)
{
	// Keep the unit index load through the volatile actor pointer for the original compiler.
	s_actor_datum volatile const *actor = actor_datum_get(actor_index);
	long unit_index = actor->unit_index;
	bool result = false;

	if (unit_index != NONE)
	{
		if (enable)
		{
			s_unit_record *unit = actor_unit_get_from_headers(unit_index);
			unit->state_flags |= k_unit_camouflage_active;
			unit->camouflage_fade_rate = k_unit_camouflage_fade_rate;
			if (actor_unit_get_from_headers(unit_index)->replication_entity_index != NONE)
				simulation_entity_mark_changed(actor_unit_get_from_headers(unit_index)->replication_entity_index,
					k_unit_update_camouflage);
		}
		else
		{
			unit_end_active_camouflage(unit_index, k_end_camouflage_rate);
		}
		result = true;
	}
	return result;
}
