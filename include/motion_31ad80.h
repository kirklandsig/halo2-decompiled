#ifndef MOTION_31AD80_H
#define MOTION_31AD80_H
// The two diagonal-inertia motions share the saved velocities, forces and
// inertia operations. They consume different solver results.
#include "motion_step_319f70.h"
#include "motion_dispatch.h"
#include <stddef.h>

struct motion_factors_31ad80
{
	float values[4];
	float &operator[](int index) { return values[index]; }
	float const &operator[](int index) const { return values[index]; }

	motion_factors_31ad80()
	{
		values[0] = 1.0f;
		values[1] = 1.0f;
		values[2] = 1.0f;
		values[3] = 1.0f;
	}
};

struct solver_result_31a8c0
{
	char unknown00[0x10];
	__m128 next_linear;
	__m128 next_angular;
	char unknown30[0x10];
	union { __m128 linear_velocity; __m128 linear; };
	union { __m128 angular_velocity; __m128 angular; };
	char unknown60[0x20];
};

typedef char assert_diagonal_solver_stride[(sizeof(solver_result_31a8c0) == 0x80) ? 1 : -1];

// Retail 0x4152b0. The saved velocities start at 0xc0 and the three
// diagonal inertia factors start at 0xe0.
class class_31ad80 : public class_3114d0
{
public:
	class_31ad80(void const *position, void const *orientation);
	OBJECT_NEW_3114B0
	union { __m128 saved_linear; __m128 saved_40; };
	union { __m128 saved_angular; __m128 saved_50; };
	motion_factors_31ad80 diagonal;
	union { __m128 field_f0; __m128 force; };
	union { __m128 field_100; __m128 torque; };

	virtual void integrate(lane_a_motion_step const *step);
	virtual void apply_accumulated(float const *step, __m128 const *gravity);
	virtual void *write_state(lane_a_motion_step const *step, __m128 const *gravity, lane_a_motion_output *out);
	virtual void const *read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result);
	virtual long output_size() { return c_motion_dispatch::output_size(); }
	virtual long kind() { return 4; }
	virtual void set_mass(float value);
	virtual void function_319740(float value);
	virtual void inertia(__m128 *out) const;
	virtual void get_inverse_inertia(__m128 *out) const;
	virtual void set_inertia(float const *rows);
	virtual void set_inverse_inertia(info_319ab0 const *info);
	virtual void inertia_world(__m128 *out) const;
	virtual void inverse_inertia_world(__m128 *out) const;
	virtual void apply_impulse_at(__m128 const &value, __m128 const &point);
	virtual void push_angular_change(__m128 const &value);
	virtual void push_at(__m128 const &value, __m128 const &point);
	virtual void add_force(__m128 const &value);
	virtual void add_torque(__m128 const &value);
	virtual void interpolate(float fraction, float step_length);

	solver_result_31a8c0 const *function_31b4c0(float const *step, float scale, solver_result_31a8c0 const *result);
	void set_inertia_diagonal(hkRotation const &value);
	void set_inverse_diagonal(hkRotation const &value);
	void set_inverse(float value) { function_319740(value); }

protected:
	MOTION_STEP_319F70
};

// Retail 0x415230 consumes the angular solver velocity in the body frame.
class class_31a870 : public class_31ad80
{
public:
	class_31a870(void const *position, void const *orientation);
	using c_motion_dispatch::operator delete;

	virtual void const *read_state(lane_a_motion_step const *step, float scale, solver_result_31a0d0 const *result);
	solver_result_31a8c0 const *function_31a8c0(float const *step, float scale, solver_result_31a8c0 const *result);
	virtual long kind();
};

typedef char assert_motion_31ad80_size[(sizeof(class_31ad80) == 0x110) ? 1 : -1];
typedef char assert_motion_31ad80_saved[(offsetof(class_31ad80,saved_linear) == 0xc0) ? 1 : -1];
typedef char assert_motion_31ad80_factors[(offsetof(class_31ad80,diagonal) == 0xe0) ? 1 : -1];
typedef char assert_motion_31a870_size[(sizeof(class_31a870) == 0x110) ? 1 : -1];
#endif
