/* The names of the player models, as the model list and the multiplayer settings list of a player profile
   show them. */

#ifndef PLAYER_MODEL_NAMES_H
#define PLAYER_MODEL_NAMES_H

/* The profile screen has a preview widget for each of these two models. */
enum e_profile_model
{
	_profile_model_first = 0,
	_profile_model_second = 1
};

/* Returns the string id of the name of model 0 or 1, or NONE for any other. */
long __fastcall player_model_get_string_id(long model);

#endif
