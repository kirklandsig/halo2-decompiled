// @flags /O2 /arch:SSE /Gr
/* MOVING_PLATFORM_VELOCITY.CPP: queries of g_object_carrier_list's object list (unknown_108fd0.cpp):
   the moving objects whose velocity carries the objects attached to them */

#include "base_definitions.h"
#include "globals.h"
#include "object_list.h"

struct s_platform_definition_flags
{
	word unknown00;
	word : 7;
	word rotates_riders : 1;
	word : 8;
};

struct s_platform_rider_view
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0xb8 - 0x18];
	long platform_index;
	byte unknown0bc[0xc0 - 0xbc];
	word flag0 : 1;
	word was_carried_by_platform : 1;
	word is_carried_by_platform : 1;
	word : 13;
};

struct s_platform_rider_header
{
	byte unknown00[8];
	s_platform_rider_view *object;
};

#define PLATFORM_GET_OBJECT(index) (((s_platform_rider_header *)g_object_headers->data)[(index) & 0xffff].object)

point3f *object_get_world_position(long object_index, point3f *result);

static inline long object_get_root_parent(long object_index)
{
	long parent_index = NONE;

	while (object_index != NONE)
	{
		parent_index = object_index;
		object_index = PLATFORM_GET_OBJECT(object_index)->parent_index;
	}
	return parent_index;
}

// whether the object rides a listed moving object, and the velocity that object gives it
// @retail 0x109e00
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool definition_flag_required)
{
	s_platform_rider_view *root = PLATFORM_GET_OBJECT(object_get_root_parent(object_index));
	bool result = false;

	if (TEST_FIELD_BIT(root->was_carried_by_platform) || TEST_FIELD_BIT(root->is_carried_by_platform))
	{
		long platform_index = root->platform_index;

		for (long i = 0; i < g_object_carrier_list->object_count; i++)
		{
			if (g_object_carrier_list->object_indices[i] == platform_index &&
				(!definition_flag_required || TEST_FIELD_BIT(((s_platform_definition_flags *)g_tag_instances[PLATFORM_GET_OBJECT(platform_index)->definition_index & 0xffff].bytes)->rotates_riders)))
			{
				s_object_list_entry *entry = &g_object_carrier_list->entries[i];

				if (entry->active)
				{
					point3f position;

					object_get_world_position(object_index, &position);
					carrier_point_velocity(&entry->center, &entry->linear_velocity, &entry->angular_velocity, &position, velocity);
					result = true;
				}
			}
		}
	}
	return result;
}

// Gets the linear velocity of an object if it is one of the listed moving platforms.
// @retail 0x109fd0
bool platform_get_velocity(long object_index, vector3f *velocity)
{
	long const *object_index_reference = &object_index;
	bool result = false;

	if ((*object_index_reference) != NONE)
	{
		for (long i = 0; i < g_object_carrier_list->object_count; i++)
		{
			if (g_object_carrier_list->object_indices[i] == (*object_index_reference))
			{
				s_object_list_entry const *entry = g_object_carrier_list->entries + i;
				*velocity = entry->linear_velocity;
				result = true;
				break;
			}
		}
	}
	return result;
}
