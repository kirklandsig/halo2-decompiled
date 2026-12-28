// @flags /O2 /Gr
// Pathfinding stores a ground point and sector for each actor and each observation of a prop,
// an object or swarm known to the group. A sector is a walkable region of the map.
// Start at actor_update_path_location for an actor or prop_update_path_location for
// an observation. Both can use path_find_root_ground_point to find the ground under
// an object or its outermost parent. A point bound to a node moves with the object beneath it.

#include <stddef.h>
#include "object_kinds.h"
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "actor_path_maneuvers.h"
#include "object_datum.h"
#include "props.h"
#include "ai_path_locations.h"
#include "bipeds.h"
#include "vehicles.h"
#include "path_ground_point.h"
#include "path_sector_traces.h"
#include "ai.h"
#include "actor_object_lookup.h"
#include "unit_record.h"
#include "biped_airborne.h"
#include "creature_datum.h"

// Finds the root object's sector and optionally its ground point. Only sector_out receives the sector.
// A biped or vehicle supplies its own ground contact. Other objects need a downward probe.
// For those other objects, missing pathfinding data leaves the point untouched and the sector unknown.
// @retail 0x26bfa0
void path_find_root_ground_point(long object_index, long *sector_out, s_location_view *location)
{
	long sector;
	long root_index = NONE;
	long ground_object_index;
	long ground_bsp_key;
	point3f query_point;

	// An attached object takes its ground contact from the outermost parent.
	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}

	s_object_common_datum *object = OBJECT_DATUM_AT(root_index);

	sector = NONE;
	ground_object_index = NONE;
	ground_bsp_key = NONE;

	// Bipeds and vehicles bind their contact to a node only when a sector is known. NULL skips the surface index.
	switch (object->signed_object_type)
	{
	case _object_kind_biped:
	{
		biped_get_ground_location(root_index, NULL, &sector, &query_point, &ground_object_index, &ground_bsp_key);
		if (location)
		{
			if (sector != NONE)
			{
				path_point_from_ground_contact(&query_point, ground_object_index, ground_bsp_key, &location->point);
			}
			else
			{
				location->point.point = query_point;
				location->point.binding_index = NONE;
			}
		}
		break;
	}
	case _object_kind_vehicle:
	{
		vehicle_get_ground_location(root_index, NULL, &sector, &query_point, &ground_object_index, &ground_bsp_key);
		if (location)
		{
			if (sector != NONE)
			{
				path_point_from_ground_contact(&query_point, ground_object_index, ground_bsp_key, &location->point);
			}
			else
			{
				location->point.point = query_point;
				location->point.binding_index = NONE;
			}
		}
		break;
	}
	default:
		{
			/* The separate probe point and contact wrapper match the original's code. */
			point3f probe_point;
			s_structure_bsp_tag *structure = g_loaded_level_section;

			if (structure->pathfinding_count > 0 && structure->pathfinding)
			{
				struct
				{
					s_collision_test_result collision;
				} contact;

				probe_point = object->bounds_center;
				contact.collision.material_type = NONE;
				sector = path_probe_ground_along_axis(g_real_math_up3d, &probe_point,
					location ? &location->point : NULL, &contact.collision);
			}
		}
		break;
	}
	if (sector_out)
		*sector_out = sector;
}

// Stores the ground point and sector of the actor in path_location and keeps them until
// has_cached_location is cleared. Flyers use the vehicle or unit position without a sector.
// On foot, the actor keeps its own position without a sector if the root is an airborne biped or
// creature in walking mode. Walking mode is a physics mode, like flying and ragdoll.
// A body in walking mode can be in the air.
// @retail 0x26c180
void actor_update_path_location(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->has_cached_location)
	{
		actor->path_location.point.point = actor->position;
		actor->has_cached_location = true;
		actor->path_location.point.binding_index = NONE;
		actor->path_location.sector_index = NONE;
		if (actor->flying)
		{
			long object_index = actor->vehicle_index;

			if (object_index == NONE)
			{
				object_index = actor->unit_index;
			}
			ai_object_get_position(object_index, &actor->path_location.point.point);
		}
		else if (actor->vehicle_index != NONE)
		{
			path_find_root_ground_point(actor->vehicle_index, &actor->path_location.sector_index, &actor->path_location);
		}
		else
		{
			long unit_index = actor->unit_index;

			if (unit_index != NONE && path_can_update_root_location(unit_index))
			{
				path_find_root_ground_point(unit_index, &actor->path_location.sector_index, &actor->path_location);
			}
		}
	}
}

// Checks whether the actor can update its path location. Only an actor on foot whose biped is in
// walking mode and airborne must wait.
// @retail 0x26c120
bool actor_can_update_path_location(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->flying && actor->vehicle_index == NONE)
	{
		long object_index = actor->unit_index;
		if (object_index != NONE && object_header_get(object_index)->type == _object_kind_biped)
			return biped_can_update_ground_location(object_index);
	}
	return true;
}

