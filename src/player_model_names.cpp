// @flags /O1 /Gr
/* The names of the player models, as the model list and the multiplayer settings list of a player profile
   show them. */

#include "base_definitions.h"
#include "player_model_names.h"

/* Returns the string id of the name of model 0 or 1, or NONE for any other. */
// @retail 0x2365e0
long player_model_get_string_id(long model)
{
	long result = NONE;
	switch (model)
	{
	case 0:
		result = 0x70002ff;
		break;
	case 1:
		result = 0x8000300;
		break;
	}
	return result;
}
