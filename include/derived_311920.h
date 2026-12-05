#ifndef DERIVED_311920_H
#define DERIVED_311920_H
// Havok (third-party physics library): an object built on another (0x311890
// builds that), adding only its own table (0x311920).
#include "reference_base_318970.h"
#include "description_312430.h"

struct s_3114b0;
void __cdecl function_3114b0(s_3114b0 *object);

// a class's own operator new: a block from the allocator with the tag 0x29,
// its size recorded in the object; operator delete gives it back through
// 0x3114b0
#define OBJECT_NEW_3114B0_ALLOCATE \
	static __forceinline void *operator new(unsigned int size) \
	{ \
		referenced_2d88a0 *object = (referenced_2d88a0 *)g_memory_2d88a0->allocate_block(size, 0x29); \
		object->memory_size = (unsigned short)size; \
		return object; \
	}

#define OBJECT_NEW_3114B0 \
	OBJECT_NEW_3114B0_ALLOCATE \
	static void operator delete(void *object) \
	{ \
		function_3114b0((s_3114b0 *)object); \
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

// a rotation matrix set from a quaternion (0x372500)
struct rotation_372500
{
	__m128 column[3];

	void function_372500(__m128 const *quaternion);
	void function_372500(c_motion_orientation const *q) { function_372500(&q->value); }
};

// the table and the plain fields come first, so that the table does not take
// 16 bytes as it would in a class holding vectors itself
class header_3114d0 : public reference_base_318970
{
public:
	header_3114d0() : reference_base_318970(count_untouched), field_8(0) {}

	long field_8;
	float field_c;
	union
	{
		c_motion_inertia_word field_10;
		float inverse_inertia;
		float scale;
		float mass;
		float reciprocal;
		float value;
	};
	union { long field_14; float linear_damping; };
	union { long field_18; float angular_damping; };
	long field_1c;
};

struct vector_319cd0
{
	__m128 value;

	operator __m128 const &() const { return value; }
	void add_product(__m128 const &a, __m128 const &b) { value = _mm_add_ps(value, _mm_mul_ps(a, b)); }
	void scale(__m128 const &a) { value = _mm_mul_ps(a, value); }
};

struct motion_state_319950
{
	__m128 vectors[9];
};

// the object 0x3114d0 builds, which the first one is built on: a position
// (a) and a rotation (b) with the transform made from them
class c_motion_fields : public header_3114d0
{
public:
	union
	{
		__m128 field_20;
		__m128 local_point;
		struct { float local_centre_xyz[3]; union { float inverse_mass; float scale; }; };
	};
	union
	{
		motion_state_319950 state;
		__m128 vectors[9];
		struct
		{
			c_motion_orientation rotation;
			union { __m128 field_40; __m128 sum; vector_319cd0 linear_velocity; vector_319cd0 velocity; };
			union { __m128 field_50; __m128 scaled_sum; vector_319cd0 angular_velocity; vector_319cd0 turning_velocity; };
			union { __m128 field_60; struct { float previous_centre_xyz[3]; float elapsed_6c; }; };
			union { __m128 field_70; __m128 position; __m128 centre; __m128 mass_centre; c_motion_point point_in_world; };
			union
			{
				c_motion_transform transform;
				struct { rotation_372500 transform_rotation; __m128 transform_translation; };
			};
		};
	};
};

struct lane_a_motion_step;
struct lane_a_motion_output;
struct solver_result_31a0d0;
struct info_319ab0;

// The 0xc0-byte base built at 0x3114d0 installs the abstract table at 0x414328.
class c_motion_dispatch : public c_motion_fields
{
public:
	c_motion_dispatch(void const *position, void const *orientation);

	static void operator delete(void *object)
	{
		g_memory_2d88a0->release_block(object, ((referenced_2d88a0 *)object)->memory_size, 0x29);
	}

	virtual void integrate(lane_a_motion_step const *step) = 0;
	virtual void apply_accumulated(float const *step, __m128 const *gravity) = 0;
	virtual void *write_state(lane_a_motion_step const *step, __m128 const *gravity, lane_a_motion_output *out) = 0;
	virtual void const *read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result) = 0;
	virtual long output_size() = 0;
	virtual long kind() = 0;
	virtual void set_mass(float value);
	virtual void function_319740(float value);
	virtual void inertia(__m128 *out) const = 0;
	virtual void get_inverse_inertia(__m128 *out) const = 0;
	virtual void set_inertia(float const *rows) = 0;
	virtual void set_inverse_inertia(info_319ab0 const *info) = 0;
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

typedef c_motion_dispatch class_3114d0;
typedef char assert_motion_state_size[(sizeof(c_motion_dispatch) == 0xc0) ? 1 : -1];

#endif