// Finds the object's path location for a prop observation. Uses the controlling actor's cached location
// if it has an actor, otherwise the ground under its vehicle or the object itself.
// The casts pass only the point part of s_location_view. The observation stores its sector separately.
// @retail 0x26c240
void path_get_target_location(long object_index, s_actor_object_observation *observation)
{
	long actor_index = actor_get_for_object(object_index);
	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);
		actor_update_path_location(actor_index);
		observation->sector_index = actor->path_location.sector_index;
		observation->path_position = actor->path_location.point;
	}
	else if (observation->vehicle_index != NONE)
	{
		path_find_root_ground_point(observation->vehicle_index, &observation->sector_index, (s_location_view *)&observation->path_position);
	}
	else
	{
		path_find_root_ground_point(object_index, &observation->sector_index, (s_location_view *)&observation->path_position);
	}
}

// Updates the cached path location of a prop observation. Perceived and just-lost props refresh from
// the object unless the root cannot update ground contact and a cached location exists.
// Other states probe the observed position only when uncached.
// @retail 0x26c2d0
void __stdcall prop_update_path_location(long prop_ref_index)
{
	s_prop_datum *prop_ref = (s_prop_datum *)(g_prop_references->data +
		(prop_ref_index & k_record_pool_index_mask) * (long)sizeof(s_prop_datum));
	s_actor_object_observation *observation = prop_state_get_from_ref(prop_ref);
	// The prop's perception state is read with a two-byte load to match the original's code.
	// A direct field read also loads the detection levels.
	short perception_state = *(short *)((byte *)prop_ref + (long)offsetof(s_prop_datum, state));

	if (perception_state >= _prop_perceived && perception_state <= _prop_just_lost)
	{
		long object_index = prop_ref->object_index;
		if (path_can_update_root_location(object_index) || !observation->is_path_location_valid)
		{
			path_get_target_location(object_index, observation);
			observation->is_path_location_valid = true;
		}
	}
	else if (!observation->is_path_location_valid)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		// Keep the pathfinding pointer beside the collision result for the original stack layout.
		struct
		{
			void *pathfinding;
			s_collision_test_result collision;
		} probe;
		probe.pathfinding = NULL;
		if (structure->pathfinding_count > 0)
			probe.pathfinding = structure->pathfinding;
		probe.collision.material_type = NONE;
		// The probe writes the ground point to path_position and returns the sector separately.
		// On a miss it writes the observed position and returns NONE. This result is cached too.
		observation->sector_index = path_probe_ground_along_axis(g_real_math_up3d, &observation->position,
			&observation->path_position, &probe.collision);
		observation->is_path_location_valid = true;
	}
}

enum
{
	_creature_physics_walking = 1
};

CHECK_OFFSET(s_biped_record, ground_surface_index, 0x354);

// Tells whether the biped's ground location can be updated. Only an airborne biped in walking mode must wait.
// @retail 0x26be60
bool biped_can_update_ground_location(long object_index)
{
	s_biped_record *object = (s_biped_record *)OBJECT_DATUM_AT(object_index);

	if (object->physics_mode == _biped_physics_walking)
	{
		return (bool)!(object->biped_flags_low & k_biped_airborne_flag);
	}
	return true;
}

// Tells whether pathfinding can update the location of the root object.
// Returns false only for an airborne biped or creature in walking mode.
// @retail 0x26be90
bool path_can_update_root_location(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}

	s_object_common_datum *object = OBJECT_DATUM_AT(root);
	long type = object->signed_object_type;

	switch (type)
	{
	case _object_kind_biped:
		if (((s_biped_record *)object)->physics_mode == _biped_physics_walking)
		{
			return (bool)!(((s_biped_record *)object)->biped_flags_low & k_biped_airborne_flag);
		}
		return true;
	case _object_kind_creature:
		if ((byte)((s_creature_datum *)object)->mode == _creature_physics_walking)
		{
			return (bool)!(((s_creature_datum *)object)->flags.low & k_creature_contact_airborne_flag);
		}
		return true;
	default:
		return true;
	}
}

// Tells whether pathfinding can use the root object's ground contact.
// A root biped qualifies if it has a ground surface or checked for one this tick.
// A root creature qualifies unless it is walking and airborne. Other roots never qualify.
// @retail 0x26bf10
bool path_can_use_ground_contact(long object_index)
{
	bool root_check_outcome = false;
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}

	s_object_common_datum *object = OBJECT_DATUM_AT(root);
	long type = object->signed_object_type;

	switch (type)
	{
	case _object_kind_biped:
		if (((s_biped_record *)object)->ground_surface_index != NONE ||
			((s_biped_record *)object)->ground_probe_time == g_game_time_globals->game_time)
			root_check_outcome = true;
		break;
	case _object_kind_creature:
		if ((byte)((s_creature_datum *)object)->mode == _creature_physics_walking)
			root_check_outcome = (bool)!(((s_creature_datum *)object)->flags.low & k_creature_contact_airborne_flag);
		else
			root_check_outcome = true;
		break;
	default:
		return false;
	}
	return root_check_outcome;
}
