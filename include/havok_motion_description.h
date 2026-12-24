// A rigid body description extends the entity settings with the pose, velocities and mass properties.
// The body stores inverse mass alongside the local centre, while the description records mass separately.

#ifndef HAVOK_MOTION_DESCRIPTION_H
#define HAVOK_MOTION_DESCRIPTION_H
#include "havok_world_object_descriptions.h"
#include <xmmintrin.h>

// The scalar base keeps the table pointer and damping fields together before the aligned vectors.
class c_havok_motion_description_source
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual char slot_6() = 0;   // This returns the motion kind, including 6 for keyframed and 7 for fixed.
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
	void havok_body_get_description(s_havok_body_motion_description *description) const;
	void havok_body_set_description(s_havok_body_motion_description const *description);
	void havok_body_apply_motion_settings(s_havok_body_motion_description const *description);
	void havok_body_set_motion_type(int kind);
};

#endif
