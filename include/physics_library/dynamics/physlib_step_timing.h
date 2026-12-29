// The durations of simulation steps and solver iterations, and their reciprocals.

#ifndef PHYSLIB_STEP_TIMING_H
#define PHYSLIB_STEP_TIMING_H

// The caller supplies the step duration in seconds and its reciprocal.
struct s_physlib_step_timing
{
	float delta_time;
	float inverse_delta_time;
};

struct s_physlib_solver_timing;

// The solver uses the duration of one iteration and of the whole step, along with their reciprocals.
// A substep is one iteration.
struct s_physlib_solver_step_times
{
	float substep_time;
	float inverse_substep_time;
	float full_step_time;
	float inverse_full_step_time;

	// Copies the substep times from solver_timing and computes the full step times from them.
	// physlib_world_step.h defines this function.
	inline void set_from(s_physlib_solver_timing const *solver_timing);
};

#endif
