// @flags /O2 /Gr /arch:SSE
// The evaluation of one function of an object definition, which turns a value of the object into another
// value that drives effects, colors, sounds and the like.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_regions.h"

bool object_dispatch_query_function_value(long object_index, long name, real *value, bool *enabled);
bool object_interpolated_value_get(long object_index, long name, real *value, long *index);
real tag_function_evaluate(s_tag_data const *function, real input, real range);
bool __stdcall object_find_named_value(long object_index, long name, real *value);

// Written this way to match the original's code.
#pragma inline_depth(0)

// Computes a function of an object definition and returns whether it is on; the value is 0 when it is off,
// and limited to 0 to 1. The input value goes through the curve. A periodic curve (type 3) runs with the game
// time instead, and the input scales it. Function flags: 1 inverts the input; 2 takes on and off from the
// input, not from a result above 0; 4 is always on; 8 shifts a periodic curve by up to a second, fixed for
// each object. A value that a script blends for the input's name is returned as it is.
// @retail 0xba8c0
bool object_function_evaluate(s_object_function_ab const *function, long object_index, real *out)
{
    bool implicit_enable = !(bool)((function->flags >> 1) & 1);
    bool enabled = false;
    real value = 0.0f;
    bool periodic = function->curve.address[0] == 3;
    long input_name = function->input_name;
    s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    if ((bool)(((dword)object->physics_and_script_flags >> 9) & 1))
    {
        long index;
        if (object_interpolated_value_get(object_index, input_name, out, &index))
            return true;
    }
    object_dispatch_query_function_value(object_index, function->input_name, &value, &enabled);
    if ((enabled || implicit_enable) && !periodic)
    {
        if (function->flags & 1)
            value = 1.0f - value;
        value = tag_function_evaluate(&function->curve, value, 1.0f);
        if (implicit_enable)
            enabled = value > 0.0f;
    }
    else if (periodic)
    {
        real time = g_game_time_globals->game_time * g_game_time_globals->rate;
        if (function->flags & 8)
        {
            dword random = ((dword)object_index * 0x19660d + 0x3c6ef35f) >> 16;
            time += random * 0.000015259021893143654f;
        }
        value *= tag_function_evaluate(&function->curve, time, 1.0f);
    }
    if (function->scale_name)
    {
        real scale;
        bool scale_enabled = object_find_named_value(object_index, function->scale_name, &scale);
        value = scale * value;
        enabled = enabled && scale_enabled;
    }
    if (enabled && function->threshold > 0.0f)
        enabled = value > function->threshold;
    if (function->flags & 4)
        enabled = true;
    if (function->enable_name && enabled)
    {
        real ignored = 0.0f;
        bool gate = false;
        object_dispatch_query_function_value(object_index, function->enable_name, &ignored, &gate);
        if (!gate)
            enabled = false;
    }
    *out = !enabled ? 0.0f : value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
    return enabled;
}
#pragma inline_depth()
