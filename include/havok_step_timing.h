// Step durations and reciprocals for Havok simulation steps and solver iterations.

#ifndef HAVOK_STEP_TIMING_H
#define HAVOK_STEP_TIMING_H

// The caller supplies the step duration in seconds and its reciprocal.
struct s_havok_step_timing
{
	float delta_time;
	float inverse_delta_time;
};

struct s_havok_solver_timing;

// The solver uses the duration of one iteration and of the whole step, along with their reciprocals.
// A substep is one iteration.
struct s_havok_solver_step_times
{
	float substep_time;
	float inverse_substep_time;
	float full_step_time;
	float inverse_full_step_time;

	// Copies the substep times from solver_timing and computes the full step times from them.
	// havok_world_step.h defines this function.
	inline void set_from(s_havok_solver_timing const *solver_timing);
};

#endif
