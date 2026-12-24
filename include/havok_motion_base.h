#ifndef HAVOK_MOTION_BASE_H
#define HAVOK_MOTION_BASE_H
// Havok (third-party physics library): an object built on another (0x311890
// builds that), adding only its own table (0x311920).
#include "havok_reference_base.h"
#include "havok_world_object_descriptions.h"

struct s_havok_motion_allocation;
void __cdecl havok_motion_free_storage(s_havok_motion_allocation *object);

// a class's own operator new: a block from the allocator with the tag 0x29,
// its size recorded in the object; operator delete gives it back through
// havok_motion_free_storage
#define OBJECT_NEW_3114B0_ALLOCATE \
	static __forceinline void *operator new(unsigned int size) \
	{ \
		c_havok_referenced_object *object = (c_havok_referenced_object *)g_havok_block_allocator->allocate_block(size, 0x29); \
		object->memory_size = (unsigned short)size; \
		return object; \
	}

#define OBJECT_NEW_3114B0 \
	OBJECT_NEW_3114B0_ALLOCATE \
	static void operator delete(void *object) \
	{ \
		havok_motion_free_storage((s_havok_motion_allocation *)object); \
	}

struct hkRotation;
struct c_query_transform;

struct c_motion_orientation
{
	__m128 value;
	void set(hkRotation const &matrix);
	void operator=(__m128 const &q) { value = q; }
	operator __m128 const &() const { return value; }
};

struct c_motion_point
{
	__m128 value;
	void transform(void const *matrix, __m128 const *point);
};

struct c_motion_transform
{
	__m128 axes[3];
	__m128 position;
	void copy_from(c_query_transform const &other);
};

// Constructors initialize this word by its bits. The scalar inertia setter
// writes the floating-point interpretation of the same word.
union c_motion_inertia_word
{
	long bits;
	float scalar;
	void operator=(long value) { bits = value; }
	void operator=(int value) { bits = value; }
	void operator=(float value) { scalar = value; }
};

// a rotation matrix set from a quaternion (havok_rotation_from_quaternion)
struct s_havok_motion_rotation_matrix
{
	__m128 column[3];

	void havok_rotation_from_quaternion(__m128 const *quaternion);
	void havok_rotation_from_quaternion(c_motion_orientation const *q) { havok_rotation_from_quaternion(&q->value); }
};

// the table and the plain fields come first, so that the table does not take
// 16 bytes as it would in a class holding vectors itself
class c_havok_motion_parameter_base : public c_havok_reference_base
{
public:
	c_havok_motion_parameter_base() : c_havok_reference_base(count_untouched), solver_body_offset(0) {}

	long solver_body_offset;
	float sweep_radius;
	union
	{
		c_motion_inertia_word scalar_inverse_inertia;
		float inverse_inertia;
		float scale;
		float mass;
		float reciprocal;
		float value;
	};
	union { long linear_damping_rate; float linear_damping; };
	union { long angular_damping_rate; float angular_damping; };
	long field_1c;
};

struct s_havok_motion_velocity_vector
{
	__m128 value;

	operator __m128 const &() const { return value; }
	void add_product(__m128 const &a, __m128 const &b) { value = _mm_add_ps(value, _mm_mul_ps(a, b)); }
	void scale(__m128 const &a) { value = _mm_mul_ps(a, value); }
};

struct s_havok_motion_snapshot
{
	__m128 vectors[9];
};

// the object 0x3114d0 builds, which the first one is built on: a position
// (a) and a rotation (b) with the transform made from them
class c_motion_fields : public c_havok_motion_parameter_base
{
public:
	union
	{
		__m128 local_centre_inverse_mass;
		__m128 local_point;
		struct { float local_centre_xyz[3]; union { float inverse_mass; float scale; }; };
	};
	union
	{
		s_havok_motion_snapshot state;
		__m128 vectors[9];
		struct
		{
			c_motion_orientation rotation;
			union { __m128 world_linear_velocity; __m128 sum; s_havok_motion_velocity_vector linear_velocity; s_havok_motion_velocity_vector velocity; };
			union { __m128 world_angular_velocity; __m128 scaled_sum; s_havok_motion_velocity_vector angular_velocity; s_havok_motion_velocity_vector turning_velocity; };
			union { __m128 previous_centre_and_sweep; struct { float previous_centre_xyz[3]; float angular_sweep_distance; }; };
			union { __m128 world_centre_and_fraction; __m128 position; __m128 centre; __m128 mass_centre; c_motion_point point_in_world; };
			union
			{
				c_motion_transform transform;
				struct { s_havok_motion_rotation_matrix transform_rotation; __m128 transform_translation; };
			};
		};
	};
};

struct s_havok_motion_step;
struct s_havok_motion_output;
struct s_havok_sphere_solver_result;
struct s_havok_inverse_inertia_diagonal;

// The 0xc0-byte base built at 0x3114d0 installs the abstract table at 0x414328.
class c_motion_dispatch : public c_motion_fields
{
public:
	c_motion_dispatch(void const *position, void const *orientation);

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_havok_referenced_object *)object)->memory_size, 0x29);
	}

	virtual void integrate(s_havok_motion_step const *step) = 0;
	virtual void apply_accumulated(float const *step, __m128 const *gravity) = 0;
	virtual void *write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out) = 0;
	virtual void const *read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result) = 0;
	virtual long output_size() = 0;
	virtual long kind() = 0;
	virtual void set_mass(float value);
	virtual void havok_motion_set_inverse_mass(float value);
	virtual void inertia(__m128 *out) const = 0;
	virtual void get_inverse_inertia(__m128 *out) const = 0;
	virtual void set_inertia(float const *rows) = 0;
	virtual void set_inverse_inertia(s_havok_inverse_inertia_diagonal const *info) = 0;
	virtual void inertia_world(__m128 *out) const = 0;
	virtual void inverse_inertia_world(__m128 *out) const = 0;
	virtual void set_local_centre(__m128 const *value);
	virtual void store_position(__m128 const *value);
	virtual void set_rotation(__m128 const *value);
	virtual void set_position_rotation(__m128 const *position, __m128 const *orientation);
	virtual void store_transform(c_query_transform const *value);
	virtual void store_linear_velocity(__m128 const *value);
	virtual void store_angular_velocity(__m128 const *value);
	virtual void velocity_at(__m128 const *point, __m128 *out) const;
	virtual void push_linear_change(__m128 const &value);
	virtual void apply_impulse_at(__m128 const &value, __m128 const &point) = 0;
	virtual void push_angular_change(__m128 const &value) = 0;
	virtual void push_at(__m128 const &value, __m128 const &point) = 0;
	virtual void add_force(__m128 const &value) = 0;
	virtual void add_torque(__m128 const &value) = 0;
	virtual void interpolate(float time, float step_length) = 0;
	virtual void snapshot_into(c_motion_dispatch *out) const;
};

typedef c_motion_dispatch c_havok_motion_dispatch_base;
typedef char assert_motion_state_size[(sizeof(c_motion_dispatch) == 0xc0) ? 1 : -1];

#endif
