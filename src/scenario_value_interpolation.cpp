// @flags /O2 /Ob1 /arch:SSE /Gr
// The scenario's interpolators, called ramps here. Each moves a named value from a start to a target over time.
// A tag function is the curve stored in the map that turns the raw value into the ramp's output.
// A ramp can supply input to another ramp. It can also multiply the fraction that another
// ramp's curve gives before that fraction is mapped to the scalar output range.
// Scripts start ramps with interpolator_start. The game advances them in interpolators_update
// on frames with positive elapsed game time.
// Successful lookups, even reads, select the next ramp to toggle.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "scenario_value_interpolation.h"
#include "visibility_query.h"
#include "game_time.h"
#include "tag_function.h"
#include "tag_function_data.h"

// The scenario stores the curve as generic tag data. Its address points at the function header.
CHECK_SIZE(s_function_data, sizeof(s_tag_data));
CHECK_OFFSET(s_function_data, header, offsetof(s_tag_data, address));

#define k_interpolator_toggle_threshold 0.5f
#define k_interpolator_toggle_seconds 2.0f

/* Returns the output of a ramp's tag function for a raw value. The ramp's accumulated input is added to the
   value first. Any scale multiplies the function's fraction before it is mapped to scalar bounds.
   If the ramp selected as the scale has a scale of its own, this function returns zero for the outer ramp. */
// @retail 0x134fe0
real __stdcall interpolator_evaluate(long index, real input)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	s_interpolator_state *state = &globals->states[index];
	real result = 0.0f;
	if (state)
	{
		// The scenario view supplies the array pointer that follows interpolator_count.
		s_scenario_interpolator *definition = &((s_scenario_interpolators_view *)g_scenario)->interpolators[index];
		input += state->accumulated_input;

		short scale_index = definition->scale_index;
		// An invalid index leaves the output unscaled. A second level of scaling gives zero.
		long clamped = scale_index < 0 ? 0 :
			(scale_index > g_scenario->interpolator_count - 1 ?
				g_scenario->interpolator_count - 1 : scale_index);
		if (clamped == scale_index)
		{
			if (((s_scenario_interpolators_view *)g_scenario)->interpolators[scale_index].scale_index == NONE)
			{
				s_tag_data *function_data = &definition->function;
				real fraction = tag_function_evaluate_fraction(function_data, input, 0.0f);
				s_interpolator_state *scale_state = &globals->states[definition->scale_index];
				real scale = 0.0f;
				if (scale_state)
					scale = interpolator_evaluate(definition->scale_index, scale_state->value);
				result = scale * fraction;
				// Reading s_function_data::header through the generic address keeps the
				// register allocation around the recursive call.
				s_function_header const *header = (s_function_header const *)function_data->address;
				if (!(header->flags & k_function_output_kind_mask))
				{
					real lo = header->bounds.lo;
					real hi = header->bounds.hi;
					result = result < 0.0f ? 0.0f : (result > 1.0f ? 1.0f : result);
					result = (hi - lo) * result + lo;
				}
			}
		}
		else
			result = tag_function_evaluate(&definition->function, input, 0.0f);
	}
	return result;
}

// Returns the output of a ramp's tag function for the ramp's current value.
// @retail 0x134fc0
inline real interpolator_evaluate_current(long index)
{
	s_interpolator_state *state = &g_interpolator_globals->states[index];
	real result = 0.0f;
	if (state)
		result = interpolator_evaluate(index, state->value);
	return result;
}

/* Returns a named ramp's current value, or zero if no ramp has the name. The evaluate flag selects the
   tag function's output in place of the raw interpolated value. */
// @retail 0x1352e0
real interpolator_current_value(long name, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state)
	{
		real value = state->value;
		if (evaluate)
			result = interpolator_evaluate_current(index);
		else
			result = value;
	}
	return result;
}

// Returns the raw value at a fraction of the transition, eased by a cosine curve for a smooth ramp.
__forceinline real interpolator_sample(s_interpolator_state *state, real fraction)
{
	if (state->smooth)
		fraction = cosine_transition_evaluate(fraction);
	else
		fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
	return (1.0f - fraction) * state->start_value + state->target_value * fraction;
}

// Samples the ramp at a given fraction of the transition from its start value to its target.
// All three samplers leave the ramp's clock alone and use the current input and scale for tag evaluation.
// The copies back into the arguments match the original's code.
// @retail 0x135530
real interpolator_value_at_fraction(long name, real fraction, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state)
	{
		result = interpolator_sample(state, fraction);
		fraction = result;
		if (evaluate)
			result = interpolator_evaluate(index, fraction);
	}
	return result;
}

/* Samples the ramp at an absolute game time in seconds. A ramp with no duration gives zero. */
// @retail 0x1355b0
real interpolator_value_at_time(long name, real time, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state && state->end_time > state->start_time)
	{
		time = 0.0f > (time - state->start_time) / (state->end_time - state->start_time) ?
			0.0f : (time - state->start_time) / (state->end_time - state->start_time);
		result = interpolator_sample(state, time);
		time = result;
		if (evaluate)
			result = interpolator_evaluate(index, time);
	}
	return result;
}

