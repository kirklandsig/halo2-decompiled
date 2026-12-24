// @flags /O2 /arch:SSE /Gr
/* The value of an object's function by its name: one of the values that the object's types give, or a
   function of the object's definition. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_iterator.h"
#include "model_name_lookup.h"
#include <string.h>
#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

struct s_object
{
	byte unknown00[4];
	dword : 26;
	dword is_variant_child : 1;
	dword : 5;
	byte unknown08[0xc];
	long parent_index;
	byte unknown18[0xc0 - 0x18];
    word physics_and_script_flags;
    byte unknownc2[0x124 - 0xc2];
	short markers_size;
	short markers_offset;
};

struct s_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

struct s_tag_data
{
    long size;
    byte *address;
};

/* A function of an object definition, found by its output_name. input_name and enable_name are values that
   the object's types give; enable_name, if any, must be on. scale_name, if any, is a value or another
   function that scales the result. A threshold above 0 must be passed too. object_function_evaluate explains
   the flags. */
struct s_object_function_ab
{
    dword flags;
    long input_name;
    long output_name;
    long enable_name;
    real threshold;
    s_tag_data curve;
    long scale_name;
};
struct s_object_functions_definition_ab
{
    byte unknown00[0x64];
    long count;
    s_object_function_ab *functions;
};
bool object_dispatch_query_function_value(long object_index, long name, real *value, bool *enabled);
bool object_interpolated_value_get(long object_index, long name, real *value, long *index);
bool object_function_evaluate(s_object_function_ab const *function, long object_index, real *out);

// Gets the value of an object's named function and returns whether it is on. A value that a script blends
// comes first, then the constants 1 and 0, the values of the object's types and the functions of its
// definition. An object that its parent's model variant created asks the parent for a name it does not have.
// @retail 0xbab40
bool __stdcall object_find_named_value(long object_index, long name, real *value)
{
    bool enabled = false;
    long index;
    *value = 0.0f;
    s_object_header const *headers = (s_object_header const *)g_object_headers->data;
    s_object *object = headers[object_index & 0xffff].object;
    if ((bool)(((dword)object->physics_and_script_flags >> 9) & 1) && object_interpolated_value_get(object_index, name, value, &index))
        return true;
    // When found is set, the value is the object's own and `enabled` is returned; otherwise it is a constant
    // and `result` is returned.
    bool found = true;
    bool result;
    // no name, or the name of the constant 1
    if (name == 0 || name == 0x030005a6)
    {
        *value = 1.0f;
        result = true;
        found = false;
    }
    // the name of the constant 0
    else if (name == 0x040005a7)
    {
        *value = 0.0f;
        return false;
    }
    else if (object_index != NONE)
    {
        found = object_dispatch_query_function_value(object_index, name, value, &enabled);
        if (!found)
        {
            object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
            s_object_functions_definition_ab *definition = (s_object_functions_definition_ab *)g_tag_instances[*(long *)object & 0xffff].bytes;
            for (long i = 0; i < definition->count; ++i)
            {
                s_object_function_ab *function = &definition->functions[i];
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
