/* The first-person models of the unit through whose eyes the view is drawn. first_person_render_models_update
   (src/object_lighting_cache.cpp) collects them. They are drawn in place of the unit's own model. */

#ifndef TARGET_CACHE_STORAGE_H
#define TARGET_CACHE_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"

/* a model to draw: its render model tag, the object it belongs to and the matrices of its nodes */
struct s_render_model_cache_entry
{
	long tag;
	long object_index;
	long flags;
	transform4x3f transforms[64];
};

/* The unit, or NONE, and its models. This is one record to match the original's code. */
struct s_target_cache_storage
{
    long object_index;
    long model_count;
    s_render_model_cache_entry models[4];
};

extern s_target_cache_storage g_target_cache_storage;
typedef char assert_target_cache_offset_0[(offsetof(s_target_cache_storage, models) == 0x8) ? 1 : -1];

typedef char assert_target_cache_size[(sizeof(s_target_cache_storage) == 0x3438) ? 1 : -1];

#endif