/* Samples the ramp this many seconds after its current_time, which stays fixed while the ramp is stopped.
   A ramp with no duration gives zero. */
// @retail 0x135680
real interpolator_value_after(long name, real seconds, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state && state->end_time > state->start_time)
	{
		seconds += state->current_time;
		seconds = 0.0f > (seconds - state->start_time) / (state->end_time - state->start_time) ?
			0.0f : (seconds - state->start_time) / (state->end_time - state->start_time);
		result = interpolator_sample(state, seconds);
		seconds = result;
		if (evaluate)
			result = interpolator_evaluate(index, seconds);
	}
	return result;
}

/* Advances active ramps to the current game time and accumulates their input for the frame.
   All active ramps get their new values before any ramp accumulates input. An active ramp with zero
   or negative duration gets a raw value of zero. Only ramps with neither an input nor a scale can
   supply input. Every ramp gets its periodic flag from its tag function, even while stopped. */
// @retail 0x134e00
void interpolators_update(real frame_seconds)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	if (globals)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		if (scenario && scenario->interpolator_count > 0)
		{
			// Sample every active ramp at the same game time before any ramp reads another.
			real time = g_game_time_globals && g_game_time_globals->active ?
				g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f;
			for (long i = 0; i < scenario->interpolator_count; i++)
			{
				s_interpolator_state *state = &globals->states[i];
				s_scenario_interpolator *definition = &scenario->interpolators[i];
				if (state->active)
				{
					real value = 0.0f;
					if (state->end_time > state->start_time)
					{
						real fraction = (time - state->start_time) / (state->end_time - state->start_time);
						if (fraction < 0.0f)
							fraction = 0.0f;
						if (state->smooth)
							fraction = cosine_transition_evaluate(fraction);
						else
							fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
						value = (1.0f - fraction) * state->start_value + state->target_value * fraction;
					}
					state->current_time = time;
					state->value = value;
				}
				// Even stopped ramps take their periodic flag from the curve header in the tag data.
				if (((s_function_data const *)&definition->function)->header->type == _function_periodic)
					state->periodic = true;
				else
					state->periodic = false;
			}

			// Only the receiving ramp has to be active. A stopped source still contributes
			// its last raw value if it has neither an input nor a scale.
			for (long j = 0; j < scenario->interpolator_count; j++)
			{
				s_interpolator_state *state = &g_interpolator_globals->states[j];
				s_scenario_interpolator *definition = &scenario->interpolators[j];
				if (state->active)
				{
					short input_index = scenario->interpolators[j].input_index;
					long clamped = input_index < 0 ? 0 :
						(input_index > scenario->interpolator_count - 1 ? scenario->interpolator_count - 1 : input_index);
					if (clamped == input_index)
					{
						s_scenario_interpolator *source = &scenario->interpolators[definition->input_index];
						if (source->input_index == NONE && source->scale_index == NONE)
							state->accumulated_input += g_interpolator_globals->states[definition->input_index].value * frame_seconds;
					}
				}
			}
		}
	}
}

/* Finds a ramp by name, returns its state and writes its scenario index if index_out is supplied.
   A successful lookup remembers the name for the next toggle. A failed lookup returns NULL and writes NONE. */
// @retail 0x134d20
s_interpolator_state *interpolator_get(long name, long *index_out)
{
	s_interpolator_state *result = NULL;
	long index = NONE;
	if (g_interpolator_globals && g_scenario && name)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		for (long i = 0; i < scenario->interpolator_count; i++)
		{
			long interpolator_name = scenario->interpolators[i].name;
			if (interpolator_name && interpolator_name == name)
			{
				g_interpolator_globals->last_name = name;
				index = i;
				break;
			}
		}
	}
	if (index != NONE)
	{
		if (index_out)
			*index_out = index;
		result = &g_interpolator_globals->states[index];
	}
	else if (index_out)
		*index_out = NONE;
	return result;
}

/* Starts a ramp from its current value to a target over some seconds. Any accumulated input is discarded.
   Returns the ramp's scenario index, or NONE for an unknown name. */
// @retail 0x135110
long interpolator_start(long name, real target, real seconds)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
	{
		real time = game_time_get_seconds();
		state->smooth = false;
		state->active = true;
		state->current_time = time;
		state->start_time = time;
		state->start_value = state->value;
		state->target_value = target;
		state->end_time = time + seconds;
		state->accumulated_input = 0.0f;
	}
	return index;
}

/* Lets a stopped ramp go on. Both endpoints move by the time spent stopped, which preserves its progress.
   Returns the ramp's scenario index, or NONE for an unknown name. */
