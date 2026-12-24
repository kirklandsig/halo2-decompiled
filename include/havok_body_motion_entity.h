#ifndef HAVOK_BODY_MOTION_ENTITY_H
#define HAVOK_BODY_MOTION_ENTITY_H
#include "havok_tagged_objects.h"

class c_havok_body_motion;
class c_havok_body_motion_type;

// the object: built on the one 0x30beb0 builds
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
	char *collision_motion;
	char unknown18[0x3c - 0x18];
	union { c_havok_body_motion *part; c_havok_body_motion_type *active_motion_object; };
	bool kind_7;
	char unknown41[3];
	void *group;
	char unknown48[4];
	long friction;
	long restitution;
	char unknown54[0xa0 - 0x54];

	// 0x30bc60 called when 0x30bc40 says false and field_44 is set
	void havok_body_activate_if_inactive();
};

#endif
