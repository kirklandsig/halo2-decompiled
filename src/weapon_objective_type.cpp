// @flags /O2 /Gr

// Tells the rules of a multiplayer game what a weapon is to them: a flag or bomb, a ball or a plain weapon.

#include "globals.h"
#include "tag_links.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "weapon_objective_type.h"

// Returns the objective type that the weapon's tag gives: 0 for a plain weapon, _weapon_objective_flag_or_bomb (1) for
// a flag or Assault bomb and _weapon_objective_ball (2) for a ball.
// @retail 0x101280
short weapon_get_special_kind(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	return ((s_weapon_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->objective_type;
}
