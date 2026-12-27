// @flags /O2 /arch:SSE /Gr
/* Looks up a named value that drives effects such as tints and sounds. A script can override a
   constant, a value supplied by the object's type or a function in its definition. */

#include "base_definitions.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "object_regions.h"
#include "object_datum.h"
#include "object_function_lookup.h"
#include "object_dispatch_sse.h"
#include "object_interpolated_values.h"
#include "object_function_evaluate.h"

// Gets an object's named function value and returns whether it is on. Requires a live object even for constants.
// Checks script blends, constants, object types and the object's definition in that order.
// An object created by its parent's model variant asks the parent for a name it does not have.
// @retail 0xbab40
bool __stdcall object_find_named_value(long object_index, long name, real *value)
{
	bool enabled = false;
	long blend_index;
	*value = 0.0f;
	s_object_header const *headers = (s_object_header const *)g_object_headers->data;
	// As in the original, even a constant name reads the object before the NONE check.
	s_object *object = headers[object_index & k_object_pool_index_mask].object;
	if ((bool)(((dword)object->rigid_body_flags >> _object_may_have_interpolated_values_bit) & 1) &&
		object_interpolated_value_get(object_index, name, value, &blend_index))
		return true;

	// A recognized name can be off. Only a missing name lets the search continue.
	// At the final return, found selects which variable holds the answer. True selects enabled.
	// The constant one and a failed search both set found to false so the function returns result.
	bool found = true;
	bool result;
	// An empty name also means the constant one.
	if (name == 0 || name == _object_function_one)
	{
		*value = 1.0f;
		result = true;
		found = false;
	}
	// The constant zero counts as off.
	else if (name == _object_function_zero)
	{
		*value = 0.0f;
		return false;
	}
	else if (object_index != NONE)
	{
		found = object_dispatch_query_function_value(object_index, name, value, &enabled);
		if (!found)
		{
			object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
			s_object_definition *definition =
				(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;

			// Evaluate every matching output name. The last supplies both the value and its on/off state.
			for (long i = 0; i < definition->functions.count; ++i)
			{
				s_object_function_definition *function = &((s_object_function_definition *)definition->functions.address)[i];
				if (function->output_name == name)
				{
					enabled = object_function_evaluate(function, object_index, value);
					found = true;
				}
			}
			if (!found)
			{
				if (TEST_FIELD_BIT(object->is_variant_child) && object->parent_index != NONE)
				{
					enabled = object_find_named_value(object->parent_index, name, value);
					return enabled;
				}
				*value = 0.0f;
				result = false;
			}
		}
	}
	if (!found)
		return result;
	return enabled;
}
