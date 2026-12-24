#include "base_definitions.h"
#include "globals.h"
#include "ai_object_iterators.h"
// @flags /O2 /arch:SSE /Gr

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
void actor_sample_object_motion(long arg_0, s_actor_object_sample *arg_1);

__forceinline s_swarm_perception_member *swarm_get_perception_member(s_handler_object_view *arg_0)
{
	s_swarm_perception_member *local_0;
	if (!arg_0->creature_controller_type)
		local_0 = (s_swarm_perception_member *)((byte *)arg_0 + arg_0->ai_offset);
	else
		local_0 = NULL;
	return local_0;
}

__forceinline s_handler_object_view *swarm_perception_iterator_next(s_ai_object_iterator *arg_0)
{
	s_handler_object_view *local_0 = NULL;
	if (arg_0->next_index != NONE)
	{
		local_0 = handler_object_get(arg_0->next_index);
		arg_0->index = arg_0->next_index;
		s_swarm_perception_member *local_1;
		if (!local_0->creature_controller_type && (local_1 = (s_swarm_perception_member *)((byte *)local_0 + local_0->ai_offset)) != NULL)
			arg_0->next_index = local_1->next_creature_index;
		else
			arg_0->next_index = NONE;
	}
	return local_0;
}

// Samples the motion of the creature closest to the given point and returns false if the swarm is empty.
// @retail 0x28fa60
bool swarm_sample_nearest_creature(long arg_0, point3f const *arg_1, s_actor_object_sample *arg_2)
{
	s_ai_object_iterator local_0;
	s_perception_datum *volatile local_11 = perception_get(arg_0);
	real local_1 = 3.4028234663852886e+38f;
	bool result = false;
	local_0.next_index = perception_get(arg_0)->object_index;
	dword local_2 = NONE;
	s_handler_object_view *local_3;
	while ((local_3 = swarm_perception_iterator_next(&local_0)) != NULL)
	{
		s_swarm_perception_member *local_4 = swarm_get_perception_member(local_3);
		real local_5 = arg_1->x - local_4->position.x;
		real local_8 = local_5 * local_5;
		real local_6 = arg_1->y - local_4->position.y;
		local_8 += local_6 * local_6;
		real local_7 = arg_1->z - local_4->position.z;
		local_8 = local_8 + (local_7 * local_7);
		if (local_1 > local_8)
		{
			local_1 = local_8;
			local_2 = local_0.index;
		}
	}
	if (NONE != local_2)
	{
		actor_sample_object_motion(local_2, arg_2);
		result = true;
	}
	return result;
}

__forceinline real swarm_target_distance_squared(point3f const *arg_0, point3f const *arg_1)
{
	vector3f local_0 = { arg_0->x - arg_1->x, arg_0->y - arg_1->y, arg_0->z - arg_1->z };
	real local_1 = local_0.k * local_0.k;
	local_1 += local_0.i * local_0.i;
	local_1 += local_0.j * local_0.j;
	return local_1;
}

// Chooses a nearby creature to track, favoring the current target if unattached and penalizing attached ones.
// @retail 0x28fb50
long swarm_choose_tracked_creature(long arg_0, s_swarm_observer_context const *arg_1, long arg_2)
{
	long local_2 = NONE;
	s_ai_object_iterator local_0;
	local_0.next_index = perception_get(arg_0)->object_index;
	real local_1 = 3.4028234663852886e+38f;
	s_handler_object_view *local_3;
	while ((local_3 = swarm_perception_iterator_next(&local_0)) != NULL)
	{
		s_swarm_perception_member *local_4 = swarm_get_perception_member(local_3);
		real local_8 = swarm_target_distance_squared(&arg_1->position, &local_4->position);
		if (local_4->attachment_flags & 1)
			local_8 *= 2.25f;
		else if (local_0.index == arg_2)
			local_8 *= 0.36000001430511475f;
		if (local_1 > local_8)
		{
			local_1 = local_8;
			local_2 = local_0.index;
		}
	}
	return local_2;
}
