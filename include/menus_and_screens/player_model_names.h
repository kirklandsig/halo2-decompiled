/* The names of the player models, as the model list and the multiplayer settings list of a player profile
   show them. */

#ifndef PLAYER_MODEL_NAMES_H
#define PLAYER_MODEL_NAMES_H

/* The profile screen previews two models, each in its own widget. Model 0 uses the standard HUD and
   model 1 the alternate HUD. In multiplayer they are models 2 and 3 (first_person_users.h). */
enum e_profile_model
{
	_profile_model_first = 0,
	_profile_model_second = 1
};

/* Returns the string id of the name of model 0 or 1, or NONE for any other. */
long __fastcall player_model_get_string_id(long model);

#endif
