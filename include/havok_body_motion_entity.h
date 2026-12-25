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
	virtual void *get_type_descriptor();

	char unknown4[8 - 4];
	void *world;
	void *shape;
	long unknown10;
	// Collision queries use the block at motion offset 0x60, which includes the transform at 0x80.
	char *collision_motion;
	char unknown18[0x3c - 0x18];
	union { c_havok_body_motion *part; c_havok_body_motion_type *active_motion_object; };
	// This flag marks a fixed body (motion kind 7).
	bool is_immovable;
	char unknown41[3];
	// A null pointer means the body belongs to no simulation island.
	void *group;
	char unknown48[4];
	long friction;
	long restitution;
	char unknown54[0xa0 - 0x54];

	// Requests activation if the body belongs to an inactive island.
	void havok_body_activate_if_inactive();
};

#endif
