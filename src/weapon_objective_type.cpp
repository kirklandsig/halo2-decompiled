// @flags /O2 /Gr

#include "globals.h"
#include "tag_links.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "weapon_objective_type.h"

// Gets the multiplayer objective type from the weapon's definition.
// Type 0 is a plain weapon, 1 is a flag or Assault bomb, and 2 is a ball.
// @retail 0x101280
short weapon_get_special_kind(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	return ((s_weapon_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->objective_type;
}
