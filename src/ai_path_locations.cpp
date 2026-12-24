// @flags /O2 /Gr
/* Finds where objects, actors and props stand for pathfinding: the sector and the point on the ground. The
   location of an actor or a prop is kept until it is marked as out of date. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"

/* the object as path_find_root_ground_point reads it */
struct s_location_object
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x30 - 0x18];
	point3f center;
	byte unknown3c[0xaa - 0x3c];
	char type;
};

struct s_location_object_header
{
	byte unknown0[8];
	s_location_object *object;
};

/* the loaded part of the level (g_loaded_level_section) with its pathfinding data */
struct s_location_structure_view
{
	byte unknown00[0xc4];
	long pathfinding_count;
	void *pathfinding;
};

#define LOCATION_OBJECT(index) (((s_location_object_header *)g_object_headers->data)[(index) & 0xffff].object)

void biped_get_ground_location(long object_index, long *unknown, long *location_index, point3f *point, long *a, long *b);
void vehicle_get_ground_location(long object_index, long *unknown, long *location_index, point3f *point, long *a, long *b);
bool path_point_from_ground_contact(point3f const *point, long object_index, long marker, s_path_node_position *node_point);
long path_probe_ground_along_axis(vector3f const *up, point3f const *point, long *unknown, s_collision_test_result *collision);

// Finds the ground under an object, or under the last of its parents if it is attached: the sector (NONE if
// there is none) and, if location is given, the point. Bipeds (0) and vehicles (1) know what they stand on;
// for any other object the ground is probed below its center.
// @retail 0x26bfa0
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location)
{
	long result;
	long root = NONE;
	long query_object;
	long query_marker;
	point3f query_point;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = LOCATION_OBJECT(object_index)->parent_index;
	}

	s_location_object *object = LOCATION_OBJECT(root);

	result = NONE;
	query_object = NONE;
	query_marker = NONE;

	switch (object->type)
	{
	case 0:
	{
		biped_get_ground_location(root, 0, &result, &query_point, &query_object, &query_marker);
		if (location)
		{
			if (result != NONE)
			{
				path_point_from_ground_contact(&query_point, query_object, query_marker, &location->point);
			}
			else
			{
				location->point.point = query_point;
				location->point.output_index = NONE;
			}
		}
		break;
	}
	case 1:
	{
		vehicle_get_ground_location(root, 0, &result, &query_point, &query_object, &query_marker);
		if (location)
		{
			if (result != NONE)
			{
				path_point_from_ground_contact(&query_point, query_object, query_marker, &location->point);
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
			/* Written this way to match the original's code. */
			point3f query_point;
			s_location_structure_view *structure = (s_location_structure_view *)g_loaded_level_section;

			if (structure->pathfinding_count > 0 && structure->pathfinding)
			{
				struct { s_collision_test_result collision; } contact;

				query_point = object->center;
				contact.collision.surface_type_index = NONE;
				result = path_probe_ground_along_axis(g_real_math_up3d, &query_point, (long *)location, &contact.collision);
			}
		}
		break;
	}
	if (location_index)
	{
		*location_index = result;
	}
}

/* the actor fields with its location, which location_valid marks as up to date */
struct s_actor_location_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x229 - 0x1c];
	bool uses_flight_paths;
	byte unknown22a[0x238 - 0x22a];
	point3f position;
	byte unknown244[0x26c - 0x244];
	long vehicle_index;
	byte unknown270[0x278 - 0x270];
	bool location_valid;
	byte unknown279[0x27c - 0x279];
	s_location_view location;
};

void ai_object_get_position(long object_index, point3f *position);
bool path_can_update_root_location(long object_index);

