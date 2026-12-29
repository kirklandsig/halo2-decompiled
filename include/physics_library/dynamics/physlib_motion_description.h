/* A rigid body description extends the entity settings with the pose, velocities and mass properties.
   The body stores inverse mass alongside the local center, while the description records mass separately.
   A dynamic body responds to forces. A keyframed body follows prescribed velocities. */

#ifndef PHYSLIB_MOTION_DESCRIPTION_H
#define PHYSLIB_MOTION_DESCRIPTION_H
#include "physlib_world_object_descriptions.h"
#include <xmmintrin.h>

enum { k_physlib_motion_sweep_and_rotation_bytes = 0xb0 - 0x60 };

/* The head of a body's current motion, as the code that exports and applies descriptions sees it.
   The scalar base keeps the table pointer and damping fields together before the aligned vectors.
   Only kind and inertia are called here. The other entries mark positions in c_motion_dispatch
   and omit their arguments and return values. */
class c_physlib_motion_description_source
{
public:
	virtual void destroy() = 0;
	virtual void integrate() = 0;
	virtual void apply_accumulated() = 0;
	virtual void write_state() = 0;
	virtual void read_state() = 0;
	virtual void output_size() = 0;

	/* Return the current motion kind. */
	virtual char kind() = 0;
	virtual void set_mass() = 0;
	virtual void physlib_motion_set_inverse_mass() = 0;

	/* Write the inertia matrix in body coordinates. */
	virtual void inertia(void *local_inertia) = 0;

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
class c_physlib_motion_export_view : public c_physlib_motion_description_source
{
public:
	__m128 center_and_inverse_mass;
	__m128 orientation; /* World rotation as a quaternion. */
	__m128 linear_velocity; /* World units per second. */
	__m128 angular_velocity; /* Radians per second about world axes. */
	char sweep_and_rotation[k_physlib_motion_sweep_and_rotation_bytes]; /* Two centers and three matrix columns. */
	__m128 transform_translation;
};

/* The body asks its deactivator which sleep policy to export. Only kind is called here.
   The preceding entries mark the positions of the object operations and the two sleep tests. */
class c_physlib_deactivator_kind_query
{
public:
	virtual void destroy() = 0;
	virtual void copy_name() = 0;
	virtual void set_name() = 0;
	virtual void get_type_descriptor() = 0;
	virtual void add_referenced_object() = 0;
	virtual void physlib_body_can_sleep_strict() = 0;
	virtual void physlib_body_can_sleep_relaxed() = 0;

	/* Return the deactivator type used by the body description. */
	virtual int kind() = 0;
};

/* Creation and updates share these fields. The factory and motion selection code in
   physlib_body_motion_selection.cpp read damping as floats. Updates copy the same words as bits. */
struct s_physlib_body_motion_description : s_physlib_entity_description
{
	__m128 transform_translation;
	__m128 orientation; /* World rotation as a quaternion. */
	__m128 linear_velocity; /* World units per second. */
	__m128 angular_velocity; /* Radians per second about world axes. */
	__m128 local_inertia_matrix[k_physlib_matrix_columns];
	__m128 local_center_of_mass; /* Export also copies inverse mass into the fourth lane. */
	float inertial_mass;

	/* Creation reads damping rates as floats. Import and export copy their bits. */
	union { long linear_damping_bits; float linear_damping; };
	union { long angular_damping_bits; float angular_damping; };

	/* Material coefficients copied as floating-point bits. */
	long friction;
	long restitution;

	/* The kind of motion, an e_physlib_motion_kind from physlib_motion_kinds.h.
	   _physlib_motion_kind_any_dynamic accepts any dynamic motion. Creation then chooses between sphere and
	   diagonal inertia, and an update keeps the current dynamic kind or restores the saved one.
	   _physlib_motion_kind_scaled_sphere and _physlib_motion_kind_mean_velocity are the sphere and diagonal inertia
	   motions that keep the solver's mean velocities after a step instead of its final ones. */
	char dynamics_kind;

	/* c_physlib_shared_deactivator::_physlib_deactivator_kind_shared keeps the body awake and
	   k_physlib_motion_deactivator_kind tests its motion. Other values leave the choice alone. */
	char deactivator_type;
};

/* The whole description of a rigid body. The constructor fills in the defaults: a body at rest at the origin
   with unit mass, any dynamic motion and a motion deactivator of its own.
   The game builds the same description with its own vector types in physlib_rigid_body_factory.cpp
   and physlib_bsp_rigid_body.cpp. Those views also release the temporary property list. */
struct s_physlib_body_description : s_physlib_body_motion_description
{
	s_physlib_body_description();
};
CHECK_SIZE(s_physlib_body_description, 0xc0);
CHECK_OFFSET(s_physlib_body_description, transform_translation, 0x20);
CHECK_OFFSET(s_physlib_body_description, local_inertia_matrix, 0x60);
CHECK_OFFSET(s_physlib_body_description, linear_damping, 0xa4);
CHECK_OFFSET(s_physlib_body_description, dynamics_kind, 0xb4);

/* The rigid body owns the motion and refers to the deactivator selected by its description. */
class c_physlib_body_motion_view : public c_physlib_entity_configuration
{
public:
	/* Exports the body's pose, settings and properties to the description.
	   The caller supplies an empty property list because export appends the body's properties.
	   Zero inverse mass gives zero mass. A missing deactivator gives the shared type (1),
	   which rejects both sleep tests. */
	void physlib_body_get_description(s_physlib_body_motion_description *description) const;

	/* Apply entity and motion settings while keeping the current shape, broad phase type and pose. */
	void physlib_body_set_description(s_physlib_body_motion_description const *description);

	/* Applies motion settings, friction and restitution to an existing body.
	   Motion selection comes first. A switch to dynamic motion can fail, so the resulting kind
	   determines which settings apply. Fixed bodies take only friction and restitution.
	   Keyframed bodies skip mass, inertia and center of mass.
	   A sleeping body requests activation before each velocity change. */
	void physlib_body_apply_motion_settings(s_physlib_body_motion_description const *description);

	/* Change the body's motion to the requested kind. A matching kind stays unchanged.
	   Fixed and keyframed bodies need a saved motion to resume dynamics.
	   The world removes and reinserts the body when its fixed status changes. */
	void physlib_body_set_motion_type(int kind);
};

#endif
