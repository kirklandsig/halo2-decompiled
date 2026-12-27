/* Rigid bodies share a motion layout and an interface for stepping the simulation.
   c_motion_fields holds the state and c_motion_dispatch declares the operations.
   The sweep records the center and angular travel during a step.
   Each motion type determines how forces, impulses and solver results affect the body. */

#ifndef HAVOK_MOTION_BASE_H
#define HAVOK_MOTION_BASE_H
#include "havok_reference_base.h"
#include "havok_world_object_descriptions.h"
#include "layout_checks.h"

#define k_havok_direct_sweep_increment 1000000.0f
#define k_havok_motion_tag 0x29

enum
{
	k_havok_motion_snapshot_vectors = 9,
	k_havok_motion_axis_count = 3
};

struct s_havok_block_header;

/* Release the entire motion block using its recorded size in bytes. */
void __cdecl havok_motion_free_storage(s_havok_block_header *object);

/* The object records its block size for havok_motion_free_storage.
   Before construction only the common reference header is needed. */
#define HAVOK_OPERATOR_NEW_ALLOCATE \
	static __forceinline void *operator new(unsigned int size) \
	{ \
		c_havok_referenced_object *object = (c_havok_referenced_object *) \
			g_havok_block_allocator->allocate_block(size, k_havok_motion_tag); \
		object->size_and_flags = (unsigned short)size; \
		return object; \
	}

#define HAVOK_OPERATOR_NEW \
	HAVOK_OPERATOR_NEW_ALLOCATE \
	static void operator delete(void *object) \
	{ \
		havok_motion_free_storage((s_havok_block_header *)object); \
	}

struct hkRotation;
struct c_query_transform;

/* The motion stores its orientation as a quaternion with the scalar in the fourth lane. */
struct c_motion_orientation
{
	__m128 value;
	void set(hkRotation const &matrix);
	void operator=(__m128 const &quaternion) { value = quaternion; }
	operator __m128 const &() const { return value; }
};

/* The motion transforms its local centre of mass into this world point. */
struct c_motion_point
{
	__m128 value;
	void transform(void const *matrix, __m128 const *point);
};

/* The body transform gives the world axes and position of the body origin. */
struct c_motion_transform
{
	__m128 axes[k_havok_matrix_columns];
	__m128 position;
	void copy_from(c_query_transform const &other);
};

/* Constructors initialize this word by its bits. The scalar inverse inertia setter
   writes the floating-point interpretation of the same word. */
union c_motion_inertia_word
{
	long bits;
	float scalar;
	void operator=(long value) { bits = value; }
	void operator=(int value) { bits = value; }
	void operator=(float value) { scalar = value; }
};

/* The motion expands its unit quaternion into three padded rotation columns. */
struct s_havok_motion_rotation_matrix
{
	__m128 column[k_havok_matrix_columns];

	void havok_rotation_from_quaternion(__m128 const *quaternion);
	void havok_rotation_from_quaternion(c_motion_orientation const *orientation)
	{
		havok_rotation_from_quaternion(&orientation->value);
	}
};

/* The solver and integrator share these motion parameters. Damping rates are per second. */
class c_havok_motion_parameter_base : public c_havok_reference_base
{
public:
	c_havok_motion_parameter_base() : c_havok_reference_base(count_untouched), solver_body_offset(0) {}

	long solver_body_offset; /* Byte offset of this body's record in the solver buffer for its island,
	                            the group of bodies simulated together. */
	float sweep_radius; /* Distance from the centre used to estimate travel due to rotation. */
	union
	{
		c_motion_inertia_word scalar_inverse_inertia;
		float inverse_inertia;
	};
	float linear_damping;
	float angular_damping;
	char unknown1c[0x20 - 0x1c];
};

/* The integrator updates a world velocity by adding a scaled vector or applying damping. */
struct s_havok_motion_velocity_vector
{
	__m128 value;

	operator __m128 const &() const { return value; }
	void add_product(__m128 const &factor, __m128 const &vector)
	{
		value = _mm_add_ps(value, _mm_mul_ps(factor, vector));
	}
	void scale(__m128 const &factor) { value = _mm_mul_ps(factor, value); }
};

/* A pose, both velocities, the sweep and the transform copied between motions. */
struct s_havok_motion_snapshot
{
	__m128 vectors[k_havok_motion_snapshot_vectors];
};

/* The local centre shares its fourth component with inverse mass. The next nine vectors
   form a snapshot of the pose, velocities, sweep and transform. */
class c_motion_fields : public c_havok_motion_parameter_base
{
public:
	union
	{
		__m128 local_centre_inverse_mass;
		__m128 local_point;
		struct
		{
			float local_centre_xyz[k_havok_motion_axis_count];
			float inverse_mass;
		};
	};
	union
	{
		s_havok_motion_snapshot state;
		__m128 vectors[k_havok_motion_snapshot_vectors];
		struct
		{
			c_motion_orientation rotation;
			union
			{
				__m128 world_linear_velocity;
				s_havok_motion_velocity_vector linear_velocity;
				s_havok_motion_velocity_vector velocity;
			};
			union
			{
				__m128 world_angular_velocity;
				s_havok_motion_velocity_vector angular_velocity;
			};
			union
			{
				__m128 previous_centre_and_sweep;
				struct
				{
					float previous_centre_xyz[k_havok_motion_axis_count];
					/* Rotation sweeps this distance at the sweep radius. Direct pose changes add a million. */
					float angular_sweep_distance;
				};
			};
			union
			{
				__m128 world_centre_and_fraction;
				struct
				{
					float world_centre_xyz[k_havok_motion_axis_count];
					/* Fraction of the current step that the centre has covered. */
					float sweep_fraction;
				};
				__m128 position;
				__m128 centre;
				__m128 mass_centre;
				c_motion_point point_in_world;
			};
			union
			{
				c_motion_transform transform;
				struct
				{
					s_havok_motion_rotation_matrix transform_rotation;
					__m128 transform_translation;
				};
			};
		};
	};
};