// @retail 0x135210
long interpolator_resume(long name)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state && !TEST_FIELD_BIT(state->active))
	{
		real time = game_time_get_seconds();
		real elapsed = time - state->current_time;
		state->start_time += elapsed;
		state->end_time += elapsed;
		state->current_time = time;
		state->active = true;
	}
	return index;
}

// Selects the named ramp for the next toggle if it exists and always returns false, even for a match.
// @retail 0x135290
bool interpolator_select_for_toggle(long name)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	if (globals && g_scenario && name)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		for (long index = 0; index < scenario->interpolator_count; index++)
		{
			long interpolator_name = scenario->interpolators[index].name;
			if (interpolator_name && interpolator_name == name)
			{
				globals->last_name = name;
				break;
			}
		}
	}
	return false;
}

// Returns the first ramp with this name, or NULL. A successful lookup also selects it for the next toggle.
// This inline version of interpolator_get omits the optional index parameter.
__forceinline s_interpolator_state *interpolator_find(long name)
{
	s_interpolator_state *result = NULL;
	long index = NONE;
	if (g_interpolator_globals && g_scenario && name)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		for (long i = 0; i < scenario->interpolator_count; i++)
		{
			long interpolator_name = scenario->interpolators[i].name;
			if (interpolator_name && interpolator_name == name)
			{
				g_interpolator_globals->last_name = name;
				index = i;
				break;
			}
		}
	}
	if (index != NONE)
		result = &g_interpolator_globals->states[index];
	return result;
}

/* Starts a ramp with a cosine curve that eases into and out of the transition.
   Returns its scenario index, or NONE for an unknown name. */
// @retail 0x135180
long interpolator_start_eased(long name, real target, real seconds)
{
	long index = interpolator_start(name, target, seconds);
	if (index != NONE)
		interpolator_find(name)->smooth = true;
	return index;
}

// Returns the input that a named ramp has accumulated, or zero for an unknown name.
// @retail 0x135330
real interpolator_accumulated_input(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state)
		result = state->accumulated_input;
	return result;
}

// Returns the ramp's start time in game seconds, or zero for an unknown name.
// Resuming moves this time forward by the time the ramp spent stopped.
// @retail 0x135450
real interpolator_start_time(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state)
		result = state->start_time;
	return result;
}

// Returns the ramp's scheduled end time in game seconds, or zero for an unknown name.
// Resuming moves this time forward by the time the ramp spent stopped.
// @retail 0x1354c0
real interpolator_get_end_time(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state)
		result = state->end_time;
	return result;
}

// Stops every ramp at its last value.
// @retail 0x135750
void interpolators_stop_all(void)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	if (globals && g_scenario)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		for (long i = 0; i < scenario->interpolator_count; i++)
			globals->states[i].active = false;
	}
}

/* Lets every stopped ramp go on from its saved position. */
// @retail 0x135790
void interpolators_resume_all(void)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	if (globals)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		if (scenario)
		{
			real time = game_time_get_seconds();
			for (long i = 0; i < scenario->interpolator_count; i++)
			{
				s_interpolator_state *state = &globals->states[i];
				if (!state->active)
				{
					real shifted = state->start_time;
					real elapsed = time - state->current_time;
					shifted += elapsed;
					state->start_time = shifted;
					shifted = state->end_time;
					shifted += elapsed;
					state->end_time = shifted;
					state->current_time = time;
					state->active = true;
				}
			}
		}
	}
}

// Returns the ramp's raw value, or zero if the state pointer is null.
static __forceinline real interpolator_state_value(s_interpolator_state const *state)
{
	real result = 0.0f;
	if (state)
		result = state->value;
	return result;
}

// Returns the farther endpoint of the range from 0 to 1. A value of one half selects zero.
static __forceinline real interpolator_toggle_target(real value)
{
	real result = 0.0f;
	if (value < k_interpolator_toggle_threshold)
		result = 1.0f;
	return result;
}

/* Moves the ramp found last to 1 if its value is below one half, or to 0 otherwise. The transition takes
   two seconds. */
// @retail 0x135820
void interpolators_toggle_last_used(void)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	if (globals && g_scenario)
	{
		long name = globals->last_name;
		if (name)
		{
			long index;
			s_interpolator_state *state = interpolator_get(name, &index);
			real value = interpolator_state_value(state);
			real target = interpolator_toggle_target(value);
			interpolator_start(name, target, k_interpolator_toggle_seconds);
		}
	}
}

/* Returns how far a named ramp has come in its transition. Linear progress starts at zero and can exceed
   one after the end time. Smooth ramps use a clamped cosine curve. A ramp with no duration gives zero. */
// @retail 0x1353a0
real interpolator_progress(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state && state->end_time > state->start_time)
	{
		result = 0.0f > (state->current_time - state->start_time) / (state->end_time - state->start_time) ?
			0.0f : (state->current_time - state->start_time) / (state->end_time - state->start_time);
		if (state->smooth)
			result = cosine_transition_evaluate(result);
	}
	return result;
}
