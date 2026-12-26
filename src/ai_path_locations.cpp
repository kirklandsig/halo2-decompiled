// @flags /O2 /Gr
// Pathfinding stores a ground point and sector for each actor and each observation of a prop.
// A point bound to a node moves with the object beneath it.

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
#include "ai_clump_iterators.h"
#include "actor_object_lookup.h"

// Finds the root object's sector and optionally its ground point. Only sector_out receives the sector.
// A biped or vehicle supplies its own ground contact. Other objects need a downward probe.
// Without pathfinding data the probe is skipped and the point stays untouched.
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

	// Bipeds and vehicles bind their contact to a node only when a sector is known.
	switch (object->type_code)
	{
	case _object_kind_biped:
	{
		biped_get_ground_location(root_index, 0, &sector, &query_point, &ground_object_index, &ground_bsp_key);
		if (location)
		{
			if (sector != NONE)
			{
				path_point_from_ground_contact(&query_point, ground_object_index, ground_bsp_key, &location->point);
			}
			else
			{
				location->point.point = query_point;
				location->point.output_index = NONE;
			}
		}
		break;
	}
	case _object_kind_vehicle:
	{
		vehicle_get_ground_location(root_index, 0, &sector, &query_point, &ground_object_index, &ground_bsp_key);
		if (location)
		{
			if (sector != NONE)
			{
				path_point_from_ground_contact(&query_point, ground_object_index, ground_bsp_key, &location->point);
			}
			else
			{
				location->point.point = query_point;
				location->point.output_index = NONE;
			}
		}
		break;
	}
	default:
		{
			/* The separate probe point and contact wrapper match the original's code. */
			point3f probe_point;
			s_evasion_structure *structure = (s_evasion_structure *)g_loaded_level_section;

			if (structure->pathfinding_count > 0 && structure->pathfinding)
			{
				struct
				{
					s_collision_test_result collision;
				} contact;

				probe_point = object->bounds_center;
				contact.collision.material_type = NONE;
				sector = path_probe_ground_along_axis(g_real_math_up3d, &probe_point, (long *)location, &contact.collision);
			}
		}
		break;
	}
	if (sector_out)
		*sector_out = sector;
}

// Caches the location until has_cached_location is cleared. Flyers use the vehicle or unit position
// without a sector. On foot, the actor keeps its own position without a sector if the root is an
// airborne walking biped or creature.
// @retail 0x26c180
void actor_update_path_location(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->has_cached_location)
	{
		actor->path_location.point.point = actor->position;
		actor->has_cached_location = true;
		actor->path_location.point.output_index = NONE;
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
void path_get_target_location(long object_index, s_actor_object_observation *target)
{
	long actor_index = actor_get_for_object(object_index);
	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);
		actor_update_path_location(actor_index);
		target->sector_index = actor->path_location.sector_index;
		target->path_position = actor->path_location.point;
	}
	else if (target->vehicle_index != NONE)
	{
		path_find_root_ground_point(target->vehicle_index, &target->sector_index, (s_location_view *)&target->path_position);
	}
	else
	{
		path_find_root_ground_point(object_index, &target->sector_index, (s_location_view *)&target->path_position);
	}
}

// Updates the cached path location of a prop observation. Perceived and just-lost props refresh from
// the object unless the root cannot update ground contact and a cached location exists.
// Other states probe the observed position only when uncached.
// @retail 0x26c2d0
void __stdcall prop_update_path_location(long prop_ref_index)
{
	s_prop_datum *node = (s_prop_datum *)(g_prop_references->data +
		(prop_ref_index & 0xffff) * (long)sizeof(s_prop_datum));
	s_actor_object_observation *observation = prop_state_get_from_ref(node);
	// The prop's perception state is read with a two-byte load to match the original's code.
	// A direct field read also loads the detection levels.
	short perception_state = *(short *)((byte *)node + (long)offsetof(s_prop_datum, state));

	if (perception_state >= _prop_perceived && perception_state <= _prop_just_lost)
	{
		long object_index = node->object_index;
		if (path_can_update_root_location(object_index) || !observation->is_path_location_valid)
		{
			path_get_target_location(object_index, observation);
			observation->is_path_location_valid = true;
		}
	}
	else if (!observation->is_path_location_valid)
	{
		s_evasion_structure *structure = (s_evasion_structure *)g_loaded_level_section;
		// Keep the pathfinding pointer beside the collision result for the original stack layout.
		struct
		{
			void *pathfinding;
			s_collision_test_result collision;
		} request;
		request.pathfinding = NULL;
		if (structure->pathfinding_count > 0)
			request.pathfinding = structure->pathfinding;
		request.collision.material_type = NONE;
		observation->sector_index = path_probe_ground_along_axis(g_real_math_up3d, &observation->position,
			(long *)&observation->path_position, &request.collision);
		observation->is_path_location_valid = true;
	}
}
