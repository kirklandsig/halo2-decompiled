/* The first-person view draws the player's arms, weapons and sometimes a separate body model
   in place of the unit's world model. */

#ifndef FIRST_PERSON_RENDER_MODELS_H
#define FIRST_PERSON_RENDER_MODELS_H

#include "first_person_storage.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

enum { k_first_person_model_limit = 4 };

/* Values of render_flags in s_first_person_model. Bit 0 draws the model with a reduced depth range, so that it does
   not cut into walls. */
enum
{
	k_body_render_flags = 0,
	k_arms_and_weapon_render_flags = 1,
};

/* One model to draw in first person, with the matrices of its nodes.
   first_person_weapons_get_models reserves the first slot for the arms shared by both weapons,
   then adds the visible weapons and finally the body if visible. */
struct s_first_person_model
{
	long render_model_index;
	long object_index; /* object that supplies this model */
	long render_flags; /* k_arms_and_weapon_render_flags or k_body_render_flags */
	transform4x3f nodes[MAXIMUM_FIRST_PERSON_NODES];
};
CHECK_SIZE(s_first_person_model, 0xd0c);

/* The first-person models of the current view and the unit through whose eyes it is drawn.
   first_person_render_models_update puts that unit in object_index, or NONE if there is none.
   The renderer can hide that unit even when model_count is zero. This is one record to match the original's code. */
struct s_first_person_render_models
{
	long object_index;
	long model_count;
	s_first_person_model models[k_first_person_model_limit];
};

CHECK_OFFSET(s_first_person_render_models, models, 0x8);
CHECK_SIZE(s_first_person_render_models, 0x3438);

extern s_first_person_render_models g_first_person_render_models;

#endif
