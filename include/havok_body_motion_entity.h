// A rigid body: a physics entity with a motion, which holds its pose, velocities and mass.
// Havok is a third-party physics library.
#ifndef HAVOK_BODY_MOTION_ENTITY_H
#define HAVOK_BODY_MOTION_ENTITY_H
#include "havok_tagged_objects.h"

class c_havok_body_motion;
class c_havok_body_motion_type;

class c_havok_rigid_body : public c_havok_physics_entity
{
public:
	c_havok_rigid_body(s_havok_body_description const *description);
	virtual ~c_havok_rigid_body();
	virtual void *v3();

	char unknown4[8 - 4];
	void *world;
	void *shape;
	long unknown10;
	// the motion from its offset 0x60 on, which holds the transform that collision queries use
	char *collision_motion;
	char unknown18[0x3c - 0x18];
	union { c_havok_body_motion *part; c_havok_body_motion_type *active_motion_object; };
	// set for a fixed body (motion kind 7)
	bool kind_7;
	char unknown41[3];
	// the simulation island that the body is in, if any
	void *group;
	char unknown48[4];
	long friction;
	long restitution;
	char unknown54[0xa0 - 0x54];

	// wakes the body when it is asleep in an island
	void havok_body_activate_if_inactive();
};

#endif
