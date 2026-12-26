// @flags /O1 /Gr
/* The names of the player models, as the model list and the multiplayer settings list of a player profile
   show them. */

#include "base_definitions.h"
#include "player_model_names.h"

enum
{
	k_first_profile_model_name = 0x70002ff,
	k_second_profile_model_name = 0x8000300
};

// Returns the string ID of the model's menu label, or NONE for a model without a preview.
// @retail 0x2365e0
long player_model_get_string_id(long model)
{
	long result = NONE;
	switch (model)
	{
	case _profile_model_first:
		result = k_first_profile_model_name;
		break;
	case _profile_model_second:
		result = k_second_profile_model_name;
		break;
	}
	return result;
}
