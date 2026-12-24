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

// Moves and turns an object; position and forward may each be null to leave that part alone. An object
// without a parent cannot go beyond 32768 units on any axis: the position is then refused and the result is
// false, but the rest is still done. update refreshes nodes and bounds, physics moves the physics body, and
// keep_partition leaves the object's cluster entries alone.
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
	if (physics)
	{
		bool no_position = position == 0;
		havok_object_sync_body_placement(object_index, no_position, force);
	}
	if (update)
		object_refresh_nodes_and_bounds(object_index);
	if (placed && !keep_partition)
		object_add_to_clusters(object_index, (long)location);
	return result;
}
