/* Rigid bodies share a motion layout and an interface for stepping the simulation.
   c_motion_fields holds the state and c_motion_dispatch declares the operations.
   The sweep records the center and angular travel during a step.
   Each motion type determines how forces, impulses and solver results affect the body.
   Dynamic bodies respond to forces, keyframed bodies follow prescribed motion and fixed bodies stay put. */

#ifndef PHYSLIB_MOTION_BASE_H
#define PHYSLIB_MOTION_BASE_H
#include "physlib_reference_base.h"
#include "physlib_world_object_descriptions.h"
#include "layout_checks.h"

/* Added to the angular sweep distance when a pose is set directly. A pair of convex shapes subtracts that distance
   from the gap it remembers, so this uses up the gap and the pair searches again. */
#define k_physlib_direct_sweep_increment 1000000.0f
/* The allocation tag of a motion, which the allocator gets with each block. */
#define k_physlib_motion_tag 0x29

enum
{
	k_physlib_motion_snapshot_vectors = 9,
	k_physlib_motion_axis_count = 3
};

struct s_physlib_block_header;

/* Release the entire motion block using its recorded size in bytes. */
void __cdecl physlib_motion_free_storage(s_physlib_block_header *object);

struct s_physlib_rotation;
struct c_query_transform;

/* The motion stores its orientation as a quaternion with the scalar in the fourth lane. */
struct c_motion_orientation
{
	__m128 value;
	void set(s_physlib_rotation const &matrix);
	void operator=(__m128 const &quaternion) { value = quaternion; }
	operator __m128 const &() const { return value; }
};

/* The motion transforms its local center of mass into this world point. */
struct c_motion_point
{
	__m128 value;
	void transform(void const *matrix, __m128 const *point);
};

/* The body transform gives the world axes and position of the body origin. */
struct c_motion_transform
{
	__m128 axes[k_physlib_matrix_columns];
	__m128 position;
	void copy_from(c_query_transform const &other);
};

/* The inverse moment of inertia that a sphere motion has about every axis, as a float or as its bits.
   Constructors set the bits to represent -1.0 for diagonal motion
   or zero for keyframed and fixed motion. Sphere motion leaves the word for the float setter. */
union c_motion_inertia_word
{
	long bits;
	float scalar;
	void operator=(long value) { bits = value; }
	void operator=(int value) { bits = value; }
	void operator=(float value) { scalar = value; }
};

/* The motion expands its unit quaternion into three padded rotation columns. */
struct s_physlib_motion_rotation_matrix
{
	__m128 column[k_physlib_matrix_columns];

	void physlib_rotation_from_quaternion(__m128 const *quaternion);
	void physlib_rotation_from_quaternion(c_motion_orientation const *orientation)
	{
		physlib_rotation_from_quaternion(&orientation->value);
	}
};

/* The solver and integrator share these motion parameters. Damping rates are per second. */
class c_physlib_motion_parameter_base : public c_physlib_reference_base
{
public:
	c_physlib_motion_parameter_base() : c_physlib_reference_base(count_untouched), solver_body_offset(0) {}

	long solver_body_offset; /* Byte offset of this body's record in the solver buffer for its island,
	                            the group of bodies simulated together. */
	float sweep_radius; /* Distance from the center used to estimate travel due to rotation. */
	union
	{
		c_motion_inertia_word scalar_inverse_inertia;
		float inverse_inertia;
	};
	float linear_damping;
	float angular_damping;
	char space_before_aligned_vectors[0x20 - 0x1c];
};

/* The integrator updates a world velocity by adding a scaled vector or applying damping. */
struct s_physlib_motion_velocity_vector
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
struct s_physlib_motion_snapshot
{
	__m128 vectors[k_physlib_motion_snapshot_vectors];
};

/* The local center shares its fourth component with inverse mass. The next nine vectors
   form a snapshot of the pose, velocities, sweep and transform. */
class c_motion_fields : public c_physlib_motion_parameter_base
{
public:
	union
	{
		__m128 local_centre_inverse_mass;
		__m128 local_point;
		struct
		{
			float local_centre_xyz[k_physlib_motion_axis_count];
			float inverse_mass;
		};
	};
	union
	{
		s_physlib_motion_snapshot state;
		__m128 vectors[k_physlib_motion_snapshot_vectors];
		struct
		{
			c_motion_orientation rotation;
			union
			{
				__m128 world_linear_velocity;
				s_physlib_motion_velocity_vector linear_velocity;
				s_physlib_motion_velocity_vector velocity;
			};
			union
			{
				__m128 world_angular_velocity;
				s_physlib_motion_velocity_vector angular_velocity;
			};
			union
			{
				__m128 previous_centre_and_sweep;
				struct
				{
					float previous_centre_xyz[k_physlib_motion_axis_count];
					/* Arc length at the sweep radius. Direct pose changes add a million.
					   store_position first replaces it with the new world center's fourth component. */
					float angular_sweep_distance;
				};
			};
			union
			{
				/* All the names in this union are the world center of mass. position is this center too,
				   not the body origin that store_position sets. */
				__m128 world_centre_and_fraction;
				struct
				{
					float world_centre_xyz[k_physlib_motion_axis_count];
					/* Fraction of the current step that the center has covered. */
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
					s_physlib_motion_rotation_matrix transform_rotation;
					__m128 transform_translation;
				};
			};
		};
	};
};

