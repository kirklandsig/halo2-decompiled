/* A rigid body keeps its collision shape and a motion that supplies its pose, velocity and mass. */

#ifndef HAVOK_BODY_MOTION_ENTITY_H
#define HAVOK_BODY_MOTION_ENTITY_H

#include "havok_tagged_objects.h"

class c_havok_body_motion;
class c_havok_body_motion_type;

/* The body owns its current motion. A fixed or keyframed motion can retain the dynamic one it replaced. */
class c_havok_rigid_body : public c_havok_physics_entity
{
public:
	c_havok_rigid_body(s_havok_body_description const *description);
	virtual ~c_havok_rigid_body();
	virtual void *get_type_descriptor();

	char unknown4[8 - 4];
	void *world;  /* Null while detached. */
	void *shape;
	long shape_key;  /* NONE for the root shape. */
	/* Collision queries use the placement inside the current motion. */
	char *collision_motion;
	char unknown18[0x3c - 0x18];
	union
	{
		c_havok_body_motion *part;
		c_havok_body_motion_type *active_motion_object;
	};
	/* Motion changes set this for fixed bodies. */
	bool is_immovable;
	char unknown41[3];
	/* Null outside a simulation island. */
	void *group;
	char unknown48[4];
	/* Friction and restitution hold the bit patterns of floating-point coefficients. */
	long friction;
	long restitution;
	char unknown54[0xa0 - 0x54];

	/* Requests activation if the body belongs to an inactive island. */
	void havok_body_activate_if_inactive();
};

#endif
