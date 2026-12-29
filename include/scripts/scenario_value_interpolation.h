/* The scenario's named interpolators, called ramps here, move from a start value to a target over game time.
   A tag function, a curve stored in the map, turns the raw value into the ramp's output. Other ramps can
   supply accumulated input and scale the output. */

#ifndef SCENARIO_VALUE_INTERPOLATION_H
#define SCENARIO_VALUE_INTERPOLATION_H

#include "base_definitions.h"
#include "particle_properties.h"
#include "layout_checks.h"

enum
{
	k_maximum_interpolators = 16
};

/* One named ramp in the scenario. Both links are indices in the same list. */
struct s_scenario_interpolator
{
	long name; /* A string ID of zero means no name. */
	byte unknown04[8];
	s_tag_data function;
	short input_index; /* NONE disables input accumulation. */
	short scale_index; /* NONE disables output scaling. */
};
CHECK_SIZE(s_scenario_interpolator, 0x18);
CHECK_OFFSET(s_scenario_interpolator, function, 0xc);
CHECK_OFFSET(s_scenario_interpolator, scale_index, 0x16);

/* Game state keeps one transition per definition of the scenario (s_loaded_scenario::interpolators), in the same
   order. Times are absolute game seconds. */
struct s_interpolator_state
{
	real value; /* Raw value from the last update or a script, before adding input or applying the tag function. */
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
CHECK_SIZE(s_interpolator_state, 0x20);
CHECK_OFFSET(s_interpolator_state, accumulated_input, 0x18);

/* The state of every ramp, and the name of the ramp that the toggle command moves.
   The last successful lookup selects that name. */
struct s_interpolator_globals
{
	long last_name; /* Zero until a name is found on this map. */
	s_interpolator_state states[k_maximum_interpolators];
};
CHECK_SIZE(s_interpolator_globals, 0x204);

extern s_interpolator_globals *g_interpolator_globals;

/* Sample active ramps at game time. A nonpositive duration gives a raw value of zero.
   Each active ramp then adds its source's raw value times delta seconds to its accumulated input.
   The source can be stopped but must have neither an input nor a scale. */
void interpolators_update(real delta);

/* Freeze the ramps at their last update. Resuming shifts both endpoints by the time spent stopped. */
void interpolators_stop_all(void);
void interpolators_resume_all(void);

/* Move the last ramp found to one if below half, otherwise to zero, over two seconds. */
void interpolators_toggle_last_used(void);

/* Return the state of the ramp named by the string ID and remember its name for the next toggle.
   Write its scenario index to index_out if supplied. On failure return NULL and write NONE
   to index_out if supplied. */
s_interpolator_state *interpolator_get(long name, long *index_out);

/* Select the named ramp for the next toggle if it exists and always return false. */
bool interpolator_select_for_toggle(long name);

/* Start a linear or cosine transition from the current value and clear accumulated input.
   Both return the scenario index or NONE for an unknown name. */
long interpolator_start(long name, real target, real seconds);
long interpolator_start_eased(long name, real target, real seconds);

/* Resume a stopped ramp without losing progress. Return its index even if active, or NONE if absent. */
long interpolator_resume(long name);

/* Return the tag function's output for the ramp at the given scenario index.
   interpolator_evaluate uses the supplied raw value. interpolator_evaluate_current uses the ramp's
   current raw value. Both add accumulated input first. A scale ramp multiplies the curve's fraction by its
   own output. For scalar output, clamp the product to [0, 1] and map it to the tag function's bounds.
   For color output, return the product. If the scale ramp has its own scale, the outer ramp gives zero. */
real __stdcall interpolator_evaluate(long index, real input);
real interpolator_evaluate_current(long index);

/* Return the ramp's current value or the input it has accumulated.
   For the current value, set evaluate to apply the tag function to the raw sample.
   Named queries return zero for a missing ramp. */
real interpolator_current_value(long name, bool evaluate);
real interpolator_accumulated_input(long name);

/* Return the ramp's progress from its start toward its target. Linear progress is the fraction of
   time elapsed and can exceed one. Eased progress follows a cosine curve and stays between zero
   and one. No duration gives zero. */
real interpolator_progress(long name);

/* Return the ramp's scheduled start and end times in game seconds.
   Resuming shifts both times forward by the time the ramp spent stopped. */
real interpolator_start_time(long name);
real interpolator_get_end_time(long name);

/* Clamp fraction to [0, 1] and sample between the start and target without advancing the ramp.
   This works even for a ramp with no duration. */
real interpolator_value_at_fraction(long name, real fraction, bool evaluate);

/* Sample at an absolute game time or a number of seconds after the ramp's current_time.
   Starting, updating and resuming the ramp set current_time. It stays fixed while stopped.
   Both functions can sample a stopped ramp. Both return zero for a nonpositive duration. */
real interpolator_value_at_time(long name, real time, bool evaluate);
real interpolator_value_after(long name, real seconds, bool evaluate);

#endif