struct s_havok_motion_step;
struct s_havok_motion_output;
struct s_havok_solver_motion_result;
struct s_havok_inverse_inertia_diagonal;

/* A rigid body dispatches pose updates, forces and solver work through its current motion. */
class c_motion_dispatch : public c_motion_fields
{
public:
	/* Start at rest at the supplied world position and quaternion, with a unit sweep radius. */
	c_motion_dispatch(void const *position, void const *orientation);

	/* Returns the motion block to the allocator using the inherited size word. */
	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_motion_dispatch *)object)->size_and_flags,
			k_havok_motion_tag);
	}

	/* Advance the pose by the step duration in seconds. */
	virtual void integrate(s_havok_motion_step const *step) = 0;

	/* Apply forces, gravity and damping over the supplied interval in seconds. */
	virtual void apply_accumulated(float const *step, __m128 const *gravity) = 0;

	/* Write the body's solver record and return the next free record.
	   Dynamic motions first apply forces, torque, gravity and damping. */
	virtual void *write_state(
		s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out) = 0;

	/* Read the solver result and return the next result. Dynamic motions multiply the accumulated
	   velocities by scale to get the mean velocities for the step and advance the pose.
	   Keyframed motions advance with their prescribed velocities. Fixed motions stay in place.
	   Both ignore the solver's velocities. */
	virtual void const *read_state(
		s_havok_motion_step const *step, float scale, s_havok_solver_motion_result const *result) = 0;

	/* Return the size of one solver record in bytes.
	   The next query, kind(), returns the motion type from havok_motion_kinds.h.
	   All motion types write the same body kind to the solver record. */
	virtual long output_size() = 0;
	virtual long kind() = 0;

	/* Store the reciprocal of the supplied mass. The base setter maps zero mass to zero inverse mass.
	   Diagonal motion requires nonzero mass. */
	virtual void set_mass(float mass);
	virtual void havok_motion_set_inverse_mass(float new_inverse_mass);

	/* Each inertia query writes three padded columns. inertia returns the matrix in body coordinates. */
	virtual void inertia(__m128 *out) const = 0;
	virtual void inertia_in_world_space(__m128 *out) const = 0;

	/* Set inertia or inverse inertia from the diagonal of the matrix in body coordinates.
	   Keyframed and fixed motions ignore both setters. */
	virtual void set_inertia(float const *matrix) = 0;
	virtual void set_inverse_inertia(s_havok_inverse_inertia_diagonal const *matrix) = 0;
	virtual void inverse_inertia_local(__m128 *out) const = 0;
	virtual void inverse_inertia_world(__m128 *out) const = 0;

	/* Move the local centre while preserving inverse mass and the sweep fraction. */
	virtual void set_local_centre(__m128 const *local_centre);

	/* Direct changes to the pose recompute the world centre and reset the sweep fraction. */
	virtual void store_position(__m128 const *new_position);
	virtual void set_rotation(__m128 const *orientation);
	virtual void set_position_rotation(__m128 const *position, __m128 const *orientation);
	virtual void store_transform(c_query_transform const *given_transform);

	/* Store velocities in world space, in world units per second and radians per second. */
	virtual void store_linear_velocity(__m128 const *new_velocity);
	virtual void store_angular_velocity(__m128 const *new_velocity);

	/* Write the velocity of a world point, including the contribution from rotation about the centre. */
	virtual void velocity_at(__m128 const *point, __m128 *out) const;

	/* Apply impulses to change a dynamic body's velocity immediately.
	   The point of application is in world space. Keyframed and fixed motions ignore impulses. */
	virtual void push_linear_change(__m128 const &impulse);
	virtual void apply_impulse_at(__m128 const &impulse, __m128 const &point) = 0;
	virtual void push_angular_change(__m128 const &impulse) = 0;

	/* Accumulate a force and its moment about the centre of mass until the next velocity update. */
	virtual void push_at(__m128 const &added_force, __m128 const &point) = 0;
	virtual void add_force(__m128 const &added_force) = 0;
	virtual void add_torque(__m128 const &added_torque) = 0;

	/* Reconstruct a dynamic body's pose at a fraction of the sweep. Step length is in seconds.
	   Keyframed and fixed motions leave the pose unchanged. */
	virtual void interpolate(float fraction, float step_length) = 0;

	/* Copy the nine state vectors without changing the destination mass or damping.
	   Fixed motion writes zero for both velocities. */
	virtual void snapshot_into(c_motion_dispatch *destination) const;
};

typedef c_motion_dispatch c_havok_motion_dispatch_base;
CHECK_SIZE(c_motion_dispatch, 0xc0);

#endif
