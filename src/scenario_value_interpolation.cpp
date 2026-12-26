// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scenario ramps change named values over game time. The definitions at scenario offset 0x3c0 supply
   tag functions, while g_interpolator_globals tracks each transition. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "scenario_value_interpolation.h"
#include "visibility_query.h"
#include "game_time_and_random.h"
#include "tag_function.h"

enum
{
	k_function_color_count = 4,
	_function_periodic = 3
};

#define k_function_output_kind_mask 0xf0
#define k_interpolator_toggle_seconds 2.0f

/* The high four flag bits identify the output kind. The bounds share storage with the color values. */
struct s_function_header
{
	byte type;
	byte flags;
	byte function_type[2];
	union
	{
		real_bounds bounds;
		dword colors[k_function_color_count];
	};
};

/* Add accumulated input before evaluating the tag function. Apply any scale to the fraction before
   mapping it to scalar bounds. A scale interpolator with its own scale yields zero. */
// @retail 0x134fe0
real __stdcall interpolator_evaluate(long index, real value)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	s_interpolator_state *state = &globals->states[index];
	real result = 0.0f;
	if (state)
	{
		s_scenario_interpolator *definition = &((s_scenario_interpolators_view *)g_scenario)->interpolators[index];
		value += state->accumulated_input;
		short scale_index = definition->scale_index;
		long clamped = scale_index < 0 ? 0 : (scale_index > ((s_scenario_interpolators_view *)g_scenario)->interpolator_count - 1 ? ((s_scenario_interpolators_view *)g_scenario)->interpolator_count - 1 : scale_index);
		if (clamped == scale_index)
		{
			if (((s_scenario_interpolators_view *)g_scenario)->interpolators[scale_index].scale_index == NONE)
			{
				s_tag_data *function_data = &definition->function;
				real output = tag_function_evaluate_fraction(function_data, value, 0.0f);
				s_interpolator_state *scale_state = &globals->states[definition->scale_index];
				real scale = 0.0f;
				if (scale_state)
					scale = interpolator_evaluate(definition->scale_index, scale_state->value);
				result = scale * output;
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
			result = tag_function_evaluate(&definition->function, value, 0.0f);
	}
	return result;
}

// @retail 0x134fc0
inline real interpolator_evaluate_current(long index)
{
	s_interpolator_state *state = &g_interpolator_globals->states[index];
	real result = 0.0f;
	if (state)
		result = interpolator_evaluate(index, state->value);
	return result;
}

/* The evaluate flag selects the tag function's output in place of the raw interpolated value. */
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

__forceinline real interpolator_sample(s_interpolator_state *state, real fraction)
{
	if (state->smooth)
		fraction = cosine_transition_evaluate(fraction);
	else
		fraction = fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
	return (1.0f - fraction) * state->start_value + state->target_value * fraction;
}

/* Sample between the start and target values, clamping the fraction to the range from 0 to 1. */
// @retail 0x135530
real interpolator_value_at_fraction(long name, real value, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state)
	{
		result = interpolator_sample(state, value);
		value = result;
		if (evaluate)
			result = interpolator_evaluate(index, value);
	}
	return result;
}

/* The sample time is absolute game time in seconds. */
// @retail 0x1355b0
real interpolator_value_at_time(long name, real value, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state && state->end_time > state->start_time)
	{
		value = 0.0f > (value - state->start_time) / (state->end_time - state->start_time) ?
			0.0f : (value - state->start_time) / (state->end_time - state->start_time);
		result = interpolator_sample(state, value);
		value = result;
		if (evaluate)
			result = interpolator_evaluate(index, value);
	}
	return result;
}

/* The offset is in seconds from the last update, even while the ramp is stopped. */
// @retail 0x135680
real interpolator_value_after(long name, real value, bool evaluate)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real result = 0.0f;
	if (state && state->end_time > state->start_time)
	{
		value += state->current_time;
		value = 0.0f > (value - state->start_time) / (state->end_time - state->start_time) ?
			0.0f : (value - state->start_time) / (state->end_time - state->start_time);
		result = interpolator_sample(state, value);
		value = result;
		if (evaluate)
			result = interpolator_evaluate(index, value);
	}
	return result;
}

/* Update active values before accumulating input for the frame. An active ramp with zero or negative duration
   gets a raw value of zero. Only interpolators with neither an input nor a scale can supply input. */
// @retail 0x134e00
void interpolators_update(real delta)
{
	s_interpolator_globals *globals = g_interpolator_globals;
	if (globals)
	{
		s_scenario_interpolators_view *scenario = (s_scenario_interpolators_view *)g_scenario;
		if (scenario && scenario->interpolator_count > 0)
		{
			real time = g_game_time_globals && g_game_time_globals->active ? g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f;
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
				if (((s_function_header const *)definition->function.address)->type == _function_periodic)
					state->periodic = true;
				else
					state->periodic = false;
			}
			for (long j = 0; j < scenario->interpolator_count; j++)
			{
				s_interpolator_state *state = &g_interpolator_globals->states[j];
				s_scenario_interpolator *definition = &scenario->interpolators[j];
				if (state->active)
				{
					short input = scenario->interpolators[j].input_index;
					long clamped = input < 0 ? 0 : (input > scenario->interpolator_count - 1 ? scenario->interpolator_count - 1 : input);
					if (clamped == input)
					{
						s_scenario_interpolator *source = &scenario->interpolators[definition->input_index];
						if (source->input_index == NONE && source->scale_index == NONE)
							state->accumulated_input += g_interpolator_globals->states[definition->input_index].value * delta;
					}
				}
			}
		}
	}
}

/* A successful lookup remembers the name for the next toggle. A failed lookup sets the optional index
   to NONE. */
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

/* Start from the current value and discard any accumulated input. */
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

/* Shift both endpoints by the time spent stopped to preserve progress. */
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

/* A match updates the last name even though the function always returns false. */
// @retail 0x135290
bool interpolator_exists(long name)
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

/* A successful lookup also selects the ramp for the next toggle, even when sampling a value. */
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

/* Use a cosine curve to ease into and out of the transition. */
// @retail 0x135180
long interpolator_start_eased(long name, real target, real seconds)
{
	long index = interpolator_start(name, target, seconds);
	if (index != NONE)
		interpolator_find(name)->smooth = true;
	return index;
}

// @retail 0x135330
real interpolator_accumulated_input(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state)
		result = state->accumulated_input;
	return result;
}

// @retail 0x135450
real interpolator_start_time(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state)
		result = state->start_time;
	return result;
}

// @retail 0x1354c0
real interpolator_get_end_time(long name)
{
	s_interpolator_state *state = interpolator_find(name);
	real result = 0.0f;
	if (state)
		result = state->end_time;
	return result;
}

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

/* Resume each stopped ramp from its saved position. */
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

static __forceinline real interpolator_state_value(s_interpolator_state const *state)
{
	real result = 0.0f;
	if (state)
		result = state->value;
	return result;
}

static __forceinline real interpolator_toggle_target(real value)
{
	real result = 0.0f;
	if (value < 0.5f)
		result = 1.0f;
	return result;
}

/* Move the last interpolator found to 1 if its value is below one half, or to 0 otherwise. The
   transition takes two seconds. */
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

/* Linear progress starts at zero and can exceed one after the end time. Smooth ramps use a clamped
   cosine curve. */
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
