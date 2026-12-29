// @flags /O2 /Gr /arch:SSE
// The evaluation of one function of an object definition, which turns a value of the object into another
// value that drives effects, colors, sounds and the like.

#include "base_definitions.h"
#include "globals.h"
#include "object_regions.h"
#include "object_datum.h"
#include "object_function_evaluate.h"
#include "object_dispatch_sse.h"
#include "object_interpolated_values.h"
#include "tag_function.h"
#include "object_function_lookup.h"
#include "tag_function_data.h"

/* s_object_function_definition::flags. The second is the number of its bit, the others are masks. */
enum
{
	k_function_invert_input = 1 << 0,
	_function_require_enabled_input_bit = 1,
	k_function_force_enabled = 1 << 2,
	k_function_offset_by_object = 1 << 3
};

// The compiler expands no call inside the function below, to match the original's code.
#pragma inline_depth(0)

// Evaluates the function for a live object and returns whether it is on. A script blend is a value that a script
// moves over time in place of the object's own. The output is zero when off and clamped to [0, 1] when on.
// A script blend for the input name bypasses the curve, enable tests and clamp and returns true.
// @retail 0xba8c0
bool object_function_evaluate(s_object_function_definition const *function, long object_index, real *function_value_out)
{
	bool implicit_enable = !(bool)((function->flags >> _function_require_enabled_input_bit) & 1);
	bool enabled = false;
	real value = 0.0f;
	bool periodic = ((s_function_data const *)&function->curve)->header->type == _function_periodic;
	long input_name = function->input_name;
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	if ((bool)(((dword)object->rigid_body_flags >> _object_may_have_interpolated_values_bit) & 1))
	{
		long blend_index;
		if (object_interpolated_value_get(object_index, input_name, function_value_out, &blend_index))
			return true;
	}
	object_dispatch_query_function_value(object_index, function->input_name, &value, &enabled);
	// With implicit_enable, a curve that is not periodic ignores the input's own on/off state. Its output decides:
	// on above zero, off otherwise.
	if ((enabled || implicit_enable) && !periodic)
	{
		if (function->flags & k_function_invert_input)
			value = 1.0f - value;
		value = tag_function_evaluate(&function->curve, value, 1.0f);
		if (implicit_enable)
			enabled = value > 0.0f;
	}
	else if (periodic)
	{
		// A periodic curve multiplies the input by a function of game time and keeps its on/off state.
		// The optional offset is fixed for this object and ranges from zero to one second.
		real time_seconds = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
		if (function->flags & k_function_offset_by_object)
		{
			dword random = ((dword)object_index * k_object_random_multiplier + k_object_random_increment) >>
				k_object_random_shift;
			time_seconds += random * k_object_random_scale;
		}
		value *= tag_function_evaluate(&function->curve, time_seconds, 1.0f);
	}

	// The scale can itself be a function from the definition. The input and gate use type callbacks.
	if (function->scale_name)
	{
		real scale;
		bool scale_enabled = object_find_named_value(object_index, function->scale_name, &scale);
		value = scale * value;
		enabled = enabled && scale_enabled;
	}
	if (enabled && function->threshold > 0.0f)
		enabled = value > function->threshold;
	// Even a forced result must pass the named gate.
	if (function->flags & k_function_force_enabled)
		enabled = true;
	if (function->enable_name && enabled)
	{
		real ignored = 0.0f;
		bool gate = false;
		object_dispatch_query_function_value(object_index, function->enable_name, &ignored, &gate);
		if (!gate)
			enabled = false;
	}
	*function_value_out = !enabled ? 0.0f : value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
	return enabled;
}
#pragma inline_depth()
