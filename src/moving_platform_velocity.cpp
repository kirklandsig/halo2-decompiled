// @flags /O2 /arch:SSE /Gr
/* Movement and aiming use the velocities that platform_update_motion records in g_object_carrier_list.
   The contribution from rotation increases with distance from the platform's axis. */

#include "base_definitions.h"
#include "globals.h"
#include "object_carrier_list.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "moving_platform_velocity.h"
#include "simulation_entity_create.h"

// Walk the parents here to keep this lookup inline.
static inline long object_get_root_parent(long object_index)
{
	long parent_index = NONE;

	while (object_index != NONE)
	{
		parent_index = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}
	return parent_index;
}

// The root parent identifies the platform for this tick or the last. The object's own world
// position determines the velocity due to rotation. Callers can require the rotates_riders flag.
// If no active platform qualifies, the output stays unchanged.
// @retail 0x109e00
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool require_rotates_riders)
{
	s_object_common_datum *root = OBJECT_DATUM_AT(object_get_root_parent(object_index));
	bool result = false;

	if (TEST_FIELD_BIT(root->was_carried_by_platform) || TEST_FIELD_BIT(root->carried_by_platform))
	{
		long platform_index = root->platform_index;

		for (long i = 0; i < g_object_carrier_list->object_count; i++)
		{
			if (g_object_carrier_list->object_indices[i] == platform_index &&
				(!require_rotates_riders || TEST_FIELD_BIT(((s_object_definition *)
					g_tag_instances[OBJECT_DATUM_AT(platform_index)->definition_index & 0xffff].bytes)->rotates_riders)))
			{
				s_object_carrier_list_entry *entry = &g_object_carrier_list->entries[i];

				if (entry->active)
				{
					point3f position;

					object_get_world_position(object_index, &position);
					carrier_point_velocity(&entry->center, &entry->linear_velocity,
						&entry->angular_velocity, &position, velocity);
					result = true;
				}
			}
		}
	}
	return result;
}

// Even an inactive slot returns its stored linear velocity.
// A reused slot can still hold the previous carrier's velocity, as in the original.
// @retail 0x109fd0
bool platform_get_velocity(long object_index, vector3f *velocity)
{
	// The extra reference matches the original's code.
	long const *object_index_reference = &object_index;
	bool result = false;

	if ((*object_index_reference) != NONE)
	{
		for (long i = 0; i < g_object_carrier_list->object_count; i++)
		{
			if (g_object_carrier_list->object_indices[i] == (*object_index_reference))
			{
				s_object_carrier_list_entry const *entry = g_object_carrier_list->entries + i;
				*velocity = entry->linear_velocity;
				result = true;
				break;
			}
		}
	}
	return result;
}
