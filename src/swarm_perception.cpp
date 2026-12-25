// @flags /O2 /arch:SSE /Gr
// Selects a creature to represent a swarm when sampling motion or tracking a target.

#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"
#include "swarm_perception.h"
#include "actor_unit_management.h"

#define k_swarm_creature_attached_flag 1
#define k_maximum_real 3.4028234663852886e+38f
#define k_swarm_attached_distance_squared_scale 2.25f
#define k_swarm_tracked_distance_squared_scale 0.36000001430511475f

// The swarm data of a creature. swarm.h has it as s_object_ai_data. Bit 0x1 of the flags is set while the
// creature has a parent.
struct s_swarm_perception_member
{
	word attachment_flags;
	byte field_2[0xa];
	long next_creature_index;
	long field_10;
	point3f position;
};

struct s_swarm_observer_context
{
	byte field_0[0xc];
	point3f position;
};

__forceinline s_swarm_perception_member *swarm_get_perception_member(s_handler_object_view *object)
{
	s_swarm_perception_member *member;
	if (!object->unit_flags)
		member = (s_swarm_perception_member *)((byte *)object + object->ai_offset);
	else
		member = NULL;
	return member;
}

// The inline form of swarm_creature_iterator_next.
__forceinline s_handler_object_view *swarm_perception_iterator_next(s_ai_object_iterator *iterator)
{
	s_handler_object_view *object = NULL;
	if (iterator->next_index != NONE)
	{
		object = handler_object_get(iterator->next_index);
		iterator->index = iterator->next_index;
		s_swarm_perception_member *member;
		if (!object->unit_flags && (member = (s_swarm_perception_member *)((byte *)object + object->ai_offset)) != NULL)
			iterator->next_index = member->next_creature_index;
		else
			iterator->next_index = NONE;
	}
	return object;
}

// Samples the motion of the creature nearest to a point. Returns false if the swarm is empty. The volatile
// pointer, which nothing reads, matches the original's code.
// @retail 0x28fa60
bool swarm_sample_nearest_creature(long swarm_handle, point3f const *point, s_actor_object_sample *sample)
{
	s_ai_object_iterator iterator;
	s_swarm *volatile swarm = swarm_get(swarm_handle);
	real nearest_distance_squared = k_maximum_real;
	bool result = false;
	iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
	dword nearest_index = NONE;
	s_handler_object_view *object;
	while ((object = swarm_perception_iterator_next(&iterator)) != NULL)
	{
		s_swarm_perception_member *member = swarm_get_perception_member(object);
		real offset_x = point->x - member->position.x;
		real distance_squared = offset_x * offset_x;
		real offset_y = point->y - member->position.y;
		distance_squared += offset_y * offset_y;
		real offset_z = point->z - member->position.z;
		distance_squared = distance_squared + (offset_z * offset_z);
		if (nearest_distance_squared > distance_squared)
		{
			nearest_distance_squared = distance_squared;
			nearest_index = iterator.index;
		}
	}
	if (NONE != nearest_index)
	{
		actor_sample_object_motion(nearest_index, sample);
		result = true;
	}
	return result;
}

__forceinline real swarm_target_distance_squared(point3f const *observer_position, point3f const *creature_position)
{
	vector3f offset = { observer_position->x - creature_position->x, observer_position->y - creature_position->y, observer_position->z - creature_position->z };
	real distance_squared = offset.k * offset.k;
	distance_squared += offset.i * offset.i;
	distance_squared += offset.j * offset.j;
	return distance_squared;
}

// Returns the nearest creature after weighting distances, or NONE for an empty swarm.
// Attached creatures count as 1.5 times as far away. Only an unattached creature gets the
// 0.6 distance multiplier for being the current target.
// @retail 0x28fb50
long swarm_choose_tracked_creature(long swarm_handle, s_swarm_observer_context const *observer, long tracked_index)
{
	long chosen_index = NONE;
	s_ai_object_iterator iterator;
	iterator.next_index = swarm_get(swarm_handle)->first_creature_index;
	real chosen_distance_squared = k_maximum_real;
	s_handler_object_view *object;
	while ((object = swarm_perception_iterator_next(&iterator)) != NULL)
	{
		s_swarm_perception_member *member = swarm_get_perception_member(object);
		real distance_squared = swarm_target_distance_squared(&observer->position, &member->position);
		if (member->attachment_flags & k_swarm_creature_attached_flag)
			distance_squared *= k_swarm_attached_distance_squared_scale;
		else if (iterator.index == tracked_index)
			distance_squared *= k_swarm_tracked_distance_squared_scale;
		if (chosen_distance_squared > distance_squared)
		{
			chosen_distance_squared = distance_squared;
			chosen_index = iterator.index;
		}
	}
	return chosen_index;
}