// Brings the actor's location up to date, once until location_valid is cleared again. An actor that flies
// gets the position of its vehicle or unit and no sector. While the unit of an actor on foot is in the air,
// the location is the actor's position, also without a sector.
// @retail 0x26c180
void actor_update_path_location(long actor_index)
{
	s_actor_location_view *actor = (s_actor_location_view *)actor_get(actor_index);

	if (!actor->location_valid)
	{
		actor->location.point.point = actor->position;
		actor->location_valid = true;
		actor->location.point.output_index = NONE;
		actor->location.sector_index = NONE;
		if (actor->uses_flight_paths)
		{
			long object_index = actor->vehicle_index;

			if (object_index == NONE)
			{
				object_index = actor->unit_index;
			}
			ai_object_get_position(object_index, &actor->location.point.point);
		}
		else if (actor->vehicle_index != NONE)
		{
			path_find_root_ground_point(actor->vehicle_index, &actor->location.sector_index, &actor->location);
		}
		else
		{
			long unit_index = actor->unit_index;

			if (unit_index != NONE && path_can_update_root_location(unit_index))
			{
				path_find_root_ground_point(unit_index, &actor->location.sector_index, &actor->location);
			}
		}
	}
}

bool biped_can_update_ground_location(long object_index);

// Tells whether the actor's location can be worked out now. It cannot for an actor on foot whose biped is
// in the air.
// @retail 0x26c120
bool actor_can_update_path_location(long actor_index)
{
	s_actor_location_view *actor = (s_actor_location_view *)actor_get(actor_index);
	if (!actor->uses_flight_paths && actor->vehicle_index == NONE)
	{
		long object_index = actor->unit_index;
		if (object_index != NONE && ((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].type == 0)
			return biped_can_update_ground_location(object_index);
	}
	return true;
}

/* The observations of a prop (s_actor_object_observation). object_index is the vehicle that the object is
   in. */
struct s_location_target_view
{
	byte unknown00[0x3c];
	long object_index;
	byte unknown40[4];
	long location_index;
	s_location_view location;
};

long actor_get_for_object(long object_index);

// Finds the location of an object for the observations of a prop: that of its actor if it has one, else the
// ground under its vehicle or under the object itself.
// @retail 0x26c240
void path_get_target_location(long object_index, s_location_target_view *target)
{
	long actor_index = actor_get_for_object(object_index);
	if (actor_index != NONE)
	{
		s_actor_location_view *actor = (s_actor_location_view *)actor_get(actor_index);
		actor_update_path_location(actor_index);
		target->location_index = actor->location.sector_index;
		target->location.point = actor->location.point;
	}
	else if (target->object_index != NONE)
	{
		path_find_root_ground_point(target->object_index, &target->location_index, &target->location);
	}
	else
	{
		path_find_root_ground_point(object_index, &target->location_index, &target->location);
	}
}

// Brings the location of a prop up to date. While the actor has contact (reference state 1 or 2) it comes
// from the object; while that is in the air, an older location is kept. Otherwise the ground is probed once
// at the place where the object was last observed. prop_index is the actor's reference to the prop.
// @retail 0x26c2d0
void __stdcall prop_update_path_location(long prop_index)
{
 s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (prop_index & 0xffff) * 0x3c);
 struct s_prop_location_cache_view
 {
  long unknown00;
  point3f position;
  byte unknown10[0x44 - 0x10];
  long location_index;
  s_path_node_position location;
  bool valid;
 };
 s_prop_location_cache_view *state = (s_prop_location_cache_view *)prop_state_get_from_ref((s_prop_datum *)node);
 short kind = *(short *)((byte *)node + 0x24);
 if (kind >= 1 && kind <= 2)
 {
  long object_index = *(long *)((byte *)node + 0x20);
  if (path_can_update_root_location(object_index) || !state->valid)
  {
   path_get_target_location(object_index, (s_location_target_view *)state);
   state->valid = true;
  }
 }
 else if (!state->valid)
 {
  s_location_structure_view *structure = (s_location_structure_view *)g_loaded_level_section;
  struct
  {
   void *pathfinding;
   s_collision_test_result collision;
  } request;
  request.pathfinding = 0;
  if (structure->pathfinding_count > 0)
   request.pathfinding = structure->pathfinding;
  request.collision.surface_type_index = NONE;
  state->location_index = path_probe_ground_along_axis(g_real_math_up3d, &state->position, (long *)&state->location, &request.collision);
  state->valid = true;
 }
}

