/* When an actor updates what it knows about an object, it takes one sample of the object and one of itself.
   It measures distance to the object's known position and judges approach from the velocity
   of the object's outermost parent toward the actor. A swarm can use one creature as the observer. */

#ifndef PROP_TRACKING_SAMPLES_H
#define PROP_TRACKING_SAMPLES_H

#include "props.h"
#include "object_queries.h"

/* prop_sample_object_motion records the object's world position and the location and velocity
   of its outermost parent. A unit or creature uses its head marker as the sight point.
   If the marker is missing, a unit uses its first model node and a creature uses the center
   of its bounds. Other objects use their world position. */
struct s_prop_motion_sample
{
	point3f sight_point;
	point3f position;
	byte unused_facing[0xc]; /* Left untouched. Only s_actor_perception_origin supplies a facing here. */
	union
	{
		s_location location;
		struct
		{
			long leaf_index;
			long cluster_and_bsp; /* The sampler copies both shorts together. */
		};
	};
	vector3f velocity;
};
CHECK_SIZE(s_prop_motion_sample, 0x38);
CHECK_OFFSET(s_prop_motion_sample, location.cluster_index, 0x28);

/* The observer sample begins at head_position in the actor record. A swarm supplies the same
   fields from a single creature. The observing creature uses its world position as its sight point. */
struct s_actor_perception_origin
{
	point3f sight_point;
	point3f position;
	vector3f object_forward; /* Facing copied by actor_sample_object_motion. */
	s_location location;
	vector3f velocity;
};
CHECK_SIZE(s_actor_perception_origin, 0x38);
CHECK_OFFSET(s_actor_perception_origin, sight_point, 0);
CHECK_OFFSET(s_actor_perception_origin, position, 0xc);
CHECK_OFFSET(s_actor_perception_origin, object_forward, 0x18);
CHECK_OFFSET(s_actor_perception_origin, location.cluster_index, 0x28);
CHECK_OFFSET(s_actor_perception_origin, velocity, 0x2c);

/* Fills the observer sample and returns true. Uses the actor's own sample unless it has
   a swarm. In that case it uses the creature nearest the given point. Returns false
   without writing a sample if no creature is found. */
bool __stdcall actor_get_perception_origin(
	long actor_index, s_actor_perception_origin *sample, point3f const *point);

/* Updates the distance to the prop, checks for hazards and scores the prop if tracked.
   A sleeping actor does nothing. force allows an observation without detection but cannot
   refresh the same observation twice in a tick. With null motion, a fresh observation
   samples the object itself. */
void __stdcall prop_ref_update_tracking(
	long actor_index, long prop_ref_index, s_actor_perception_origin *context,
	s_prop_motion_sample *motion, bool force);

#endif
