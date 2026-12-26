/* The two samples from which an actor's knowledge of a prop is updated: where the prop is and how it moves,
   and where the actor perceives it from. */

#ifndef PROP_TRACKING_SAMPLES_H
#define PROP_TRACKING_SAMPLES_H

#include "props.h"
#include "object_queries.h"

/* A prop's object as prop_sample_object_motion measures it: the point to look at (the head of a unit or a
   creature) and the center, then the location and velocity of its outermost parent. */
struct s_prop_motion_sample
{
	point3f sight_point;
	point3f position;
	byte field_18[0xc];
	s_location location;
	vector3f velocity;
};

/* The place an actor perceives from: a copy of the actor's own state, or for a swarm a sample of one
   creature. */
struct s_actor_perception_origin
{
	point3f sight_point;
	point3f position;
	byte field_18[0xc];
	s_location location;
	vector3f velocity;
};
CHECK_SIZE(s_actor_perception_origin, 0x38);
CHECK_OFFSET(s_actor_perception_origin, sight_point, 0);
CHECK_OFFSET(s_actor_perception_origin, position, 0xc);
CHECK_OFFSET(s_actor_perception_origin, velocity, 0x2c);
CHECK_OFFSET(s_actor_perception_origin, location.cluster_index, 0x28);
CHECK_OFFSET(s_prop_motion_sample, location.cluster_index, 0x28);

/* point chooses the creature of a swarm: the one nearest to it. False if the swarm is empty. */
bool __stdcall actor_get_perception_origin(long actor_index, s_actor_perception_origin *sample, point3f const *point);
void __stdcall prop_ref_update_tracking(long actor_index, long prop_ref_index, s_actor_perception_origin *context, s_prop_motion_sample *motion, bool force);

#endif
