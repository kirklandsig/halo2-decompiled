// @flags /O2 /arch:SSE /Gr
// How one creature stands for a whole swarm: the one from whose place the swarm's actor perceives, and the
// one that another actor tracks.

#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"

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

struct s_actor_object_sample;
void actor_sample_object_motion(long object_index, s_actor_object_sample *sample);

__forceinline s_swarm_perception_member *swarm_get_perception_member(s_handler_object_view *object)
{
	s_swarm_perception_member *member;
	if (!object->creature_controller_type)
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
		if (!object->creature_controller_type && (member = (s_swarm_perception_member *)((byte *)object + object->ai_offset)) != NULL)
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
	s_perception_datum *volatile swarm = perception_get(swarm_handle);
	real nearest_distance_squared = 3.4028234663852886e+38f;
	bool result = false;
	iterator.next_index = perception_get(swarm_handle)->object_index;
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

// Chooses the creature of a swarm that an observer tracks: the nearest one, where a creature that rides a
// parent counts as 1.5 times as far away as it is, and otherwise the one tracked so far as 0.6 times as far.
// @retail 0x28fb50
long swarm_choose_tracked_creature(long swarm_handle, s_swarm_observer_context const *observer, long tracked_index)
{
	long chosen_index = NONE;
	s_ai_object_iterator iterator;
	iterator.next_index = perception_get(swarm_handle)->object_index;
	real chosen_distance_squared = 3.4028234663852886e+38f;
	s_handler_object_view *object;
	while ((object = swarm_perception_iterator_next(&iterator)) != NULL)
	{
		s_swarm_perception_member *member = swarm_get_perception_member(object);
		real distance_squared = swarm_target_distance_squared(&observer->position, &member->position);
		if (member->attachment_flags & 1)
			distance_squared *= 2.25f;
		else if (iterator.index == tracked_index)
			distance_squared *= 0.36000001430511475f;
		if (chosen_distance_squared > distance_squared)
		{
			chosen_distance_squared = distance_squared;
			chosen_index = iterator.index;
		}
	}
	return chosen_index;
}
