#ifndef HAVOK_MOTION_DESCRIPTION_H
#define HAVOK_MOTION_DESCRIPTION_H
// Havok (third-party physics library): an object built on havok_entity_get_description's that
// also keeps a motion (its position, rotation and velocities as vectors, an
// inverse mass in the last lane of one, two counters and the motion's kind
// through its own table) copies all of it into a description (havok_body_get_description) and
// back (havok_body_set_description).
#include "havok_world_object_descriptions.h"
#include <xmmintrin.h>

// the table and the plain fields come first, so that the table does not
// take 16 bytes as it would in a class holding vectors itself
class c_havok_motion_description_source
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual char slot_6() = 0;   // the motion's kind (4 to 7), not a truth value
	virtual void slot_7() = 0;
	virtual void slot_8() = 0;
	virtual void slot_9(void *out) = 0;

	char unknown4[0x14 - 0x4];
	long linear_damping;
	long angular_damping;
	char unknown1c[0x20 - 0x1c];
};

class c_havok_motion_export_view : public c_havok_motion_description_source
{
public:
	__m128 center_and_inverse_mass;
	__m128 orientation;
	__m128 linear_velocity;
	__m128 angular_velocity;
	char unknown60[0xb0 - 0x60];
	__m128 transform_translation;
};

class c_havok_deactivator_kind_query
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual void slot_6() = 0;
	virtual int slot_7() = 0;
};

struct s_havok_body_motion_description : s_havok_entity_description
{
	__m128 transform_translation;
	__m128 orientation;
	__m128 linear_velocity;
	__m128 angular_velocity;
	__m128 local_inertia_matrix[3];
	__m128 local_center_of_mass;
	float inertial_mass;
	long linear_damping;
	long angular_damping;
	long friction;
	long restitution;
	char dynamics_kind;
	char deactivator_type;
};

class c_havok_body_motion_view : public c_havok_entity_configuration
{
public:
	// fills the description from the object
	void havok_body_get_description(s_havok_body_motion_description *description) const;
	// sets the object from the description
	void havok_body_set_description(s_havok_body_motion_description const *description);
	void havok_body_apply_motion_settings(s_havok_body_motion_description const *description);
	// changes the motion's kind
	void havok_body_set_motion_type(int kind);
};

#endif
