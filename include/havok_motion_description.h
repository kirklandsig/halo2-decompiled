/* A rigid body description extends the entity settings with the pose, velocities and mass properties.
   The body stores inverse mass alongside the local centre, while the description records mass separately. */

#ifndef HAVOK_MOTION_DESCRIPTION_H
#define HAVOK_MOTION_DESCRIPTION_H
#include "havok_world_object_descriptions.h"
#include <xmmintrin.h>

enum { k_havok_motion_sweep_and_rotation_bytes = 0xb0 - 0x60 };

/* The scalar base keeps the table pointer and damping fields together before the aligned vectors. */
class c_havok_motion_description_source
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;

	/* Return the current motion kind. */
	virtual char slot_6() = 0;
	virtual void slot_7() = 0;
	virtual void slot_8() = 0;

	/* Write the inertia matrix in body coordinates. */
	virtual void slot_9(void *local_inertia) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
	long solver_body_offset;
	float sweep_radius;
	float inverse_inertia;

	/* Damping rates per second, copied as floating-point bits. */
	long linear_damping;
	long angular_damping;
	char unknown1c[0x20 - 0x1c];
};

/* The body reads its pose, velocities and inverse mass from its current motion. */
class c_havok_motion_export_view : public c_havok_motion_description_source
{
public:
	__m128 center_and_inverse_mass;
	__m128 orientation; /* World rotation as a quaternion. */
	__m128 linear_velocity; /* World units per second. */
	__m128 angular_velocity; /* Radians per second about world axes. */
	char sweep_and_rotation[k_havok_motion_sweep_and_rotation_bytes]; /* Two centres and three matrix columns. */
	__m128 transform_translation;
};

/* The body asks its deactivator which sleep policy to export. */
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

	/* Return the deactivator type used by the body description. */
	virtual int slot_7() = 0;
};

/* Creation and updates share these fields. The creation view in havok_body_motion_selection.cpp
   reads damping as floats. Updates copy the same words as bits.
   The factory and motion selection views of s_havok_body_description read floats directly. */
struct s_havok_body_motion_description : s_havok_entity_description
{
	__m128 transform_translation;
	__m128 orientation; /* World rotation as a quaternion. */
	__m128 linear_velocity; /* World units per second. */
	__m128 angular_velocity; /* Radians per second about world axes. */
	__m128 local_inertia_matrix[k_havok_matrix_columns];
	__m128 local_center_of_mass; /* Export also copies inverse mass into the fourth lane. */
	float inertial_mass;

	/* Creation reads damping rates as floats. Import and export copy their bits. */
	union { long linear_damping_bits; float linear_damping; };
	union { long angular_damping_bits; float angular_damping; };

	/* Material coefficients copied as floating-point bits. */
	long friction;
	long restitution;

	/* 1 accepts any dynamic motion. Creation chooses sphere or diagonal by inertia.
	   An update keeps the current dynamic kind or restores the saved one.
	   2 sphere, 3 scaled sphere, 4 diagonal, 5 mean velocity, 6 keyframed, 7 fixed. */
	char dynamics_kind;
	char deactivator_type; /* 1 keeps the body awake, 2 tests its motion. Other values leave the choice alone. */
};

/* The game builds the same description with its own vector types in havok_rigid_body_factory.cpp
   and havok_bsp_rigid_body.cpp. Those views also release the temporary property list. */
struct s_havok_body_description : s_havok_body_motion_description
{
	s_havok_body_description();
};
CHECK_SIZE(s_havok_body_description, 0xc0);
CHECK_OFFSET(s_havok_body_description, transform_translation, 0x20);
CHECK_OFFSET(s_havok_body_description, local_inertia_matrix, 0x60);
CHECK_OFFSET(s_havok_body_description, linear_damping, 0xa4);
CHECK_OFFSET(s_havok_body_description, dynamics_kind, 0xb4);

/* The rigid body owns the motion and refers to the deactivator selected by its description. */
class c_havok_body_motion_view : public c_havok_entity_configuration
{
public:
	/* Start with an empty property list. Export appends the body's properties and copies its pose and settings.
	   Zero inverse mass gives zero mass. A missing deactivator gives type 1. */
	void havok_body_get_description(s_havok_body_motion_description *description) const;

	/* Apply entity and motion settings while keeping the current shape, broad phase type and pose. */
	void havok_body_set_description(s_havok_body_motion_description const *description);

	/* Select motion first. Fixed bodies take only friction and restitution. Keyframed bodies skip mass,
	   inertia and centre of mass. A sleeping body requests activation before each velocity change. */
	void havok_body_apply_motion_settings(s_havok_body_motion_description const *description);

	/* Keep a matching kind. Fixed and keyframed bodies need a saved motion to resume dynamics.
	   The world removes and reinserts the body when its fixed status changes. */
	void havok_body_set_motion_type(int kind);
};

#endif