struct s_physlib_motion_step;
struct s_physlib_motion_output;
struct s_physlib_solver_motion_result;
struct s_physlib_inverse_inertia_diagonal;

/* A rigid body dispatches pose updates, forces and solver work through its current motion. */
class c_motion_dispatch : public c_motion_fields
{
public:
	/* Start at rest at the supplied world position and quaternion, with a unit sweep radius. */
	c_motion_dispatch(void const *position, void const *orientation);

	PHYSLIB_REFERENCED_NEW(k_physlib_motion_tag)

	/* Advance the pose by the step duration in seconds. Fixed bodies stay in place. */
	virtual void integrate(s_physlib_motion_step const *step) = 0;

	/* Apply force, torque, gravity and damping for *step seconds to a dynamic body.
	   Clear the force and any applied torque. Keyframed and fixed bodies ignore this call. */
	virtual void apply_accumulated(float const *step, __m128 const *gravity) = 0;

	/* Write the body's solver record and return the next free record.
	   Dynamic motions first apply forces, torque, gravity and damping. */
	virtual void *write_state(
		s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out) = 0;

	/* Read the solver's result for this body, move the body by one step and return the next result.
	   Dynamic bodies move at the mean velocities, which are the accumulated velocities times scale.
	   Sphere and diagonal inertia motions then take the final velocities. Other dynamic motions keep the means.
	   Keyframed bodies follow prescribed velocities. Fixed bodies stay put. Both ignore solver velocities. */
	virtual void const *read_state(
		s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result) = 0;

	/* Return the size of one solver record in bytes.
	   The next query, kind(), returns the motion type from physlib_motion_kinds.h.
	   All motion types write the same body kind to the solver record. */
	virtual long output_size() = 0;
	virtual long kind() = 0;

	/* Store the reciprocal mass or set inverse mass directly. The base setter maps zero to zero.
	   Diagonal motion requires nonzero mass and stores inverse mass with both the local center
	   and the inverse moments of inertia. */
	virtual void set_mass(float mass);
	virtual void physlib_motion_set_inverse_mass(float new_inverse_mass);

	/* Write the body's inertia matrix into out as three padded columns.
	   inertia uses the body's axes. inertia_in_world_space uses the world axes. */
	virtual void inertia(__m128 *out) const = 0;
	virtual void inertia_in_world_space(__m128 *out) const = 0;

	/* Set inertia or inverse inertia from the diagonal in body axes. Sphere motion uses
	   the largest inertia or smallest inverse inertia on all axes. Nonpositive maximum
	   inertia gives zero inverse inertia. Queries write three padded columns in body or world axes.
	   Keyframed and fixed motions ignore the setters and return zeros. */
	virtual void set_inertia(float const *matrix) = 0;
	virtual void set_inverse_inertia(s_physlib_inverse_inertia_diagonal const *matrix) = 0;
	virtual void inverse_inertia_local(__m128 *out) const = 0;
	virtual void inverse_inertia_world(__m128 *out) const = 0;

	/* Move the local center of mass and recompute its world position.
	   Preserve inverse mass and the sweep fraction. Add a million to the angular sweep distance. */
	virtual void set_local_centre(__m128 const *local_centre);

	/* Set the pose directly. A position here is that of the body origin, not of the center of mass.
	   Each call recomputes the world center and resets the sweep fraction to zero. */
	virtual void store_position(__m128 const *new_position);
	virtual void set_rotation(__m128 const *orientation);
	virtual void set_position_rotation(__m128 const *position, __m128 const *orientation);
	virtual void store_transform(c_query_transform const *given_transform);

	/* Store velocities in world space, in world units per second and radians per second. */
	virtual void store_linear_velocity(__m128 const *new_velocity);
	virtual void store_angular_velocity(__m128 const *new_velocity);

	/* Write the velocity of a world point, including the contribution from rotation about the center. */
	virtual void velocity_at(__m128 const *point, __m128 *out) const;

	/* Apply impulses to change a dynamic body's velocity immediately.
	   The point of application is in world space. Keyframed and fixed motions ignore impulses. */
	virtual void apply_impulse(__m128 const &impulse);
	virtual void apply_impulse_at(__m128 const &impulse, __m128 const &point) = 0;
	virtual void apply_spin_impulse(__m128 const &impulse) = 0;

	/* Accumulate forces and torques until apply_accumulated or write_state applies them.
	   add_force_at also adds the torque about the center of mass from a world point.
	   Keyframed and fixed bodies ignore all three calls. */
	virtual void add_force_at(__m128 const &added_force, __m128 const &point) = 0;
	virtual void add_force(__m128 const &added_force) = 0;
	virtual void add_torque(__m128 const &added_torque) = 0;

	/* Reconstruct a dynamic body's pose at a fraction of the sweep. Step length is in seconds.
	   Keyframed and fixed motions leave the pose unchanged. */
	virtual void interpolate(float fraction, float step_length) = 0;

	/* Copy the nine state vectors without changing the destination mass or damping.
	   Fixed motion writes zero for both velocities. */
	virtual void snapshot_into(c_motion_dispatch *destination) const;
};

typedef c_motion_dispatch c_physlib_motion_dispatch_base;
CHECK_SIZE(c_motion_dispatch, 0xc0);

#endif
