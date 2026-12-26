/* The first-person models of the unit through whose eyes the view is drawn. first_person_render_models_update
   (src/object_lighting_cache.cpp) collects them. They are drawn in place of the unit's own model. */

#ifndef TARGET_CACHE_STORAGE_H
#define TARGET_CACHE_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* Each model has a render model tag, an object index and space for 64 node transforms. */
struct s_render_model_cache_entry
{
	long tag;
	long object_index;
	long flags;
	transform4x3f transforms[64];
};

enum { k_first_person_model_limit = 4 };

/* The unit, or NONE, and its models. This is one record to match the original's code. */
struct s_target_cache_storage
{
	long object_index;
	long model_count;
	s_render_model_cache_entry models[k_first_person_model_limit];
};

extern s_target_cache_storage g_target_cache_storage;
CHECK_OFFSET(s_target_cache_storage, models, 0x8);

CHECK_SIZE(s_target_cache_storage, 0x3438);

#endif
