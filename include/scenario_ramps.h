/* Named scenario interpolators move from a start value to a target over game time. A tag function maps
   the value to an output. Other interpolators can supply accumulated input and scale the output. */

#ifndef SCENARIO_RAMPS_H
#define SCENARIO_RAMPS_H

#include "base_definitions.h"
#include "particle_properties.h"
#include <stddef.h>

enum
{
	k_maximum_interpolators = 16
};

/* Each scenario interpolator occupies 0x18 bytes. */
struct s_scenario_interpolator
{
	long name; /* A string ID of zero means no name. */
	byte unknown04[8];
	s_tag_data function;
	short input_index; /* NONE disables input accumulation. */
	short scale_index; /* NONE disables output scaling. */
};
typedef char assert_scenario_interpolator_size[(sizeof(s_scenario_interpolator) == 0x18) ? 1 : -1];
typedef char assert_scenario_interpolator_function[(offsetof(s_scenario_interpolator, function) == 0xc) ? 1 : -1];
typedef char assert_scenario_interpolator_scale_index[(offsetof(s_scenario_interpolator, scale_index) == 0x16) ? 1 : -1];

struct s_scenario_interpolators_view
{
	byte unknown000[0x3c0];
	long interpolator_count;
	s_scenario_interpolator *interpolators;
};
typedef char assert_scenario_interpolators_view_count[(offsetof(s_scenario_interpolators_view, interpolator_count) == 0x3c0) ? 1 : -1];

/* Each 0x20-byte state records time in game seconds. */
struct s_interpolator_state
{
	real value;
	real start_value;
	real target_value;
	real current_time; /* Time stays fixed while stopped. */
	real start_time;
	real end_time;
	real accumulated_input; /* This integrates the input value over time. */
	byte active : 1;
	byte smooth : 1; /* A cosine curve eases the transition. */
	byte periodic : 1; /* The tag function is periodic. */
	byte : 5;
	byte unknown1d[3];
};
typedef char assert_interpolator_state_size[(sizeof(s_interpolator_state) == 0x20) ? 1 : -1];
typedef char assert_interpolator_state_accumulated_input[(offsetof(s_interpolator_state, accumulated_input) == 0x18) ? 1 : -1];

/* The last successful lookup selects the interpolator for the toggle command. */
struct s_interpolator_globals
{
	long last_name;
	s_interpolator_state states[k_maximum_interpolators];
};
typedef char assert_interpolator_globals_size[(sizeof(s_interpolator_globals) == 0x204) ? 1 : -1];

extern s_interpolator_globals *g_interpolator_globals;

void scenario_ramps_initialize(void);
void scenario_ramps_dispose(void);
void scenario_ramps_reset_for_map(void);
void scenario_ramps_update(real delta);
void scenario_ramps_stop_all(void);
void scenario_ramps_resume_all(void);
void scenario_ramps_toggle_last_used(void);

s_interpolator_state *interpolator_get(long name, long *index_out);
real __stdcall scenario_ramp_evaluate(long index, real value);
real scenario_ramp_evaluate_current(long index);
long interpolator_start(long name, real target, real seconds);
long scenario_ramp_start_eased(long name, real target, real seconds);
long interpolator_resume(long name);
bool interpolator_exists(long name);
real scenario_ramp_current_value(long name, bool evaluate);
real scenario_ramp_accumulated_input(long name);
real scenario_ramp_progress(long name);
real scenario_ramp_start_time(long name);
real interpolator_get_end_time(long name);
real scenario_ramp_value_at_fraction(long name, real fraction, bool evaluate);
real scenario_ramp_value_at_time(long name, real time, bool evaluate);
real scenario_ramp_value_after(long name, real seconds, bool evaluate);

#endif
