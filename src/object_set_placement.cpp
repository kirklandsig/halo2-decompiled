// @flags /O2 /arch:SSE /Gr
/* Moves an object: sets its position and orientation, and its physics, nodes and clusters follow. */

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "object_set_placement.h"
#include "simulation_entity_create.h"
#include "simulation_object_state.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "havok_object_transform.h"
#include "object_datum.h"
#include "object_lifecycle.h"

#define k_minimum_world_coordinate -32768.0f
#define k_maximum_world_coordinate 32768.0f

// A null position leaves the object in place. A null forward preserves orientation, otherwise up is required.
// For an object without a parent, any coordinate outside [-32768, 32768] rejects only the position and
// makes the call return false. The requested physics, node and cluster updates still run.
// Rejoining clusters can mark the object for deletion.
// @retail 0xb7430
bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	bool in_clusters = (object->object_flags & k_object_in_clusters_flag) != 0;
	bool result = true;
	if (in_clusters && !keep_partition)
		object_remove_from_clusters(object_index);
	if (position)
	{
		if (object->parent_index == NONE &&
			!(position->x >= k_minimum_world_coordinate && k_maximum_world_coordinate >= position->x &&
				position->y >= k_minimum_world_coordinate && k_maximum_world_coordinate >= position->y &&
				position->z >= k_minimum_world_coordinate && k_maximum_world_coordinate >= position->z))
			result = false;
		else
		{
			object->position = *position;
			s_object_common_datum *current = OBJECT_DATUM_AT(object_index);
			if (current->replication_entity_index != NONE)
				simulation_entity_mark_changed(current->replication_entity_index, k_object_position_flag);
		}
	}
	if (forward)
	{
		object->forward = *forward;
		object->up = *up;
		object = OBJECT_DATUM_AT(object_index);
		if (object->replication_entity_index != NONE)
			simulation_entity_mark_changed(object->replication_entity_index, k_object_orientation_flag);
	}
	// Physics treats the position as unchanged only for a null pointer, even if the move was rejected.
	// force allows updates to bodies that require an explicit sync. A block on placement still takes precedence.
	if (physics)
	{
		bool no_position = position == 0;
		havok_object_sync_body_placement(object_index, no_position, force);
	}
	// update refreshes nodes and bounds. keep_partition preserves the original cluster entries.
	if (update)
		object_refresh_nodes_and_bounds(object_index);
	if (in_clusters && !keep_partition)
		object_add_to_clusters(object_index, (long)location);
	return result;
}
