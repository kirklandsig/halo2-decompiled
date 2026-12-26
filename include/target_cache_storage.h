/* The first-person view draws the player's arms and weapons in place of the unit's world model. */

#ifndef TARGET_CACHE_STORAGE_H
#define TARGET_CACHE_STORAGE_H

#include "first_person_storage.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum { k_first_person_model_limit = 4 };

/* first_person_weapons_get_models writes one entry per model in drawing order. */
struct s_render_model_cache_entry
{
	long tag; /* render model tag index */
	long object_index; /* object that supplies this model */
	long flags; /* render flags */
	transform4x3f transforms[MAXIMUM_FIRST_PERSON_NODES];
};

/* first_person_render_models_update selects the camera unit, or NONE if there is none.
   The renderer can hide that unit even when model_count is zero. This is one record to match the original's code. */
struct s_target_cache_storage
{
	long object_index;
	long model_count;
	s_render_model_cache_entry models[k_first_person_model_limit];
};

CHECK_OFFSET(s_target_cache_storage, models, 0x8);
CHECK_SIZE(s_target_cache_storage, 0x3438);

extern s_target_cache_storage g_target_cache_storage;

#endif
