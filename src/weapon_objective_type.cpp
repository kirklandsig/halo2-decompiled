// @flags /O2 /Gr
/* Tells whether a weapon is a multiplayer objective, such as a flag, from its definition. */

#include "base_definitions.h"
#include "globals.h"
#include "weapon_objective_type.h"

struct s_typed_object
{
	long definition_index;
};

struct s_typed_object_header
{
	byte unknown00[8];
	s_typed_object *object;
};

struct s_typed_definition
{
	byte unknown00[0x290];
	short objective_type;
};

// Type 0 is a plain weapon, 1 is a flag or Assault bomb, and 2 is a ball.
// @retail 0x101280
short weapon_get_special_kind(long object_index)
{
	s_typed_object *object = ((s_typed_object_header *)g_object_headers->data)[object_index & 0xffff].object;

	return ((s_typed_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->objective_type;
}
