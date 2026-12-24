// @flags /O2 /arch:SSE /Gr
/* Moves an object: sets its position and orientation, and its physics, nodes and clusters follow. */

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"

struct s_object_move_view
{
	long definition_index;
	dword flags;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x64 - 0x18];
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown88[0xd4 - 0x88];
	long havok_component_index;
};

struct s_object_move_header
{
	byte unknown00[8];
	s_object_move_view *object;
};

#define OBJECT_MOVE_GET(index) (((s_object_move_header *)g_object_headers->data)[(index) & 0xffff].object)

void simulation_entity_mark_changed(long index, dword mask);
void __stdcall object_remove_from_clusters(long object_index);
void __stdcall object_add_to_clusters(long object_index, long location);
void __stdcall object_refresh_nodes_and_bounds(long object_index);
void havok_object_sync_body_placement(long object_index, bool position_unchanged, bool force);

// A null position leaves the object in place. A null forward preserves orientation, otherwise up is required.
// For an object without a parent, any coordinate outside [-32768, 32768] rejects only the position and
// makes the call return false. The requested physics, node and cluster updates still run.
// @retail 0xb7430
bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition)
{
	s_object_move_view *object = OBJECT_MOVE_GET(object_index);
	bool placed = (object->flags & 0x100) != 0;
	bool result = true;
	if (placed && !keep_partition)
		object_remove_from_clusters(object_index);
	if (position)
	{
		if (object->parent_index == NONE &&
			!(position->x >= -32768.0f && 32768.0f >= position->x && position->y >= -32768.0f &&
				32768.0f >= position->y && position->z >= -32768.0f && 32768.0f >= position->z))
			result = false;
		else
		{
			object->position = *position;
			s_object_move_view *current = OBJECT_MOVE_GET(object_index);
			if (current->havok_component_index != NONE)
				simulation_entity_mark_changed(current->havok_component_index, 2);
		}
	}
	if (forward)
	{
		object->forward = *forward;
		object->up = *up;
		object = OBJECT_MOVE_GET(object_index);
		if (object->havok_component_index != NONE)
			simulation_entity_mark_changed(object->havok_component_index, 4);
	}
	// Physics treats the position as unchanged only for a null pointer, even if the move was rejected.
	if (physics)
	{
		bool no_position = position == 0;
		havok_object_sync_body_placement(object_index, no_position, force);
	}
	// update refreshes nodes and bounds. keep_partition preserves the original cluster entries.
	if (update)
		object_refresh_nodes_and_bounds(object_index);
	if (placed && !keep_partition)
		object_add_to_clusters(object_index, (long)location);
	return result;
}
