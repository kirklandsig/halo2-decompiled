#ifndef MOTION_DISPATCH_H
#define MOTION_DISPATCH_H
#include "derived_311920.h"

struct matrix_319df0
{
	__m128 rows[3];

	void set_diagonal_one()
	{
		rows[0].m128_f32[0] = 1.0f;
		rows[1].m128_f32[1] = 1.0f;
		rows[2].m128_f32[2] = 1.0f;
	}
};

struct lane_a_motion_step { float delta_time; };
struct lane_a_motion_output
{
	unsigned char kind;
	unsigned char metadata[11];
	union { unsigned char enabled; char flag_c; };
	union
	{
		__m128 rows[7];
		struct
		{
			__m128 linear_velocity;
			__m128 angular_velocity;
			__m128 inverse_inertia;
			__m128 centre;
			matrix_319df0 axes;
		};
	};
	float &component(long row, long lane) { return rows[row].m128_f32[lane]; }
};

struct info_319ab0;
struct solver_result_31a0d0;
struct c_query_transform;

// The dynamic and kinematic motions share the mass, pose and velocity slots.
class c_motion_dispatch : public class_3114d0
{
public:
	c_motion_dispatch(void const *position, void const *orientation)
		: class_3114d0(position, orientation) {}

	virtual void integrate(lane_a_motion_step const *step) = 0;
	virtual void apply_accumulated(float const *step, __m128 const *gravity) = 0;
	virtual void *write_state(lane_a_motion_step const *step, __m128 const *gravity, lane_a_motion_output *out) = 0;
	virtual void const *read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result) = 0;
	virtual long output_size();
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

#endif
