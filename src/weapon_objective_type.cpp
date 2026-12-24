#include "base_definitions.h"
#include "globals.h"

// @flags /O2 /Gr

/* An object's type, read from its definition (the word at +0x290 of the
   definition tag). Decompiled by lane O because the engine at 0x459d18
   (ctf_assault.cpp) calls it with a register argument. */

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
	short type;
};

// Gets the multiplayer objective type of the weapon: 0 for a plain weapon, 1 for a flag.
// @retail 0x101280
short weapon_get_special_kind(long object_index)
{
	s_typed_object *object = ((s_typed_object_header *)g_object_headers->data)[object_index & 0xffff].object;

	return ((s_typed_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->type;
}
